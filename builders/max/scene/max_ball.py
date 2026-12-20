"""Bake Sword eg_ball01 into a two-rig, 60 Hz, little-endian RACT v1.

Call write(path) or run python -m arena.max_ball after arena.max_scene.
Draw by sequence tick t, with pc=0 for p2 (female) and pc=1 for p1 (male).

* rig 1 is the ordinary Ball. Use frame pc*262 + t for t=0..261.
* rig 0 is the Max Ball. Use frame pc*414 + t-81 for t=261..494.
  Its invisible preceding keys preserve attachment trajectories from t=81.
  The expanding shell is visible 261..275, the solid shell from 276 onward.
* Through t=449 positions use the trainer's local centimetres. At 450 switch
  to eg_land01_m and the branch 123 camera. Apply the same scene anchors as
  the original timeline (see read_anchors). No centering or rescaling baked in.

The Max rig retains its two ordinary RACT albedos. Its additional four maps
and trailing RMSH block supply max_shell.inc with the source material and
per-tick constants. The standard decoder skips the block via the rig size.

After both standard rigs the RBAL v1 trailer has five u32 after its magic
(version, padded JSON length, Max frame count, normal frame count, joint count),
then UTF-8 timing metadata followed by little-endian row-major float32 affine
matrices [Max frame, joint, 3, 4] and ordinary Ball matrices [frame, 3, 4].
"""
from __future__ import annotations

import json
from pathlib import Path
import struct
from tempfile import NamedTemporaryFile
from zipfile import ZipFile

import numpy as np
from scipy.spatial.transform import Rotation

from .dynamax import SWORD
from .max_scene import ANIMATIONS, OUTPUT as SCENE
from .ultra_actor import FILE, RIG, PART, STATIC, TEX, _pack_poses

OUTPUT = SCENE.with_name('max-ball.ract')
FPS = 60
START, LAND, END, HAND = 81, 450, 494, 262
ANCHORS = ('loc_attach', 'Waist', 'loc_upper', 'loc_lower')
TRAILER = struct.Struct('<4s5I')
SHELL = struct.Struct('<4s3I')
SHELL_MAPS = ('Col0ColChangeTex', 'SpecularMap', 'SphereMapTex', 'LightTblTex')


def _samples(channel, default, frames, rotation=False):
    """Match GF's packed tracks, retaining the last value at duplicate keys."""
    t = np.arange(frames)
    if not channel:
        return np.broadcast_to(default, (frames, len(default)))
    keys = np.asarray(channel['frames'], dtype=int)
    values = np.asarray(channel['values'], dtype=float)
    if len(keys) != len(values) or not len(keys) or np.any(np.diff(keys) < 0):
        raise ValueError('Invalid Sword motion keys')
    keep = np.r_[np.diff(keys) > 0, True]
    keys, values = keys[keep], values[keep]
    if len(keys) == 1:
        return np.broadcast_to(values[0], (frames, len(default)))
    if not rotation:
        return np.column_stack([np.interp(t, keys, column) for column in values.T])
    # Sword interpolates the nearest signed quaternion and renormalizes.
    hi = np.clip(keys.searchsorted(t), 1, len(keys) - 1)
    lo = hi - 1
    blend = np.clip((t - keys[lo]) / (keys[hi] - keys[lo]), 0., 1.)[:, None]
    a, b = values[lo], values[hi]
    b = np.where((a * b).sum(axis=1, keepdims=True) < 0, -b, b)
    q = a + blend * (b - a)
    return q / np.linalg.norm(q, axis=1, keepdims=True)


def sample_clip(model, clip):
    """Return world transforms [frame, bone, 4, 4] for every model joint."""
    frames = clip['frames']
    bones = model['skeleton']
    world = np.zeros((frames, len(bones), 4, 4), dtype=float)
    scales = []
    for i, bone in enumerate(bones):
        parent = bone['parent_index']
        if parent >= i or parent < -1:
            raise ValueError('Expected a parent-first Sword skeleton')
        channel = clip['joints'].get(bone['name'], {})
        pos = _samples(channel.get('translation'), bone['translation'], frames)
        scale = _samples(channel.get('scale'), bone['scale'], frames)
        rest = Rotation.from_euler('xyz', bone['rotation']).as_quat()
        q = _samples(channel.get('rotation'), rest, frames, True)
        axes = Rotation.from_quat(q).as_matrix() * scale[:, None, :]
        scales.append(scale)
        local = world[:, i]
        # Segment-scale compensation. The parent's scale moves the pivot but
        # the child joint's own scale controls the geometry about that pivot.
        if parent >= 0 and bone['type'] == 1:
            s = scales[parent][:, :, None]
            np.divide(axes, s, out=axes, where=np.abs(s) > 1e-8)
        local[:, :3, :3] = axes
        local[:, :3, 3] = pos
        local[:, 3, 3] = 1.
        if parent >= 0:
            local[:] = world[:, parent] @ local
    if not np.isfinite(world).all():
        raise ValueError('Invalid Sword pose matrices')
    return world




def bind_matrices(model):
    """Return the unanimated world matrices [bone, 4, 4] before inversion."""
    return sample_clip(model, dict(frames=1, joints={}))[0]


def _visibility(raw, frames):
    """Decode the source GF visibility bitset. Each index names one shape."""
    from .source_models import sword
    clip = sword.T.root(raw)
    tracks = {}
    if not clip.has(3):
        return tracks
    for node in clip.table(3).vtables(0):
        kind = node.sc(1, 'B')
        data = node.table(2)
        if kind == 1:
            states = np.full(frames, bool(data.sc(0, 'B')))
        elif kind in (3, 4):
            times = np.asarray(data.vsc(0, 'H' if kind == 3 else 'B'))
            values = np.unpackbits(np.frombuffer(data.vbytes(1), 'u1'), bitorder='little')
            if not len(times) or times[0] != 0 or np.any(np.diff(times) <= 0) or len(values) < len(times):
                raise ValueError('Invalid Max Ball visibility keys')
            states = values[times.searchsorted(np.arange(frames), side='right')-1].astype(bool)
        else:
            raise ValueError(f'Unknown visibility encoding {kind}')
        tracks[node.str(0)] = states
    return tracks


def _ordinary():
    """The normal Poké Ball is group 4, attached to trainer 7's loc_ob_ball."""
    from .source_models import ModelPak, sword, decode_texture
    pak = ModelPak(SWORD / 'archive/chara/data/ob/mdl/ob0204_00_monsterball.gfpak')
    model = sword.read_model(pak.read_index(4))
    maps = {}
    for index in range(len(pak.entries)):
        data = pak.read_index(index)
        if data.startswith(b'BNTX'):
            for tex in sword.bntx.textures(data):
                if tex['name'] in model['textures']:
                    w, h, rgba = decode_texture(tex)
                    maps[tex['name']] = np.frombuffer(rgba, 'u1').reshape(h, w, 4)
    return model, maps


def _material(mat, maps):
    """Resolve Sword's baked albedo and its optional RGB color-change map."""
    color = maps[mat['maps']['Col0Tex']]
    if mat['switches'].get('UseCol0ColorChange'):
        mask = maps[mat['maps']['Col0ColChangeTex']][:, :, :3].astype('f4') / 255.
        colors = np.asarray([mat['colours'][key][:3] for key in
                             ('Col0SkinColor', 'Col0PrimaryColor', 'Col0SecondaryColor')], 'f4')
        color = color.copy()
        color[:, :, :3] = np.rint((mask @ colors * color[:, :, :3]).clip(0, 255))
    h, w = color.shape[:2]
    # GX/RACT number wrap modes clamp/repeat/mirror. GF uses repeat/clamp/mirror.
    modes = [({0: 1, 1: 0, 2: 2})[v] for v in mat['wraps']['Col0Tex']]
    return TEX.pack(w, h, *modes) + color.tobytes()


def _shell_data(material, maps, tracks):
    """Build CharaObjShader input maps and original SESD material channels."""
    if material['shader'] != 'CharaObjShader':
        raise ValueError('Unexpected Max Ball material')
    textures = []
    for key in SHELL_MAPS:
        pixels = maps[material['maps'][key]]
        h, w = pixels.shape[:2]
        wrap = [{0: 1, 1: 0, 2: 2}[mode] for mode in material['wraps'][key]]
        textures.append(TEX.pack(w, h, *wrap) + pixels.tobytes())
    colors = material['colours']
    values = material['values']
    # One row per scene tick. Authored colors can be brighter than 1.0.
    keys = ('Col0PrimaryColor', 'Col0SecondaryColor', 'ConstantColor',
            'RimColor', 'RimColorShadow', 'ConstantColorSd0')
    params = np.zeros((END+1, 8, 4), '<f4')
    for i, name in enumerate(keys):
        params[:, i, :3] = colors[name][:3]
    params[:, 6] = [values[k] for k in ('RimPower', 'RimStrength', 'SpecularPower', 'SpecularScale')]
    params[:, 7] = [values[k] for k in ('RimColorVal', 'LightTblIndex', 'SphereMapColorVal', 'LightMul')]
    ticks = np.arange(END+1)
    for event in tracks:
        if event['group'] != 1 or 'parameter' not in event:
            continue
        key = event['parameter']
        first, last = event['start'], event['end']
        if key == 'RimPower':
            params[first:last+1, 6, 0] = event['values'][0]
        elif key in keys:
            weight = np.clip((ticks-first) / (last-first), 0., 1.) if first < last else ticks >= first
            rgb = params[:, keys.index(key), :3]
            rgb += (np.array(event['values']) - rgb) * weight[:, None]
    return textures, SHELL.pack(b'RMSH', 1, END+1, params.shape[1]) + params.tobytes()


def _rig(model, maps, skin, visible, tracks=None):
    """Bake the complete palette. Both original balls have rigid one-bone weights."""
    parts, indices, textures, lookup = [], [], [], {}
    vertex_count = sum(len(mesh['positions']) for mesh in model['meshes'])
    static = np.empty(vertex_count, dtype=STATIC)
    poses = np.empty((len(skin), vertex_count, 6), dtype='f4')
    vi = ii = 0
    for mesh in model['meshes']:
        name = mesh['material']
        mat = model['materials'][name]
        if name not in lookup:
            pixels = _material(mat, maps)
            if pixels not in textures:
                textures.append(pixels)
            lookup[name] = textures.index(pixels)
        xyz = np.asarray(mesh['positions'])
        normals = np.asarray(mesh['normals'])
        count = len(xyz)
        subset = slice(vi, vi + count)
        weights = mesh['weights']
        if (len(weights) != count or any(len(row) != 1 or row[0][1] != 1. for row in weights)):
            raise ValueError('Unexpected Max Ball skin weights')
        palette = np.asarray([row[0][0] for row in weights])
        for bone in np.unique(palette):
            if bone < 0 or bone >= skin.shape[1]:
                raise ValueError('Invalid Max Ball bone index')
            select = np.flatnonzero(palette == bone)
            matrix = skin[:, bone]
            poses[:, vi+select, :3] = (matrix[:, :3, :3] @ xyz[select].T + matrix[:, :3, 3:4]).transpose(0, 2, 1)
            # The original Ball bones animate with uniform scaling only.
            poses[:, vi+select, 3:] = (matrix[:, :3, :3] @ normals[select].T).transpose(0, 2, 1)
        shape = model['skeleton'][mesh['bone']]['name']
        if shape in visible:
            # Hidden parts must submit no fragments in an unmodified RACT reader.
            # Collapse their triangle area only on frames named in the clip.
            poses[~visible[shape], subset, :3] = 0
        uv = np.asarray(mesh['uv0'])
        static['uv'][subset, 0] = uv[:, 0]
        static['uv'][subset, 1] = 1. - uv[:, 1]
        static['rgba'][subset] = np.rint(np.asarray(mesh['colors']) * 255)
        idx = np.asarray(mesh['triangles'], '<u4').reshape(-1)
        if not len(idx) or idx.max() >= count:
            raise ValueError('Invalid Max Ball triangle')
        parts.append(PART.pack(ii, len(idx), lookup[name], 0))
        indices.append((idx + vi).tobytes())
        vi += count
        ii += len(idx)
    lo = poses[:, :, :3].min(axis=(0, 1))
    hi = poses[:, :, :3].max(axis=(0, 1))
    unit = float(np.maximum(-lo, hi).max()) / 32760
    if not 0 < unit < 1 or not np.isfinite(static['uv']).all():
        raise ValueError('Invalid Max Ball coordinates')
    packed = _pack_poses(poses, unit)
    shell = b''
    if tracks is not None:
        if lookup != {'obj00': 0, 'obj01': 1} or len(textures) != 2:
            raise ValueError('Unexpected shell material slots')
        extra, shell = _shell_data(model['materials']['obj00'], maps, tracks)
        textures.extend(extra)
    payload = b''.join([*parts, *indices, static.tobytes(), packed.tobytes(), *textures, shell])
    size = RIG.size + len(payload)
    header = RIG.pack(len(skin), vi, ii, len(parts), len(textures), unit, *lo, *hi, size, 0, 0, 0)
    return header + payload


def _clip(bundle, manifest, name):
    asset = manifest['assets'][ANIMATIONS + '/' + name + '.gfbanm']
    clip = json.loads(bundle.read(asset['track']))
    if clip['fps'] != FPS:
        raise ValueError(f'Unexpected frame rate for {name}')
    return clip, _visibility(bundle.read(asset['source']), clip['frames'])


def _retarget(matrices, socket, attach, waist, release):
    """Drive the held shot from the second original trainer's moving socket.

    There is a single PC0002 Ball clip for two PC rigs. Preserve its authored
    flight displacement after the last hand contact. Rotating that path by the
    PC0001 wrist offset would send it away from the original camera.
    """
    end = release + 1
    target = socket[:end].copy()
    target[:, :3, :3] /= np.linalg.norm(target[:, :3, :3], axis=1, keepdims=True)
    delta = target @ np.linalg.inv(matrices[:end, attach])
    result = matrices.copy()
    result[:end] = delta[:, None] @ matrices[:end]
    origin = matrices[end:, waist, :3, 3]
    shift = result[release, waist, :3, 3] - matrices[release, waist, :3, 3]
    flight = np.repeat(delta[-1][None], len(origin), axis=0)
    flight[:, :3, 3] = origin + shift - origin @ delta[-1, :3, :3].T
    result[end:] = flight[:, None] @ matrices[end:]
    return result


def _maximum(bundle, manifest, sockets, tracks):
    entry = manifest['ball']
    model = json.loads(bundle.read(entry['track']))
    maps = {t['name']: np.frombuffer(bundle.read(t['rgba']), 'u1').reshape(t['height'], t['width'], 4)
            for t in entry['textures']}
    throw, masks = _clip(bundle, manifest, 'ob0304_00_pc0002_00_ba0120_g_ballthrow01_end')
    land, landing = _clip(bundle, manifest, 'eg_land01_m')
    bones = [b['name'] for b in model['skeleton']]
    attach, waist, upper, lower = [bones.index(name) for name in ANCHORS]
    if throw['frames'] != 371 or land['frames'] < END-LAND+1:
        raise ValueError('Invalid throw or landing duration')
    original = sample_clip(model, throw)[:LAND-START]
    drop = sample_clip(model, land)[:END-LAND+1]
    distance = np.linalg.norm(original[:, waist, :3, 3] - original[:, attach, :3, 3], axis=1)
    release = int(np.flatnonzero(distance > .01)[0])
    if release != 332:
        raise ValueError('Unexpected Max Ball release frame')
    held = _retarget(original, sockets[1][START:], attach, waist, release)
    poses = np.concatenate((original, drop, held, drop))
    anchors = poses[:, [attach, waist, upper, lower], :3]
    shape_masks = {}
    for shape, track in masks.items():
        after = landing.get(shape, np.ones(len(drop), dtype=bool))
        shape_masks[shape] = np.tile(np.r_[track[:len(original)], after[:len(drop)]], 2)
    skin = poses @ np.linalg.inv(bind_matrices(model))
    return _rig(model, maps, skin, shape_masks, tracks), anchors


def _normal(sockets):
    model, maps = _ordinary()
    matrices = np.concatenate([q[:HAND] for q in sockets])
    skin = np.broadcast_to(matrices[:, None], (len(matrices), len(model['skeleton']), 4, 4))
    return _rig(model, maps, skin, {}), matrices[:, :3]


def _timeline(bundle, manifest):
    asset = manifest['assets']['battle/waza/sequence/eg_ball01.bseq']
    events = json.loads(bundle.read(asset['track']))['events']
    raw = bundle.read(asset['source'])
    tracks = []
    for e in events:
        group, cmd = e['group'], e['command']
        if group not in (1, 4) or e['conditions'].get('9', 123) != 123:
            continue
        data = raw[e['offset']:e['offset'] + e['size']]
        rec = dict(start=e['start'], end=e['end'], group=group, conditions=e['conditions'])
        if cmd in (124, 129):
            rec['position' if cmd == 124 else 'rotation'] = struct.unpack_from('<3f', data)
        elif cmd in (144, 145, 146):
            rec['material'] = data[:32].partition(b'\0')[0].decode('ascii')
            rec['parameter'] = data[32:64].partition(b'\0')[0].decode('ascii')
            rec['values'] = struct.unpack_from({144: '<3f', 145: '<f', 146: '<I'}[cmd], data, 64)
        elif cmd in (121, 122):
            rec['rig'] = int(cmd == 121)
            if e['end'] != (HAND-1 if cmd == 121 else END):
                raise ValueError('Changed Ball lifetime')
        else:
            continue
        tracks.append(rec)
    return dict(sequence='eg_ball01', branch=123, fps=FPS, actors=('p2', 'p1'),
                joints=ANCHORS, start=START, reveal=261, solid=276, release=413,
                landing=LAND, end=END, ordinary_end=HAND-1, tracks=tracks)


def write(path=OUTPUT, archive=SCENE):
    """Bake both trainer-local passes and the original landing without a render."""
    from .max_trainer import locator
    path = Path(path)
    sockets = [locator(pc) for pc in ('p2', 'p1')]
    with ZipFile(archive) as bundle:
        manifest = json.loads(bundle.read('manifest.json'))
        meta = _timeline(bundle, manifest)
        giant, anchors = _maximum(bundle, manifest, sockets, meta['tracks'])
    normal, hand = _normal(sockets)
    blob = json.dumps(meta, allow_nan=False, separators=(',', ':')).encode()
    blob += b' ' * (-len(blob) % 4)
    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=path.parent, delete=False) as handle:
        temp = Path(handle.name)
    try:
        with temp.open('wb') as out:
            out.write(FILE.pack(b'RACT', 1, 2, FPS, 0, 0, 0, 0))
            out.write(giant)
            out.write(normal)
            out.write(TRAILER.pack(b'RBAL', 1, len(blob), len(anchors), len(hand), len(ANCHORS)))
            out.write(blob)
            out.write(anchors.astype('<f4').tobytes())
            out.write(hand.astype('<f4').tobytes())
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)
    return meta


def read_anchors(path=OUTPUT):
    """Return (timing dict, Max transforms, ordinary transforms) without loading meshes."""
    with Path(path).open('rb') as source:
        if source.read(FILE.size) != FILE.pack(b'RACT', 1, 2, FPS, 0, 0, 0, 0):
            raise ValueError('Expected a 60 Hz two-rig RACT v1')
        for frames in (2 * (END-START+1), 2 * HAND):
            data = source.read(RIG.size)
            if len(data) != RIG.size:
                raise ValueError('Missing Ball rig header')
            rig = RIG.unpack(data)
            if rig[0] != frames or rig[-4] < RIG.size:
                raise ValueError('Invalid Ball rig')
            source.seek(rig[-4] - RIG.size, 1)
        data = source.read(TRAILER.size)
        if len(data) != TRAILER.size:
            raise ValueError('Missing Ball anchors')
        tag, version, size, giant, normal, count = TRAILER.unpack(data)
        if (tag, version, giant, normal, count) != (b'RBAL', 1, 2*(END-START+1), 2*HAND, len(ANCHORS)):
            raise ValueError('Invalid Ball anchor table')
        meta = json.loads(source.read(size))
        raw = source.read()
        split = giant*count*12
        if len(raw) != (split + normal*12)*4:
            raise ValueError('Invalid Ball matrix count')
        poses = np.frombuffer(raw, '<f4')
        return meta, poses[:split].reshape(giant, count, 3, 4), poses[split:].reshape(normal, 3, 4)
