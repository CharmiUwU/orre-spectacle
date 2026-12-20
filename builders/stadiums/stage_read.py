"""Battle stages of the owner's games as one neutral, static scene (stages-1).

read_usum(entries)   Ultra Sun battle-background pieces: entries of GARC /a/0/8/1 (a BG mini-archive each: slot 0 a GF
                     model pack, the other slots motions), e.g. a ground, a near and a far piece
read_sword(area)     a Sword area: romfs/bin/field/model/AREA/*.gfbmdl with the textures of
                     romfs/bin/archive/field/area/texture/*.gfpak

Both return
  {'name', 'source', 'meshes': [...], 'materials': {name: {...}}, 'textures': {name: {'width','height','rgba'}}}
with every mesh in world space, Y up, in the source's own unit (centimetres, UNIT metres each):
  mesh      {'name', 'material', 'positions', 'normals', 'uv0', 'uv1' (or []), 'colors' (RGBA 0..1, or []), 'triangles'}
  material  {'albedo': texture name or None, 'second': (texture name, 'multiply'|'add'|'mix', uv set) or None,
             'alpha': 'opaque'|'test'|'blend'|'add', 'alpha_ref': 0..1, 'cull': 'back'|'front'|'none',
             'uv': (scale_u, scale_v, rotation, translate_u, translate_v), 'wrap': (u, v) each 'repeat'|'clamp'|'mirror',
             'colour': (r, g, b, a) the material's own tint, 'emission': texture name or None, 'vertex_colour': bool,
             'unlit': bool, 'note': what was left out}
Textures are top-down RGBA8 at the source's own size (nothing is shrunk here); texture coordinates run as glTF's:
v down from the top row (the 3DS's and Sword's are turned over here: both count v from the bottom); a material's 'uv' transform is
the source's own (applied by the writers)."""
import glob, math, os, struct, sys


USUM_ROM = os.environ['ROM_ALOLA']
SWORD_ROMFS = [os.environ['SWORD_BIN']]
UNIT = 0.01


# ---- small matrix helpers (row-major 4x4) ----
def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def mat_trs(t, r, s):
    """translation * Rz * Ry * Rx * scale (the GF games' Euler order)"""
    cx, sx, cy, sy, cz, sz = math.cos(r[0]), math.sin(r[0]), math.cos(r[1]), math.sin(r[1]), math.cos(r[2]), math.sin(r[2])
    rot = [[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz],
           [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
           [-sy, sx * cy, cx * cy]]
    return [[rot[0][0] * s[0], rot[0][1] * s[1], rot[0][2] * s[2], t[0]],
            [rot[1][0] * s[0], rot[1][1] * s[1], rot[1][2] * s[2], t[1]],
            [rot[2][0] * s[0], rot[2][1] * s[1], rot[2][2] * s[2], t[2]],
            [0.0, 0.0, 0.0, 1.0]]


def mat_point(m, v):
    return (m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2] + m[0][3],
            m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2] + m[1][3],
            m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2] + m[2][3])


def mat_dir(m, v):
    x = m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2]
    y = m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2]
    z = m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2]
    n = math.sqrt(x * x + y * y + z * z) or 1.0
    return (x / n, y / n, z / n)


IDENT = [[1.0, 0, 0, 0], [0, 1.0, 0, 0], [0, 0, 1.0, 0], [0, 0, 0, 1.0]]


def world_matrices(bones):
    """bones: [{'parent_index' or 'parent' name, 'translation', 'rotation', 'scale'}] -> a world matrix each"""
    names = {b['name']: i for i, b in enumerate(bones)}
    out = [None] * len(bones)

    def one(i, guard=0):
        if out[i] is not None:
            return out[i]
        b = bones[i]
        local = mat_trs(b['translation'], b['rotation'], b['scale'])
        p = b.get('parent_index')
        if p is None:
            p = names.get(b.get('parent') or '', -1)
        out[i] = local if p is None or p < 0 or p == i or guard > 64 else mat_mul(one(p, guard + 1), local)
        return out[i]
    for i in range(len(bones)):
        one(i)
    return out


# ---- Ultra Sun ----
WRAP_3DS = {0: 'clamp', 1: 'clamp', 2: 'repeat', 3: 'mirror'}   # PICA: clamp to edge, clamp to border, repeat, mirror
WEATHER = ('_all_rain', '_all_snow')   # the rain and snow sheets every ground piece carries, shown only in that weather


def read_usum(entries, name=None, rom_path=USUM_ROM, keep_weather=False):
    import rom3ds, gfmodel, gftexture
    from megafx import model_pack
    stage = {'name': name or 'usum-' + '-'.join(str(e) for e in entries), 'source': 'Ultra Sun /a/0/8/1 entries %s' % list(entries),
             'meshes': [], 'materials': {}, 'textures': {}, 'pieces': [], 'dropped': []}
    with rom3ds.Rom3DS(rom_path) as rom:
        g = rom.garc('/a/0/8/1')
        for e in entries:
            subs = rom3ds.parse_mini(g.get_entry(e))[1]
            pk = subs[0]
            secs = model_pack(pk)
            for tname, off in secs[1]:
                t = gftexture.read_gftexture(pk[off:])
                if t:
                    stage['textures'][t['name']] = {'width': t['width'], 'height': t['height'], 'rgba': bytes(t['rgba']), 'format': t['format']}
            for mname, off in secs[0]:
                gf = gfmodel.read_gfmodel(pk[off:])
                stage['pieces'].append({'entry': e, 'model': mname, 'motions': [k for k, s in enumerate(subs) if k and len(s)]})
                mats = {m['name']: m for m in gf['materials']}
                world = world_matrices(gf['skeleton']) if gf['skeleton'] else []
                for me in gf['meshes']:
                    for sm in me['submeshes']:
                        m = mats.get(sm['name'])
                        key = '%s/%s' % (mname, sm['name'])
                        texs = [tc['name'] for tc in (m['tex_coords'] if m else [])]
                        if not keep_weather and any(w in t for t in texs for w in WEATHER):
                            stage['dropped'].append(key)
                            continue
                        if key not in stage['materials']:
                            stage['materials'][key] = _usum_material(m, sm)
                        pos = sm['positions']
                        nrm = sm['normals']
                        # a rigid piece hangs on one bone: gfmodel gives skinned vertices in model space already
                        stage['meshes'].append({'name': '%s/%s/%s' % (mname, me['name'], sm['name']), 'material': key,
                                                'positions': [tuple(v[:3]) for v in pos], 'normals': [tuple(v[:3]) for v in nrm] if nrm else [],
                                                'uv0': [(v[0], 1.0 - v[1]) for v in sm['uv0']] if sm['uv0'] else [],
                                                'uv1': [(v[0], 1.0 - v[1]) for v in sm['uv1']] if sm['uv1'] else [],
                                                'colors': [tuple(c) for c in sm['colors']] if sm.get('has_color') and sm['colors'] else [],
                                                'triangles': list(sm['triangles'])})
    return stage


def _usum_material(m, sm):
    if not m:
        return {'albedo': None, 'second': None, 'alpha': 'opaque', 'alpha_ref': 0.0, 'cull': 'back', 'uv': (1, 1, 0, 0, 0),
                'wrap': ('repeat', 'repeat'), 'colour': (1, 1, 1, 1), 'emission': None, 'vertex_colour': bool(sm.get('has_color')),
                'unlit': True, 'note': 'no material'}
    tcs = sorted(m['tex_coords'], key=lambda t: t['unit'])
    t0 = tcs[0] if tcs else None
    alpha = 'opaque'
    if m['blend_enabled']:
        alpha = 'add' if m['blend_dst'] == 1 else 'blend'
    elif m['alpha_test']:
        alpha = 'test'
    note = []
    if len(tcs) > 1:
        note.append('texture units %s left out' % [t['name'] for t in tcs[1:]])
    return {'albedo': t0['name'] if t0 else None, 'second': None, 'alpha': alpha, 'alpha_ref': m['alpha_ref'] / 255.0,
            'cull': {0: 'none', 1: 'front', 2: 'back'}.get(m['cull_mode'], 'back'),
            'uv': (t0['scale'][0], t0['scale'][1], t0['rotation'], t0['translation'][0], t0['translation'][1]) if t0 else (1, 1, 0, 0, 0),
            'wrap': (WRAP_3DS.get(t0['wrap_u'], 'repeat'), WRAP_3DS.get(t0['wrap_v'], 'repeat')) if t0 else ('repeat', 'repeat'),
            'colour': (1, 1, 1, 1), 'emission': None, 'vertex_colour': bool(sm.get('has_color')),
            # the 3DS battle backgrounds are drawn with their light painted into the vertex colours
            'unlit': True, 'depth_write': m['depth_write'], 'layer': m['render_layer'], 'priority': m['render_priority'],
            'units': [(t['name'], t['unit'], t['mapping']) for t in tcs], 'note': '; '.join(note)}


# ---- Sword ----
WRAP_NX = {0: 'repeat', 1: 'clamp', 2: 'mirror', 3: 'clamp'}


def _sword_file(rel):
    for root in SWORD_ROMFS:
        p = os.path.join(root, rel)
        if os.path.exists(p):
            return p
    return None


class _SwordTextures:
    """textures by name from the areas' texture packs (a name starts with the area that owns it)"""
    def __init__(self, area):
        self.area, self.paks, self.cache, self.missing = area, {}, {}, []

    def _pak(self, area):
        if area not in self.paks:
            import gfpak
            p = _sword_file('archive/field/area/texture/%s.gfpak' % area)
            self.paks[area] = gfpak.GFPak(p) if p else None
        return self.paks[area]

    def get(self, name):
        if name in self.cache:
            return self.cache[name]
        import bntx
        areas = [self.area]
        parts = name.split('_')
        for n in (3, 2):   # a_t0301_g0110_..., a_btl35_vs01_...
            a = '_'.join(parts[:n])
            if a not in areas:
                areas.append(a)
        data = None
        for a in areas:
            pak = self._pak(a)
            if not pak:
                continue
            for owner in areas:
                data = pak.read('bin/field/model/%s/%s.bntx' % (owner, name))
                if data:
                    break
            if data:
                break
        out = None
        if data:
            for t in bntx.textures(data):
                w, h, px = bntx.decode(t, None)
                out = {'width': w, 'height': h, 'rgba': bytes(px), 'format': t['format']}
                break
        else:
            self.missing.append(name)
        self.cache[name] = out
        return out


def read_sword(area, models=None, name=None):
    """models: the file names (without .gfbmdl) to take, default every model of the area"""
    import sword
    files = []
    for root in SWORD_ROMFS:
        files = sorted(glob.glob(os.path.join(root, 'field/model', area, '*.gfbmdl')))
        if files:
            break
    if models:
        files = [f for f in files if os.path.basename(f)[:-7] in models]
    stage = {'name': name or 'sword-' + area, 'source': 'Sword field/model/%s: %s' % (area, [os.path.basename(f) for f in files]),
             'meshes': [], 'materials': {}, 'textures': {}, 'pieces': [], 'dropped': [], 'missing_textures': []}
    tex = _SwordTextures(area)
    for f in files:
        mname = os.path.basename(f)[:-7]
        m = sword.read_model(open(f, 'rb').read())
        world = world_matrices(m['skeleton'])
        stage['pieces'].append({'model': mname, 'bones': len(m['skeleton']), 'meshes': len(m['meshes'])})
        for me in m['meshes']:
            mat = m['materials'][me['material']]
            key = '%s/%s' % (mname, me['material'])
            b = m['skeleton'][me['bone']] if me['bone'] < len(m['skeleton']) else None
            if key not in stage['materials']:
                stage['materials'][key] = _sword_material(mat, tex, stage)
            w = world[me['bone']] if me['bone'] < len(world) else IDENT
            # a field mesh is rigid on its bone unless it carries weights of its own
            skinned = any(len(ws) > 1 or (ws and ws[0][0] != me['bone']) for ws in me['weights'][:64])
            if skinned:
                pos = []
                nrm = []
                for k, v in enumerate(me['positions']):
                    x = y = z = 0.0
                    for bi, wt in me['weights'][k]:
                        p = mat_point(world[bi], v) if bi < len(world) else v
                        x += p[0] * wt; y += p[1] * wt; z += p[2] * wt
                    pos.append((x, y, z))
                nrm = [mat_dir(world[me['weights'][k][0][0]], n) for k, n in enumerate(me['normals'])] if me['normals'] else []
            else:
                pos = [mat_point(w, v) for v in me['positions']]
                nrm = [mat_dir(w, n) for n in me['normals']] if me['normals'] else []
            stage['meshes'].append({'name': '%s/%s' % (mname, me['name']), 'material': key, 'positions': pos, 'normals': nrm,
                                    # (sword.load counts V from the bottom of the picture; the neutral stage's runs down
                                    # from the top: found 2026-12-12 from the crowd standing on its head in the game)
                                    'uv0': [(x[0], 1.0 - x[1]) for x in me['uv0']] if me['uv0'] else [],
                                    'uv1': [(x[0], 1.0 - x[1]) for x in me['uv1']] if me['uv1'] else [],
                                    'colors': [tuple(c) for c in me['colors']] if me['colors'] else [],
                                    'triangles': list(me['triangles']), 'bone': b['name'] if b else ''})
    stage['missing_textures'] = sorted(set(tex.missing))
    return stage


def _sword_material(mat, tex, stage):
    maps, vals = mat['maps'], mat['values']

    def take(kind):
        n = maps.get(kind)
        if not n:
            return None
        if n not in stage['textures']:
            t = tex.get(n)
            if not t:
                return None
            stage['textures'][n] = t
        return n
    albedo = take('BaseColor0') or take('Col0Tex')
    ao = take('AOMap')
    emission = take('EmissionMap')
    name = mat['name'].lower()
    alpha = 'opaque'
    if name.endswith('_tp') or 'glass' in name or mat['shader'] == 'WaterShader':
        alpha = 'blend'
    elif vals.get('DiscardValue', 0) > 0 or name.endswith('_pt') or '_alpha' in name:
        alpha = 'test'
    left = [k for k in maps if k not in ('BaseColor0', 'Col0Tex', 'AOMap', 'EmissionMap')]
    wr = mat['wraps'].get('BaseColor0') or mat['wraps'].get('Col0Tex') or (0, 0)
    return {'albedo': albedo, 'second': (ao, 'multiply', 1) if ao else None, 'alpha': alpha, 'alpha_ref': vals.get('DiscardValue', 0.5) or 0.5,
            'cull': 'back', 'uv': (vals.get('ScaleU0', 1.0) or 1.0, vals.get('ScaleV0', 1.0) or 1.0, vals.get('RotateUV0', 0.0) or 0.0,
                                   vals.get('TranslateU0', 0.0) or 0.0, vals.get('TranslateV0', 0.0) or 0.0),
            'wrap': (WRAP_NX.get(wr[0], 'repeat'), WRAP_NX.get(wr[1], 'repeat')), 'colour': (1, 1, 1, vals.get('OpacityScale', 1.0) or 1.0),
            'emission': emission, 'emission_intensity': vals.get('EmissionIntensity', 0.0), 'vertex_colour': False, 'unlit': False,
            'shader': mat['shader'], 'maps': dict(maps), 'note': 'maps left out: %s' % left if left else ''}


def summary(stage):
    tris = sum(len(m['triangles']) for m in stage['meshes'])
    lo = [1e18] * 3
    hi = [-1e18] * 3
    for m in stage['meshes']:
        for v in m['positions']:
            for q in range(3):
                if v[q] < lo[q]: lo[q] = v[q]
                if v[q] > hi[q]: hi[q] = v[q]
    texels = sum(t['width'] * t['height'] for t in stage['textures'].values())
    return {'name': stage['name'], 'meshes': len(stage['meshes']), 'triangles': tris, 'materials': len(stage['materials']),
            'textures': len(stage['textures']), 'texels': texels, 'largest_texture': max([(t['width'], t['height']) for t in stage['textures'].values()] or [(0, 0)]),
            'bounds_cm': ([round(x, 1) for x in lo], [round(x, 1) for x in hi]), 'dropped': len(stage.get('dropped', [])),
            'missing_textures': stage.get('missing_textures', [])}
