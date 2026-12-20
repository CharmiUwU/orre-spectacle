"""Scarlet/Violet, Legends: Arceus and Legends: Z-A Pokémon (TRMDL, TRMSH + TRMBF, TRSKL, TRMTR, TRANM, BNTX, in
data.trpfs) as the converter's plain model, the same shape sword.py gives: skeleton (Euler XYZ, cm), meshes (model
space, skinned), materials (albedo texture, UV transform), battle motions. Their files are in metres: read as cm."""
import math
import struct
import bntx
from fb import T
from sword import read_motion

CM = 100.0
# vertex element formats: struct code, count, size, scale (unorm)
FMT = {0x14: ('4B', 4, 1 / 255), 0x16: ('4B', 4, None), 0x27: ('4H', 8, 1 / 65535), 0x2B: ('4e', 8, None),
       0x30: ('2f', 8, None), 0x33: ('3f', 12, None), 0x36: ('4f', 16, None), 0x24: ('I', 4, None)}
POSITION, NORMAL, TANGENT, BINORMAL, COLOR, UV, INDICES, WEIGHTS = 1, 2, 3, 4, 5, 6, 7, 8

def read_skeleton(data):
    r = T.root(data)
    nodes = r.vtables(1)
    bones = []
    for i, n in enumerate(nodes):
        t = n.table(1)
        sc, rot, tr = ((t.scs(k, '3f') for k in range(3)) if t else ((1.0, 1.0, 1.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)))
        bones.append({'name': n.str(0), 'parent_index': n.sc(4, 'i', -1), 'rig': n.sc(5, 'i', -1),
                      'scale': tuple(sc or (1.0, 1.0, 1.0)), 'rotation': tuple(rot or (0.0, 0.0, 0.0)),
                      'translation': tuple(x * CM for x in (tr or (0.0, 0.0, 0.0))), 'flags': 0})
    # (TRSKL f2, joint info by rig index: f0 segment scale compensate, as the 3DS bones' flag 1: a joint isn't scaled
    # with its parent; passed on, Enamorus's tail joints' 3x scales multiplied down the chain)
    joints = r.vtables(2)
    for b in bones:
        if 0 <= b['rig'] < len(joints) and joints[b['rig']].sc(0, 'B'):
            b['flags'] = 1
    for i, b in enumerate(bones):
        p = b['parent_index']
        b['parent'] = bones[p]['name'] if 0 <= p < len(bones) and p != i else ''
    rig = {b['rig']: i for i, b in enumerate(bones) if b['rig'] >= 0}
    return bones, rig

def read_materials(data):
    out = {}
    for m in T.root(data).vtables(1):
        maps = {t.str(0): t.str(1) for t in m.vtables(2)}
        vec4 = {}
        for v in m.vtables(7):
            o = v.struct_at(1)
            vec4[v.str(0)] = struct.unpack_from('<4f', v.b, o) if o else (0.0, 0.0, 0.0, 0.0)
        floats = {v.str(0): v.sc(1, 'f') for v in m.vtables(4)}
        shader = [(sh.str(0), {p.str(0): p.str(1) for p in sh.vtables(1)}) for sh in m.vtables(1)]
        out[m.str(0)] = {'name': m.str(0), 'maps': maps, 'vec4': vec4, 'floats': floats, 'shader': shader,
                         'alpha_type': m.str(15) if m.nfields() > 15 else None, '_wrap': _colour_wrap(m)}
    return out

# TRMTR samplers (material field 3): fields 0-8 the sampler state, 9 the U address mode, 10 the V one (0 wrap, 1 clamp,
# 6 mirror, 7 mirror once); a texture (field 2) names its sampler in its field 2 (absent: 0). Z-A's and Scarlet's
# bodies at UVScaleOffset 2,1 are half a body mirrored across its middle (Mega Meganium's, Mega Feraligatr's): drawn
# repeated instead, the other half of the body showed the texture's far edge (Meganium's mouth on a front leg, its claws
# along a flank). Only mirroring is carried (2, switch2pkx's MIRROR); clamp stays repeat, as before.
def _colour_wrap(m):
    try:
        tex = next((t for t in m.vtables(2) if t.str(0) == 'BaseColorMap'), None)
        if tex is None:
            return (0, 0)
        si = tex.sc(2, 'I') if tex.has(2) else 0
        smp = m.vtables(3)
        if si >= len(smp):
            return (0, 0)
        s = smp[si]
        mode = lambda f: 2 if (s.has(f) and s.sc(f, 'I') in (6, 7)) else 0
        return (mode(9), mode(10))
    except Exception:
        return (0, 0)

# TRACM (a motion's material and shape tracks): root f1 [{f0 shape name, f5 -> {f2 visibility: f0 kind (1: one value
# for the whole motion), f1 -> {f0 bool}}}]. The games keep a Pokémon's props hidden by it: Calyrex-Ice's lance, Mega
# Diancie's thrown stones, Hisuian Decidueye's arrows and two of its three cloaks, Mega Gallade's slash. Drawn, they
# hung in the air or lay on the ground beside the Pokémon. A shape the battle idle (or, without one, the field idle)
# holds hidden throughout is left out of the model; TRINITY_SHOW_HIDDEN=1 keeps them.
def hidden_shapes(read_anm, model_id):
    import os
    if os.environ.get('TRINITY_SHOW_HIDDEN') == '1':
        return set()
    d = None
    for n in BATTLE['idle'] + FALLBACK['idle']:
        n = n if n[:2].isdigit() and len(n.split('_')[0]) == 5 else None
        if n:
            d = read_anm('%s_%s.tracm' % (model_id, n))
            if d:
                break
    if not d:
        for p in PREFIXES:
            for n in FALLBACK['idle']:
                d = read_anm('%s_%s%s.tracm' % (model_id, p, n))
                if d:
                    break
            if d:
                break
    if not d:
        return set()
    def tbl(t, i):
        p = t.pos + t.off(i)
        return T(t.b, p + struct.unpack_from('<I', t.b, p)[0])
    out = set()
    try:
        r = T.root(d)
        for t in r.vtables(1):
            if not t.has(5):
                continue
            a = tbl(t, 5)
            if not a.has(2):
                continue
            b = tbl(a, 2)
            if not b.has(0) or not b.has(1) or t.b[b.pos + b.off(0)] != 1:
                continue
            c = tbl(b, 1)
            if not (c.has(0) and t.b[c.pos + c.off(0)]):
                out.add(t.str(0))
    except Exception:
        return set()
    return out

def read_meshes(msh, mbf, rig):
    r, b = T.root(msh), T.root(mbf)
    bufs = b.vtables(1)
    meshes = []
    for si, shape in enumerate(r.vtables(1)):
        buf = bufs[si]
        ib = buf.vtables(0)[0].vbytes(0); vb_t = buf.vtables(1)[0]
        nvb, vstart = vb_t.vec(0)
        acc = shape.vtables(3)[0]
        stride = acc.vtables(1)[0].sc(0, 'I')
        attrs = [(a.sc(1, 'I'), a.sc(2, 'I'), a.sc(3, 'I'), a.sc(4, 'I')) for a in acc.vtables(0)]
        nv = nvb // stride
        cols = {}
        for kind, layer, fmt, off in attrs:
            code, _size, scale = FMT[fmt]
            vals = [struct.unpack_from('<' + code, vb_t.b, vstart + k * stride + off) for k in range(nv)]
            if scale: vals = [tuple(x * scale for x in v) for v in vals]
            cols.setdefault((kind, layer), vals)
        index_size = {0: 1, 1: 2, 2: 4}[shape.sc(2, 'I')]
        idx_all = struct.unpack_from('<%d%s' % (len(ib) // index_size, 'BHI'[index_size // 2]), ib, 0)
        weights = []
        ids_c, ws_c = cols.get((INDICES, 0)), cols.get((WEIGHTS, 0))
        for k in range(nv):
            if ids_c and ws_c:
                pairs = [(rig.get(int(i), 0), w) for i, w in zip(ids_c[k], ws_c[k]) if w > 0]
            else:
                pairs = []
            weights.append(pairs or [(rig.get(0, 0), 1.0)])
        for part in shape.vtables(4):
            count, start, mat = part.sc(0, 'I'), part.sc(1, 'I'), part.str(3)
            idx = idx_all[start:start + count]
            used = sorted(set(idx)); remap = {v: i for i, v in enumerate(used)}
            pick = lambda key: [cols[key][v] for v in used] if key in cols else []
            meshes.append({
                'name': '%s_%d' % (mat, si), 'material': mat, 'bone': 0,
                'positions': [tuple(x * CM for x in p[:3]) for p in pick((POSITION, 0))],
                'normals': [tuple(n[:3]) for n in pick((NORMAL, 0))], 'uv0': [tuple(u[:2]) for u in pick((UV, 0))],
                'uv1': [tuple(u[:2]) for u in pick((UV, 1))], 'colors': pick((COLOR, 0)),
                'weights': [weights[v] for v in used],
                'triangles': [(remap[idx[k]], remap[idx[k + 1]], remap[idx[k + 2]]) for k in range(0, len(idx) - 2, 3)],
                'shape': shape.str(0)})
    return meshes

# battle motions by name, for Colosseum's kinds; a+b+c plays a, b, c one after another (start, loop once, end).
# Scarlet's own models number them 00xxx, ones carried over from Legends: Arceus 20xxx
def _both(*names):
    return [p + n for n in names for p in ('00', '20')]
BATTLE = {'idle': _both('001_battlewait01_loop', '000_defaultwait01_loop'),
          'physical': _both('400_attack01', '410_attack02'),
          'special': _both('450_rangeattack01') + ['%s450_rangeattack01_start+%s451_rangeattack01_loop+%s452_rangeattack01_end' % ((p,) * 3) for p in ('00', '20')]
                     + ['%s460_rangeattack02_start+%s461_rangeattack02_loop+%s462_rangeattack02_end' % ((p,) * 3) for p in ('00', '20')],
          'damage': _both('500_damage01') + ['%s500_damage01_start+%s501_damage01_loop+%s502_damage01_end' % ((p,) * 3) for p in ('00', '20')],
          'faint': ['%s520_down01_start+%s521_down01_loop' % (p, p) for p in ('00', '20')],
          'roar': _both('300_roar01')}

PREFIXES = ('00', '20', '10', '30')
# the nearest motion when a kind's own is missing, in order
FALLBACK = {'idle': ['000_defaultwait01_loop', '001_battlewait01_loop', '010_defaultidle01', '280_sleep01_loop'],
            'physical': ['450_rangeattack01', '460_rangeattack02_start', '410_attack02', '300_roar01', '320_refresh01', '550_glad01'],
            'special': ['400_attack01', '410_attack02', '300_roar01', '320_refresh01', '550_glad01'],
            'damage': ['510_stun01_start', '501_damage02', '563_hate01', '300_roar01'],
            'faint': ['520_down01_start', '280_sleep01_start', '510_stun01_start', '500_damage01']}

def load_motions(read, model_id, table):
    """{kind: [(name, motion)]} and {kind: what was used: its own, or 'fallback: name'}"""
    motions, report = {}, {}
    def get(n):
        parts = [read('%s_%s.tranm' % (model_id, k)) for k in n.split('+')]
        if parts[0] and (len(parts) == 1 or parts[1]):
            return chain([read_motion(d, unit=CM) for d in parts if d])
        return None
    for kind, names in table.items():
        for n in names:
            m = get(n)
            if m:
                motions.setdefault(kind, []).append((n, m))
        if kind in motions:
            report[kind] = motions[kind][0][0]
            continue
        for n in FALLBACK.get(kind, []):
            for p in PREFIXES:
                m = get(p + n)
                if m:
                    motions[kind] = [(p + n, m)]; report[kind] = 'fallback: ' + p + n; break
            if kind in motions:
                break
        else:
            report[kind] = 'missing'
    return motions, report

def apply_eyes(motions, eye):
    """blink once in the middle of each idle motion and close the eyes as it faints, from the model's eye01 motion
    (its eyelid bones): what it did"""
    bones = {}
    for n, b in eye['bones'].items():
        tr = b['tracks']
        if any(len(set(round(v, 4) for _f, v, _s in t)) > 1 for t in tr if t):
            bones[n] = tr
    if not bones:
        return 'eye01 moves no bone'
    n_eye = eye['frames'] + 1
    dev = [sum(abs(t[min(f, len(t) - 1)][1] - t[0][1]) for tr in bones.values() for t in tr if t) for f in range(n_eye)]
    closed = max(range(n_eye), key=lambda f: dev[f])
    def at(t, f):
        return t[min(f, len(t) - 1)][1] if t else None
    def put(mot, frame_of):
        for n, tr in bones.items():
            if n in mot['bones'] and any(mot['bones'][n]['tracks'][c] for c in range(9)):
                continue   # (the motion moves its eyelids itself)
            new = [[] for _ in range(9)]
            for k in range(mot['frames'] + 1):
                f = frame_of(k)
                for c in range(9):
                    if tr[c]:
                        new[c].append((k, at(tr[c], f), 0.0))
            mot['bones'][n] = {'is_axis_angle': False, 'tracks': new}
    for _n, m in motions.get('idle', []):
        start = max(0, (m['frames'] - n_eye) // 2)
        put(m, lambda k, s=start: k - s if s <= k < s + n_eye else 0)
    for _n, m in motions.get('faint', []):
        shut = int(m['frames'] * 0.35)
        put(m, lambda k, s=shut: closed if k >= s else 0)
    return 'blink in idle, shut on faint (%d eyelid bones)' % len(bones)

def chain(motions):
    """motions played one after another, as one"""
    if len(motions) == 1:
        return motions[0]
    out = {'frames': 0, 'loop': False, 'bones': {}, 'visibility': {}, 'constants': {}, 'uv': {}}
    start = 0
    names = set(n for m in motions for n in m['bones'])
    for m in motions:
        for n in names:
            dst = out['bones'].setdefault(n, {'is_axis_angle': False, 'tracks': [[] for _ in range(9)]})['tracks']
            src = m['bones'].get(n)
            for c in range(9):
                keys = src['tracks'][c] if src else []
                if not keys and dst[c]:
                    keys = [(0, dst[c][-1][1], 0.0)]
                dst[c].extend((start + f + (1 if start else 0), v, sl) for f, v, sl in keys)
        start += m['frames'] + (1 if start else 0)
    out['frames'] = start
    return out

TO_LIN = [((c / 255) / 12.92 if c <= 10 else ((c / 255 + 0.055) / 1.055) ** 2.4) for c in range(256)]

def to_srgb(x):
    x = min(1.0, max(0.0, x))
    return int(round(255 * (x * 12.92 if x <= 0.0031308 else 1.055 * x ** (1 / 2.4) - 0.055)))

IK_SHADE = 0.33

def bake(alb, mask, colours):
    """the albedo with colour layers painted over it: each layer k's colour (linear), times the albedo, where the mask's
    channel k is, in order"""
    w, h = mask['width'], mask['height']
    if alb and (alb['width'], alb['height']) != (w, h):
        w, h = max(w, alb['width']), max(h, alb['height'])
    def sample(t, x, y):
        tx, ty = x * t['width'] // w, y * t['height'] // h
        k = (ty * t['width'] + tx) * 4
        return t['rgba'][k:k + 4]
    out = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            a = sample(alb, x, y) if alb else b'\xff\xff\xff\xff'
            mk = sample(mask, x, y)
            base = [TO_LIN[a[0]], TO_LIN[a[1]], TO_LIN[a[2]]]
            c = list(base)
            for k, col in enumerate(colours):
                if not col or not mk[k]:
                    continue
                t = mk[k] / 255
                c = [c[i] + (col[i] * base[i] - c[i]) * t for i in range(3)]
            o = (y * w + x) * 4
            out[o:o + 4] = bytes((to_srgb(c[0]), to_srgb(c[1]), to_srgb(c[2]), a[3]))
    return {'width': w, 'height': h, 'rgba': bytes(out), 'source': alb['source'] if alb else mask['source']}

def load(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, vec4_override=None, colour_variant=None):
    """fs: trpfs.FS; folder like pokemon/data/pm1087/pm1087_00_00/; returns the model with texture_data,
    shiny_texture_data and motions. vec4_override: {material: {param: (x, y, z, w)}} put over both material sets'
    values before their colour layers are baked (a colour variant of the model's TRMMT, read_colour_variants)"""
    def read(n):
        if layout:
            n = (layout['anm'] if n.endswith('.tranm') else layout['mdl']) + n
        return fs.read(folder + n)
    mdl = T.root(read(model_id + '.trmdl'))
    # (TRMDL: f1 meshes [{f0 path}] (LOD 0 first), f2 skeleton {f0 path}, f3 materials [path])
    mesh_name = mdl.vtables(1)[0].str(0)
    skl_name = mdl.table(2).str(0)
    mtr_name = mdl.vstrs(3)[0]
    bones, rig = read_skeleton(read(skl_name))
    meshes = read_meshes(read(mesh_name), read(T.root(read(mesh_name)).str(2)), rig)
    mats = read_materials(read(mtr_name))
    rare = read(mtr_name.replace('.trmtr', '_rare.trmtr'))
    rare_mats = read_materials(rare) if rare else mats
    if colour_variant is not None:
        # (a plumage of the model's own TRMMT colour variants, put over the default the TRMTR gives)
        mmt = read(model_id + '.trmmt')
        cv = read_colour_variants(mmt) if mmt else {}
        vec4_override = dict(vec4_override or {})
        for mname, params in cv.items():
            for pname, by_variant in params.items():
                if colour_variant in by_variant:
                    vec4_override.setdefault(mname, {})[pname] = by_variant[colour_variant]
        if not cv:
            raise ValueError('colour variant %s asked for, but %s has no TRMMT colour variants' % (colour_variant, model_id))
    for mset in ((mats, rare_mats) if vec4_override else ()):
        for mname, params in vec4_override.items():
            if mname in mset:
                mset[mname]['vec4'] = dict(mset[mname]['vec4'], **params)
    model = {'skeleton': bones, 'meshes': meshes, 'materials_raw': mats, 'rare_materials_raw': rare_mats}
    def read_anm(n):
        try:
            return fs.read(folder + ((layout['anm'] + n) if layout else n))
        except Exception:
            return None
    hidden = hidden_shapes(read_anm, model_id)
    for mesh in meshes:
        if mesh.get('shape') in hidden:
            mesh['skip'] = True
    model['hidden_shapes'] = sorted(hidden)

    decoded = {}

    def decode(f, srgb_out=True):
        if f not in decoded:
            d = read(f)
            if not d:
                decoded[f] = None
            else:
                t = bntx.textures(d)[0]
                w, h, px = bntx.decode(t, max_texture)
                decoded[f] = {'width': w, 'height': h, 'rgba': px, 'source': (t['width'], t['height'], t['format'])}
        return decoded[f]

    def textures(mset, tag):
        """each material's albedo texture: the BaseColorMap, with its colour layers (LayerMaskMap's channels painting
        BaseColorLayer1-4 over it) baked in where it has them; keyed by texture, or texture and material when baked"""
        out, keys = {}, {}
        for name, m in mset.items():
            f = m['maps'].get('BaseColorMap')
            alb = decode(f) if f else None
            layers = int(dict(sum((list(p.items()) for _, p in m['shader']), [])).get('NumMaterialLayer', '1') or 1)
            mask = decode(m['maps']['LayerMaskMap']) if layers > 1 and m['maps'].get('LayerMaskMap') else None
            colours = [m['vec4'].get('BaseColorLayer%d' % k) for k in range(1, 5)]
            shader = m['shader'][0][0] if m['shader'] else ''
            if shader == 'IkCharacter':
                # (Legends: Z-A's toon shader: a layer left at exact black in both its colour and its shadow colour is
                # an unused slot (Mega Alakazam's and Mega Aerodactyl's materials share one mask and blank the others'
                # layers that way: painted, they came out black); and the flat colours are drawn half in their
                # ShadowingColorLayer by the game's toon light: baked at a third of the way to it, not fully lit)
                shadows = [m['vec4'].get('ShadowingColorLayer%d' % k) for k in range(1, 5)]
                for k, (col, sh) in enumerate(zip(colours, shadows)):
                    if col and tuple(col[:3]) == (0.0, 0.0, 0.0) and (not sh or tuple(sh[:3]) == (0.0, 0.0, 0.0)):
                        colours[k] = None
                    elif col and sh:
                        colours[k] = tuple(col[i] + (sh[i] - col[i]) * IK_SHADE for i in range(3)) + (1.0,)
            if alb is None and mask is None:
                continue
            tint = m['vec4'].get('BaseColorLayer1') if shader == 'FresnelEffect' and mask is None and alb else None
            if tint and tuple(round(x, 3) for x in tint[:3]) != (1.0, 1.0, 1.0):
                # (Z-A's crystal shader colours its plain albedo by BaseColorLayer1, with no layer mask: Mega Diancie's
                # diamonds, pink in its picture, came out white; Mega Sableye's gems share one white texture, each
                # material its own colour. Times that colour in linear light, one texture per material)
                key = '%s_%s' % (f.rsplit('.', 1)[0], name)
                lut = [bytes(to_srgb(TO_LIN[v] * tint[q]) for v in range(256)) for q in range(3)]
                px = bytearray(alb['rgba'])
                for q in range(3):
                    px[q::4] = px[q::4].translate(lut[q])
                out[key] = dict(alb, rgba=bytes(px), name=key + tag)
                keys[name] = key
                continue
            if mask is None or not any(colours):
                key = f.rsplit('.', 1)[0]
                if key not in out:
                    out[key] = dict(alb, name=key + tag)
                keys[name] = key
                continue
            key = '%s_%s' % ((f or 'white').rsplit('.', 1)[0], name)
            out[key] = dict(bake(alb, mask, colours), name=key + tag)
            keys[name] = key
        return out, keys
    model['texture_data'], model['material_textures'] = textures(mats, '')
    model['shiny_texture_data'], model['shiny_material_textures'] = textures(rare_mats, '_rare')
    model['motions'], model['motion_report'] = load_motions(read, model_id, motion_names or BATTLE)
    eye = next((d for d in (read('%s_%s000_eye01.tranm' % (model_id, p)) for p in ('08', '28', '18', '00', '20')) if d), None)
    model['eyes'] = apply_eyes(model['motions'], read_motion(eye, unit=CM)) if eye else 'none'
    model['spring_chains'] = settle_chains(model, model_id)

    return model


def read_colour_variants(data):
    """A TRMMT's colour variants (Squawkabilly's plumages): the keyed curves of its "color" group's values, as
    {material: {param: {variant: (x, y, z, 1)}}}. Each param's three curves (z, y, x) are tables of (key: variant number,
    value) with the base model's value (variant 0) after them; a variant a curve leaves out has its last key's value
    (key 165, the curve's end). Read by pattern (no schema): every (f32 key, f32 value) table run in the file, the first
    three runs with keys being the first entry's three channels; the material and param are the group's first entry's."""
    import re
    names = [m.decode() for m in re.findall(rb'([A-Za-z][A-Za-z0-9_]{2,})\x00', data)]
    if 'color' not in names:
        return {}
    try:
        i = names.index('BaseColorLayer1') if 'BaseColorLayer1' in names else None
        param = next(n for n in names if n.startswith('BaseColorLayer'))
        material = names[names.index(param) + 1]
    except (StopIteration, IndexError):
        return {}
    runs, run, pos = [], [], 0
    while pos + 16 <= len(data):
        so = struct.unpack_from('<i', data, pos)[0]
        vt = pos - so
        if -4000 < so < 0 and 0 <= vt + 4 <= len(data):
            vlen, tlen = struct.unpack_from('<HH', data, vt)
            offs = [struct.unpack_from('<H', data, vt + 4 + 2 * k)[0] for k in range(max(0, (vlen - 4) // 2))] if vlen <= 16 else []
            if offs[:2] == [4, 8] and tlen >= 12:
                key, val = struct.unpack_from('<2f', data, pos + 4)
                if key == int(key) and 0 <= key <= 1000 and abs(val) <= 16:   # (a variant number and a colour)
                    run.append((key, val)); pos += tlen; continue
                run = []
            if offs[:2] == [0, 4] and tlen >= 8 and run:
                run.append((0.0, struct.unpack_from('<f', data, pos + 4)[0]))
                if len(run) >= 3: runs.append(run)   # (a curve with keys of its own; not a constant one)
                run = []; pos += tlen
                if len(runs) == 3: break
                continue
        pos += 4 if run else 1
    if len(runs) < 3:
        return {}
    curves = []
    for r in runs:   # each: {variant: value}, the end key's value for the variants it leaves out
        keys = {int(k): v for k, v in r if k < 100}
        end = next((v for k, v in r if k >= 100), None)
        curves.append((keys, end))
    variants = sorted(set(k for c, _ in curves for k in c) | {0})
    top = max(variants)
    out = {}
    for v in range(top + 1):
        ch = [c.get(v, end) for c, end in curves]   # z, y, x
        out[v] = (ch[2], ch[1], ch[0], 1.0)
    return {material: {param: out}}


# ---- spring chains: bones the games swing by physics (Zacian's braids, Koraidon's feelers) ----
# The battle motions pose them as the spring's goal, not where they hang: played as keys they stand rigid (Zacian's
# braids rise 2 m over its head; at rest they go into the floor). settle_chains bends each chain, every frame of every
# motion, towards a hanging and trailing direction (gravity and the Pokemon's back, -Y and -Z), keeping part of the
# motion's own sway: each segment's direction is the motion's mixed with the goal by `weight`.
SPRING_CHAINS = {
    'pm0938': {'left_hair_': ((0.0, -0.55, -1.0), 0.8), 'right_hair_': ((0.0, -0.55, -1.0), 0.8)},   # Zacian
    'pm1102': {'left_feeler_b_': ((0.25, -0.3, -1.0), 0.75), 'right_feeler_b_': ((-0.25, -0.3, -1.0), 0.75)},   # Koraidon
}

def _m3_from_euler(r):
    cx, sx, cy, sy, cz, sz = math.cos(r[0]), math.sin(r[0]), math.cos(r[1]), math.sin(r[1]), math.cos(r[2]), math.sin(r[2])
    return [[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz],
            [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
            [-sy, sx * cy, cx * cy]]

def _euler_from_m3(m):
    sy = max(-1.0, min(1.0, -m[2][0]))
    y = math.asin(sy)
    if abs(sy) < 0.99999:
        return (math.atan2(m[2][1], m[2][2]), y, math.atan2(m[1][0], m[0][0]))
    return (math.atan2(-m[1][2], m[1][1]), y, 0.0)

def _mm(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]

def _mv(a, v):
    return [sum(a[i][k] * v[k] for k in range(3)) for i in range(3)]

def _tr(a):
    return [[a[j][i] for j in range(3)] for i in range(3)]

def _axis_angle(axis, ang):
    x, y, z = axis; c, s = math.cos(ang), math.sin(ang); t = 1 - c
    return [[t * x * x + c, t * x * y - s * z, t * x * z + s * y],
            [t * x * y + s * z, t * y * y + c, t * y * z - s * x],
            [t * x * z - s * y, t * y * z + s * x, t * z * z + c]]

def _norm(v):
    n = math.sqrt(sum(c * c for c in v)) or 1.0
    return [c / n for c in v]

def settle_chains(model, model_id):
    """bend the model's spring chains in all its motions (SPRING_CHAINS by the model's species folder); returns the
    chains bent"""
    import os, sys
    import gfmotion
    spec = SPRING_CHAINS.get(model_id[:6])
    if not spec:
        return []
    sk = model['skeleton']
    idx = {b['name']: i for i, b in enumerate(sk)}
    kids = {}
    for i, b in enumerate(sk):
        p = b.get('parent_index')
        if isinstance(p, int) and p >= 0:
            kids.setdefault(p, []).append(i)
    chains = []
    for prefix, (goal, weight) in spec.items():
        c = sorted((i for i, b in enumerate(sk) if b['name'].startswith(prefix) and b['name'][len(prefix):].isdigit()),
                   key=lambda i: int(sk[i]['name'][len(prefix):]))
        if len(c) >= 3:
            chains.append((c, _norm(goal), weight))
    if not chains:
        return []
    for slot, lst in model['motions'].items():
        for _name, mot in lst:
            bones = mot.get('bones', {})
            n = int(mot.get('frames') or 1)
            def local(i, f):
                b = sk[i]; mb = bones.get(b['name'])
                if mb:
                    t = [gfmotion.evaluate_track(mb['tracks'][6 + k], f, b['translation'][k]) for k in range(3)]
                    r = [gfmotion.evaluate_track(mb['tracks'][3 + k], f, b['rotation'][k]) for k in range(3)]
                    s = [gfmotion.evaluate_track(mb['tracks'][k], f, b['scale'][k]) for k in range(3)]
                else:
                    t, r, s = list(b['translation']), list(b['rotation']), list(b['scale'])
                return t, r, s
            new_rot = {i: [[], [], []] for c, _g, _w in chains for i in c[:-1]}
            for f in range(n + 1):
                cache = {}
                def world(i):   # (rotation 3x3 with scale left out, position)
                    if i in cache: return cache[i]
                    t, r, s = local(i, f)
                    R = _m3_from_euler(r)
                    p = sk[i].get('parent_index')
                    if isinstance(p, int) and p >= 0:
                        PR, PP = world(p)
                        out = (_mm(PR, R), [PP[k] + v for k, v in enumerate(_mv(PR, t))])
                    else:
                        out = (R, list(t))
                    cache[i] = out
                    return out
                for c, goal, weight in chains:
                    p = sk[c[0]].get('parent_index')
                    PR, PP = world(p) if isinstance(p, int) and p >= 0 else ([[1, 0, 0], [0, 1, 0], [0, 0, 1]], [0, 0, 0])
                    for k, i in enumerate(c):
                        t, r, s = local(i, f)
                        R = _mm(PR, _m3_from_euler(r))
                        P = [PP[q] + v for q, v in enumerate(_mv(PR, t))]
                        if k < len(c) - 1:
                            ct, _cr, _cs = local(c[k + 1], f)
                            d = _norm(_mv(R, ct))
                            d2 = _norm([d[q] * (1 - weight) + goal[q] * weight for q in range(3)])
                            axis = [d[1] * d2[2] - d[2] * d2[1], d[2] * d2[0] - d[0] * d2[2], d[0] * d2[1] - d[1] * d2[0]]
                            sa = math.sqrt(sum(a * a for a in axis)); ca = sum(d[q] * d2[q] for q in range(3))
                            if sa > 1e-6:
                                R = _mm(_axis_angle([a / sa for a in axis], math.atan2(sa, ca)), R)
                            e = _euler_from_m3(_mm(_tr(PR), R))
                            for q in range(3):
                                new_rot[i][q].append((float(f), e[q], 0.0))
                        PR, PP = R, P
            for i, tracks in new_rot.items():
                b = sk[i]; mb = bones.get(b['name'])
                if mb is None:
                    mb = bones[b['name']] = {'is_axis_angle': False, 'tracks': [[(0.0, b['scale'][k], 0.0)] for k in range(3)] +
                                             [None, None, None] + [[(0.0, b['translation'][k], 0.0)] for k in range(3)]}
                for q in range(3):   # (unwrapped, so the keys between frames don't spin the long way round)
                    keys, last = [], None
                    for fr, v, sl in tracks[q]:
                        if last is not None:
                            while v - last > math.pi: v -= 2 * math.pi
                            while v - last < -math.pi: v += 2 * math.pi
                        keys.append((fr, v, sl)); last = v
                    mb['tracks'][3 + q] = keys
    return [sk[c[0]]['name'] for c, _g, _w in chains]
