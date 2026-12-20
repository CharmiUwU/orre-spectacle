"""Sword/Shield Pokémon (GFBMDL + BNTX + GFBANM in a GFPAK) as the converter's plain model:
skeleton (Euler XYZ, cm), meshes (model space, skinned), materials (albedo texture, UV transform), battle motions."""
import math, struct
import gfpak, bntx
from fb import T

ATTR_FMT = {0: ('f', 4), 1: ('e', 2), 3: ('B', 1), 8: ('B', 1)}   # float, half, byte, unorm byte

def quat(x, y, z):
    # (48 bits: the largest component's index in bits 0-1, then three 15-bit components spread over +-pi/4, the
    # largest one always positive. Read over +-1/sqrt(2) with bit 2 as its sign, the poses came out up to ~15 degrees
    # off the skeleton's own rest pose, and a bone jumped wherever the largest component changed: Sizzlipede's Waist
    # turned upright for half its idle. Over +-pi/4 with bit 2 left alone, the fixed tracks match the rest pose exactly
    # and the jumps went from 389 to 110 in 200 idles, the rest being real fast moves.)
    pack = (z << 32) | (y << 16) | x
    ex = lambda i: i / 0x7FFF * (math.pi / 2) - math.pi / 4
    q = [ex((pack >> 3) & 0x7FFF), ex((pack >> 18) & 0x7FFF), ex((pack >> 33) & 0x7FFF)]
    m = math.sqrt(max(0.0, 1 - sum(v * v for v in q)))
    q.insert(pack & 3, m)
    n = math.sqrt(sum(v * v for v in q)) or 1.0
    return [v / n for v in q]

def quat_to_euler(q):
    qx, qy, qz, qw = q
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    r00 = 1 - 2 * (yy + zz); r10 = 2 * (xy + wz); r20 = 2 * (xz - wy)
    r21 = 2 * (yz + wx); r22 = 1 - 2 * (xx + yy); r12 = 2 * (yz - wx); r11 = 1 - 2 * (xx + zz)
    sy = -r20
    if abs(sy) < 0.999999:
        return (math.atan2(r21, r22), math.asin(max(-1.0, min(1.0, sy))), math.atan2(r10, r00))
    return (math.atan2(-r12, r11), math.copysign(math.pi / 2, sy), 0.0)

def read_model(data):
    r = T.root(data)
    tex_names = r.vstrs(2)
    mats = []
    for m in r.vtables(6):
        maps = {t.str(0): tex_names[t.sc(1, 'i')] for t in m.vtables(11)}
        wraps = {t.str(0): (t.table(2).sc(1, 'I'), t.table(2).sc(2, 'I')) if t.has(2) else (0, 0) for t in m.vtables(11)}
        values = {}
        for v in m.vtables(13):
            values[v.str(0)] = v.sc(1, 'f')
        switches = {v.str(0): v.sc(1, 'B') for v in m.vtables(12)}
        colours = {}
        if m.has(14):   # (the colour constants: BaseColor0, LayerColor0... what the fire and smoke shaders colour by)
            for v in m.vtables(14):
                c = v.scs(1, '4f')
                if c:
                    colours[v.str(0)] = c
        mats.append({'name': m.str(0), 'shader': m.str(1), 'maps': maps, 'wraps': wraps, 'values': values, 'switches': switches,
                     'colours': colours})
    bones = []
    for b in r.vtables(9):
        bones.append({'name': b.str(0), 'type': b.sc(1, 'I'), 'parent_index': b.sc(2, 'i', -1), 'visible': b.sc(4, 'B'),
                      'scale': b.scs(5, '3f', (1.0, 1.0, 1.0)), 'rotation': b.scs(6, '3f', (0.0, 0.0, 0.0)),
                      'translation': b.scs(7, '3f', (0.0, 0.0, 0.0)), 'flags': 0, 'rigid_check': b.has(10)})
    for b in bones:
        p = b['parent_index']
        b['parent'] = bones[p]['name'] if 0 <= p < len(bones) and p != bones.index(b) else ''
    # (a vertex's bone indices count the skinning bones alone: those without a rigid-check table, in the skeleton's order)
    skin = [i for i, b in enumerate(bones) if not b['rigid_check']]
    groups = [(g.sc(0, 'I'), g.sc(1, 'I')) for g in r.vtables(7)]
    meshes = []
    for gi, (bone_index, mesh_index) in enumerate(groups):
        me = r.vtables(8)[mesh_index]
        attrs = [(a.sc(0, 'I'), a.sc(1, 'I'), a.sc(2, 'I')) for a in me.vtables(1)]
        stride = sum(ATTR_FMT[f][1] * n for _, f, n in attrs)
        n, start = me.vec(2)
        nv = n // stride
        cols = {}
        off = 0
        for kind, f, cnt in attrs:
            fmt, size = ATTR_FMT[f]
            vals = []
            for k in range(nv):
                vals.append(struct.unpack_from('<%d%s' % (cnt, fmt), data, start + k * stride + off))
            if f == 8: vals = [tuple(x / 255 for x in v) for v in vals]
            cols[kind] = vals
            off += size * cnt
        weights = []
        for k in range(nv):
            ids = cols.get(11, [(0,)])[k] if 11 in cols else (bone_index,)
            ws = cols.get(12, [(1.0,)])[k] if 12 in cols else (1.0,)
            pairs = [(skin[i] if 11 in cols and i < len(skin) else i, w) for i, w in zip(ids, ws) if w > 0]
            weights.append(pairs or [(bone_index, 1.0)])
        for poly in me.vtables(0):
            idx = poly.vsc(1, 'H')
            used = sorted(set(idx))
            remap = {v: i for i, v in enumerate(used)}
            pick = lambda key: [cols[key][v] for v in used] if key in cols else []
            meshes.append({
                'name': '%s_%d' % (mats[poly.sc(0, 'I')]['name'], gi), 'material': mats[poly.sc(0, 'I')]['name'], 'bone': bone_index,
                'positions': pick(0), 'normals': [v[:3] for v in pick(1)], 'uv0': pick(3), 'uv1': pick(4),
                'colors': [tuple(x / 255 for x in c) for c in pick(7)], 'weights': [weights[v] for v in used],
                'triangles': [(remap[idx[k]], remap[idx[k + 1]], remap[idx[k + 2]]) for k in range(0, len(idx) - 2, 3)],
            })
    return {'skeleton': bones, 'materials': {m['name']: m for m in mats}, 'meshes': meshes, 'textures': tex_names}

def _track(t, kind, n_frames, read, size):
    """every frame's value of a vector/quat track: kind 1 fixed, 2 one per frame, 3 framed16, 4 framed8"""
    if kind == 0 or t is None: return None
    b = t.b
    if kind == 1:
        o = t.struct_at(0); return [read(b, o)] * n_frames
    if kind == 2:
        n, p = t.vec(0); vals = [read(b, p + size * k) for k in range(n)]
        return [vals[min(k, n - 1)] for k in range(n_frames)]
    frames = t.vsc(0, 'H' if kind == 3 else 'B')
    n, p = t.vec(1); vals = [read(b, p + size * k) for k in range(n)]
    keys = {}
    for f, v in zip(frames, vals): keys[f] = v
    ks = sorted(keys)
    out = []
    for f in range(n_frames):
        lo = max([k for k in ks if k <= f] or [ks[0]]); hi = min([k for k in ks if k >= f] or [ks[-1]])
        if lo == hi: out.append(keys[lo]); continue
        a = (f - lo) / (hi - lo); va, vb = keys[lo], keys[hi]
        if len(va) == 4 and sum(x * y for x, y in zip(va, vb)) < 0: vb = [-x for x in vb]
        v = [x + (y - x) * a for x, y in zip(va, vb)]
        if len(v) == 4:
            l = math.sqrt(sum(x * x for x in v)) or 1.0; v = [x / l for x in v]
        out.append(tuple(v))
    return out

def read_motion(data, fps_out=30, unit=1.0):
    """gfmotion's shape: {'frames', 'loop', 'bones': {name: {'is_axis_angle': False, 'tracks': 9 key lists}}}"""
    r = T.root(data)
    info = r.table(0)
    frames, fps = info.sc(1, 'I'), info.sc(2, 'I') or 30
    step = fps / fps_out
    n_out = max(1, int((frames - 1) / step) + 1)
    vec = lambda b, o: struct.unpack_from('<3f', b, o)
    q = lambda b, o: quat(*struct.unpack_from('<3H', b, o))
    bones = {}
    for bt in (r.table(1).vtables(0) if r.has(1) else []):
        name = bt.str(0)
        s = _track(bt.table(2) if bt.has(2) else None, bt.sc(1, 'B'), frames, vec, 12)
        rt = _track(bt.table(4) if bt.has(4) else None, bt.sc(3, 'B'), frames, q, 6)
        tr = _track(bt.table(6) if bt.has(6) else None, bt.sc(5, 'B'), frames, vec, 12)
        tracks = [[] for _ in range(9)]
        for k in range(n_out):
            f = min(frames - 1, int(round(k * step)))
            if s:
                for c in range(3): tracks[c].append((k, s[f][c], 0.0))
            if rt:
                e = quat_to_euler(rt[f])
                for c in range(3): tracks[3 + c].append((k, e[c], 0.0))
            if tr:
                for c in range(3): tracks[6 + c].append((k, tr[f][c] * unit, 0.0))
        bones[name] = {'is_axis_angle': False, 'tracks': tracks}
    return {'frames': n_out - 1, 'loop': False, 'bones': bones, 'visibility': {}, 'constants': {}, 'uv': {}}

# Sword's battle motions by name, for Colosseum's kinds (switch2pkx.SLOT_NAMES)
BATTLE = {'idle': ['ba10_waitA01', 'ba10_waitB01'], 'physical': ['ba20_buturi01', 'ba20_buturi02'],
          'special': ['ba21_tokusyu01', 'ba21_tokusyu02'], 'damage': ['ba30_damageS01'], 'faint': ['ba41_down01'],
          'roar': ['ba02_roar01'], 'land': ['ba01_land01'], 'extra': ['ba50_wideuse01']}

def load(pak_path, model_id, max_texture=256, shiny=False):
    p = gfpak.GFPak(pak_path)
    base = 'bin/pokemon/%s/' % model_id
    mdl = p.read(base + 'mdl/%s%s.gfbmdl' % (model_id, '_rare' if shiny else ''))
    model = read_model(mdl)
    textures = {}
    for name in model['textures']:
        d = p.read(base + 'mdl/%s.bntx' % name)
        if not d: continue
        for t in bntx.textures(d):
            w, h, px = bntx.decode(t, max_texture)
            textures[name] = {'name': name, 'width': w, 'height': h, 'rgba': px, 'source': (t['width'], t['height'], t['format'])}
    model['texture_data'] = textures
    motions = {}
    for kind, names in BATTLE.items():
        for n in names:
            d = p.read(base + 'anm/%s_%s.gfbanm' % (model_id, n))
            if d:
                motions.setdefault(kind, []).append((n, read_motion(d)))
    swap = {'physical': 'special', 'special': 'physical', 'damage': 'roar', 'faint': 'damage', 'idle': 'land'}
    report = {}
    for kind in ('idle', 'physical', 'special', 'damage', 'faint'):
        if kind in motions:
            report[kind] = motions[kind][0][0]
        elif swap[kind] in motions:
            motions[kind] = motions[swap[kind]][:1]; report[kind] = 'fallback: ' + motions[kind][0][0]
        else:
            report[kind] = 'missing'
    model['motions'], model['motion_report'] = motions, report
    model['eyes'] = 'not mapped (Sword/Shield eyes are a texture atlas moved by material animations)'
    return model
