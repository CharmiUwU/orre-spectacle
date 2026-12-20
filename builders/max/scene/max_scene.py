"""Import Sword's original Max Ball, landing and reversion scenes.

Run with the arena Python environment as `python -m arena.max_scene`. The
private ZIP contains source-relative JSON tracks, original command and VFXB
streams, and full-resolution RGBA8 textures. No battle code loads this file.
The action IDs and branch predicates belong to Sword SESD v4. Opaque arguments
and exact emitter definitions remain addressable by offset in the raw streams.
"""
from __future__ import annotations

from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import re
import struct
from tempfile import NamedTemporaryFile
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

from .dynamax import SWORD
from .dynamax import ROOT

OUTPUT = ROOT / 'max_scene.zip'
SEQUENCES = tuple(name + suffix
                  for name in ('eg_ball01', 'eg_ball02', 'eg_ball03',
                               'eg_down_timeout', 'eg_down_switch', 'eg_down_ball')
                  for suffix in ('', '_crw')) + ('eg_land01',)
BALL = 'archive/chara/data/ob/mdl/ob0304_00_gmonsterball.gfpak'
ANIMATIONS = 'battle/waza/model/anm'
_HEADER = struct.Struct('<4s5I')
_FIELD = struct.Struct('<QI')


def _reference(raw):
    name = raw.decode('ascii')
    path = PurePosixPath(name)
    if (path.is_absolute() or '..' in path.parts or '\\' in name or
            not name.startswith('battle/waza/')):
        raise ValueError(f'Invalid scene reference {name!r}')
    return name


def sequence(data):
    """Read a complete Sword SESD v4 timeline, including alternate branches."""
    if len(data) < _HEADER.size + 4:
        raise ValueError('Truncated SESD header')
    magic, version, flags, end, columns, count = _HEADER.unpack_from(data)
    if (magic, version, flags, columns, count) != (b'SESD', 4, 0, 32, 385):
        raise ValueError('Expected Sword battle SESD v4')
    pos = _HEADER.size + count * _FIELD.size
    limit = len(data) - 4
    if pos > limit or data[limit:] != b'\xff' * 4:
        raise ValueError('Missing SESD terminator')
    commands = {key: (index, size) for index, (key, size) in enumerate(
        _FIELD.iter_unpack(data[_HEADER.size:pos]))}
    if len(commands) != count:
        raise ValueError('Duplicate SESD command hash')
    events, predicates = [], []
    while pos < limit:
        offset = pos + 20 + columns * _FIELD.size
        if offset > limit:
            raise ValueError('Truncated SESD event')
        start, stop, group = struct.unpack_from('<III', data, pos)
        if not start <= stop <= end:
            raise ValueError('Invalid SESD frame range')
        fields = list(_FIELD.iter_unpack(data[pos+12:offset-8]))
        keys = [f'{key:016x}' for key, _ in fields]
        if predicates and keys != predicates:
            raise ValueError('Inconsistent SESD predicate layout')
        predicates = keys
        code, = struct.unpack_from('<Q', data, offset-8)
        if code not in commands:
            raise ValueError('Unknown SESD command')
        command, size = commands[code]
        pos = offset + size
        if pos > limit:
            raise ValueError('Truncated SESD arguments')
        payload = data[offset:pos]
        event = dict(start=start, end=stop, group=group, command=command,
                     offset=offset, size=size, conditions={
                         str(j): value for j, (_, value) in enumerate(fields) if value})
        assets = [_reference(p) for p in re.findall(rb'data:/bin/([^\0]+)', payload)]
        if assets:
            event['assets'] = assets
        expected = {2: 44, 8: 36, 104: 20}
        if command in expected and size != expected[command]:
            raise ValueError(f'Invalid SESD transform command {command}')
        if command == 2:
            event['position'] = struct.unpack_from('<3f', payload, 4)
        elif command == 8:
            event['scale'] = struct.unpack_from('<3f', payload, 12)
            event['curve'], = struct.unpack_from('<I', payload, 28)
        elif command == 104:
            event['effect_scale'] = struct.unpack_from('<3f', payload)
            event['curve'], = struct.unpack_from('<I', payload, 16)
        elif command in (151, 157, 162):
            label = {151: 'motion', 157: 'cue', 162: 'sequence'}[command]
            event[label] = payload.partition(b'\0')[0].decode('ascii')
        events.append(event)
    return dict(end=end, predicates=predicates, events=events)


def scale_keys(scene, branch=None):
    """Select actor scale segments by the original throw predicate (column 9).

    Include unconditional scale commands, including those used by reversion.
    With no selection, return all branches with their own curve IDs intact.
    """
    return [e for e in scene['events'] if 'scale' in e and
            (branch is None or e['conditions'].get('9', branch) == branch)]


def _track(source, slot, fmt, frames):
    """Keep GF's static, per-frame and sparse vectors without resampling."""
    kind = source.sc(slot, 'B')
    if not kind:
        return None
    table = source.table(slot+1)
    if table is None or kind not in (1, 2, 3, 4):
        raise ValueError(f'Unsupported animation track type {kind}')
    codec = struct.Struct('<' + fmt)
    if kind == 1:
        values = [table.scs(0, fmt, codec.unpack(bytes(codec.size)))]
        times = [0]
    else:
        count, start = table.vec(0 if kind == 2 else 1)
        if count == 0 or start + count * codec.size > len(table.b):
            raise ValueError('Invalid vector of keyframes')
        values = list(codec.iter_unpack(table.b[start:start + count * codec.size]))
        times = list(range(count)) if kind == 2 else table.vsc(0, 'H' if kind == 3 else 'B')
        if len(times) != count or times != sorted(times) or times[-1] >= frames:
            raise ValueError('Invalid keyframe times')
    if fmt == '3H':
        # GF stores the largest-component quaternion in three 16-bit words.
        from .source_models import sword
        values = [sword.quat(*v) for v in values]
    elif fmt == 'f':
        values = [v[0] for v in values]
    return dict(frames=times, values=values)


def _clip(data):
    from .source_models import sword
    root = sword.T.root(data)
    header = root.table(0)
    return root.table(1), header.sc(1, 'I'), header.sc(2, 'I')


def motion(data):
    """Local scale, XYZW quaternion and translation keys by source joint."""
    pose, frames, fps = _clip(data)
    joints = {}
    for joint in pose.vtables(0):
        name = joint.str(0)
        if name in joints:
            raise ValueError(f'Duplicate animation joint {name}')
        joints[name] = dict(scale=_track(joint, 1, '3f', frames),
                            rotation=_track(joint, 3, '3H', frames),
                            translation=_track(joint, 5, '3f', frames))
    return dict(frames=frames, fps=fps, joints=joints)


def camera(data, animated):
    """Lens and eye/target camera channels in the original coordinate space."""
    if not animated:
        from .source_models import sword
        cam = sword.T.root(data)
        return dict(name=cam.str(0), model=cam.sc(1, 'I'), near=cam.sc(2, 'f'),
                    far=cam.sc(3, 'f'), fov=cam.sc(4, 'f'), aspect=cam.sc(5, 'f'),
                    eye=cam.scs(7, '3f'), target=cam.scs(9, '3f'), roll=cam.sc(11, 'f'))
    cam, frames, fps = _clip(data)
    lens, pose = cam.table(1), cam.table(2)
    return dict(name=cam.str(0), frames=frames, fps=fps,
                near=_track(lens, 0, 'f', frames), far=_track(lens, 2, 'f', frames),
                fov=_track(lens, 4, 'f', frames), rotation=_track(pose, 0, '3H', frames),
                eye=_track(pose, 2, '3f', frames), target=_track(pose, 6, '3f', frames),
                roll=_track(pose, 12, 'f', frames))


def emitters(data):
    """Index Nintendo VFXB emitter sets and their nested emitter definitions."""
    if len(data) < 96 or data[:8] != b'VFXB    ' or data[12:14] != b'\xff\xfe':
        raise ValueError('Expected little-endian VFXB')
    if struct.unpack_from('<I', data, 28)[0] != len(data):
        raise ValueError('Truncated VFXB')
    visited = set()

    def section(pos, kind, limit):
        if pos < 64 or pos + 32 > limit or pos in visited:
            raise ValueError('Invalid VFXB section offset')
        visited.add(pos)
        tag, size, first, sibling, _, body, _, count = struct.unpack_from('<4s6iI', data, pos)
        if tag != kind or not 32 <= body <= size or pos + size > limit:
            raise ValueError('Invalid VFXB section')
        if (first == -1) != (count == 0) or count > len(data) // 32:
            raise ValueError('Invalid VFXB child list')
        node = dict(offset=pos, size=size, children=[])
        if kind != b'ESTA':
            name = pos + body + 16
            if name >= pos + size:
                raise ValueError('Missing VFXB name')
            node['name'] = data[name:min(name+64, pos+size)].partition(b'\0')[0].decode('utf-8')
        # Nested EMTR sections follow the parent's payload and count toward
        # the containing ESET. Sibling offsets skip the entire child tree.
        bound = limit if kind == b'EMTR' else pos + size
        child = pos + first
        for index in range(count):
            item, step = section(child, b'ESET' if kind == b'ESTA' else b'EMTR', bound)
            node['children'].append(item)
            if (step == -1) != (index == count-1) or (step != -1 and step < item['size']):
                raise ValueError('Invalid VFXB sibling list')
            child += step
        return node, sibling

    root, _ = section(64, b'ESTA', len(data))
    return root['children']


def _json(value):
    return json.dumps(value, allow_nan=False, separators=(',', ':')).encode()


def _write(bundle, name, data):
    # A fixed ZIP timestamp makes identical input produce identical archives.
    info = ZipInfo(name)
    info.compress_type = ZIP_DEFLATED
    bundle.writestr(info, data)


def _textures(bundle, data):
    from .source_models import decode_texture, sword
    result = []
    for tex in sword.bntx.textures(data):
        w, h, pixels = decode_texture(tex)
        if len(pixels) != w * h * 4 or (w, h) != (tex['width'], tex['height']):
            raise ValueError(f'Invalid decoded texture {tex["name"]}')
        name = 'textures/' + sha256(pixels).hexdigest() + '.rgba'
        if name not in bundle.NameToInfo:
            _write(bundle, name, pixels)
        result.append(dict(name=tex['name'], width=w, height=h, srgb=tex['srgb'],
                           format=tex['format'], rgba=name))
    return result


def _source(bundle, path, data, decoded=None):
    meta = dict(source='source/' + path, sha256=sha256(data).hexdigest())
    _write(bundle, meta['source'], data)
    if decoded is not None:
        meta['track'] = 'tracks/' + path + '.json'
        _write(bundle, meta['track'], _json(decoded))
    return meta


def _particle(bundle, path):
    from .source_models import ModelPak
    archive = f'archive/battle/effect/{Path(path).stem}.gfpak'
    data = ModelPak(SWORD / archive).read('bin/' + path)
    if data is None:
        raise ValueError(f'No matching {path} in {archive}')
    meta = _source(bundle, path, data)
    meta.update(archive=archive, sets=emitters(data))
    start = data.find(b'BNTX\0\0\0\0')
    meta['textures'] = _textures(bundle, data[start:]) if start >= 0 else []
    return meta


def _ball(bundle):
    from .source_models import ModelPak, sword
    pak = ModelPak(SWORD / BALL)
    textures = []
    model = None
    for index in range(len(pak.entries)):
        data = pak.read_index(index)
        if data.startswith(b'BNTX'):
            textures.extend(_textures(bundle, data))
        elif not data.startswith(b'BNSH'):
            if model is not None:
                raise ValueError('Ambiguous Max Ball geometry')
            model = sword.read_model(data)
            meta = _source(bundle, Path(BALL).stem + '.gfbmdl', data, model)
            meta.update(archive=BALL, index=index, hash=f'{pak.hashes[index]:016x}')
    if model is None or not model['meshes'] or not model['skeleton']:
        raise ValueError('Missing Max Ball geometry')
    if set(model['textures']) != {t['name'] for t in textures}:
        raise ValueError('Unresolved Max Ball texture references')
    meta['textures'] = textures
    return meta


def _export(bundle):
    from .source_models import sword
    refs, motions = set(), set()
    assets = {}
    for name in SEQUENCES:
        path = f'battle/waza/sequence/{name}.bseq'
        data = (SWORD / path).read_bytes()
        scene = sequence(data)
        assets[path] = _source(bundle, path, data, scene)
        for event in scene['events']:
            refs.update(event.get('assets', ()))
    # eg_ball02 chooses its camera by trainer identity at run time. Keep
    # their start/loop/end camera sets alongside explicit sequence references.
    cameras = {}
    for path in sorted((SWORD / 'battle/waza/camera/eg_ball').glob('eg_ball02_tr*_start_cam.gfbcama')):
        trainer = path.name[len('eg_ball02_'):-len('_start_cam.gfbcama')]
        cameras[trainer] = {}
        for stage in ('start', 'loop', 'end'):
            track = path.with_name(f'eg_ball02_{trainer}_{stage}_cam.gfbcama')
            ref = track.relative_to(SWORD).as_posix()
            cameras[trainer][stage] = ref
            refs.update((ref, ref[:-1]))
    for path in sorted(refs):
        ext = Path(path).suffix
        if ext == '.ptcl':
            assets[path] = _particle(bundle, path)
            continue
        data = (SWORD / path).read_bytes()
        if ext in ('.gfbcam', '.gfbcama'):
            assets[path] = _source(bundle, path, data, camera(data, ext == '.gfbcama'))
        elif ext == '.gfbmdl':
            assets[path] = _source(bundle, path, data, sword.read_model(data))
        elif ext == '.gfbanmcfg':
            clips = sorted({ANIMATIONS + '/' + n.decode('ascii') for n in
                            re.findall(rb'([a-zA-Z0-9_]+\.gfbanm)\0', data)})
            if not clips:
                raise ValueError(f'No clips in {path}')
            assets[path] = _source(bundle, path, data)
            assets[path]['clips'] = clips
            motions.update(clips)
        else:
            raise ValueError(f'Unhandled asset {path}')
    # The trainer determines this motion at run time. Include the player
    # and every trainer variant for this object, excluding capture motions.
    throws = sorted(p.relative_to(SWORD).as_posix() for p in (SWORD / ANIMATIONS).glob(
        'ob0304_00_*_ba0120_g_ballthrow01_end.gfbanm'))
    if not any('_pc0002_' in path for path in throws):
        raise ValueError('Missing player Max Ball throw')
    for path in sorted(motions.union(throws)):
        data = (SWORD / path).read_bytes()
        assets[path] = _source(bundle, path, data, motion(data))
    manifest = dict(version=1, game='sword-upd', sequences=SEQUENCES,
                    ball=_ball(bundle), throws=throws, trainer_cameras=cameras,
                    assets=assets)
    _write(bundle, 'manifest.json', _json(manifest))
    return manifest


def export(output=OUTPUT):
    """Write a package only after every timeline dependency has resolved."""
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=output.parent, delete=False) as stream:
        temp = Path(stream.name)
    try:
        with ZipFile(temp, 'w') as bundle:
            manifest = _export(bundle)
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)
    return manifest
