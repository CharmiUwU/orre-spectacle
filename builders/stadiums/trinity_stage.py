"""trinity_stage.py: battle rooms and field models of the owner's Scarlet (and Legends: Z-A: the same file family) as
the neutral stage of stage_read.py. It uses the bundled conversion helpers
(trpfs.py, fb.py, bntx.py, trinity.py) and stage_read.py's matrix helpers beside it.

  fs = open_fs('scarlet-upd')                       the game's archive (romfs/arc)
  read_room('scarlet-upd', SCENE, name)             a scene file (.trscn) with every model it places -> neutral stage
  read_models('za', [(TRMDL, matrix or None)], name)  models given by path (no scene file) -> neutral stage
  scene_placements(fs, SCENE)                       [{'model': trmdl path, 'matrix': 4x4, 'object': name, 'path': [...]}]

What the files are (found by reading them; field numbers are FlatBuffers field indices):
  .trscn  root: f0 name, f4 [entry], f5 [sub-scene paths]. entry: f0 type name, f1 the type's own table as nested
          bytes, f2 [child entries]. Types used here:
            SubScene                 f0 path of another .trscn, relative to this file's folder. A reference "X_/X.trscn"
                                     is stored as "X_/X_0.trscn" (the _0 file is the one the base game reads)
            trinity_SceneObject      f0 name, f1 SRT {f0 scale vec3, f1 rotation vec3 (Euler radians), f2 translation
                                     vec3, metres}; its children are its components and child objects
            trinity_ModelComponent   f0 path of a .trmdl, from the archive's root
          A child object's SRT is relative to its parent object (INHERIT; see scene_placements for the one exception
          found, a grouping object whose own translation the game ignores).
  .trmdl  f1 [{f0 .trmsh}] (level of detail 0 first), f2 {f0 .trskl}, f3 [.trmtr]
  .trmsh  f1 [shape]: f0 name, f2 index size, f3 [vertex layout], f4 [part {f0 index count, f1 first index, f3 material}],
          f12 the skeleton node the shape hangs on; f2 of the root = the .trmbf with the buffers. A field model's shapes
          are rigid: their vertices are LOCAL to that node (a tree's are round the origin), so the node's world matrix is
          applied here. Units are metres; the neutral stage is in centimetres.
  .trmtr  materials: shader name + options, texture maps by role, vec4 and float values (trinity.read_materials).
  Textures are .bntx beside the model (or by a relative path), decoded at their own size (bntx.py).

Texture coordinates: the files' V runs down from the top row, as the neutral stage's (no turn-over; checked on the
writing of a sign)."""
import os, posixpath, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))


sys.path.insert(0, HERE)

CM = 100.0
IDENT = [[1.0, 0, 0, 0], [0, 1.0, 0, 0], [0, 0, 1.0, 0], [0, 0, 0, 1.0]]

_FS = {}


def open_fs(game):
    """game: the extract folder's name (scarlet-upd has every room of the updated game; scarlet the base game; za)"""
    if game not in _FS:
        import trpfs
        _FS[game] = trpfs.FS(os.path.join(os.environ['ROM_SCARLET'], 'arc'))
    return _FS[game]


# ---- matrices (row-major 4x4, as stage_read.py's) ----
def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def mat_trs(t, r, s):
    import math
    cx, sx, cy, sy, cz, sz = math.cos(r[0]), math.sin(r[0]), math.cos(r[1]), math.sin(r[1]), math.cos(r[2]), math.sin(r[2])
    rot = [[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz],
           [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
           [-sy, sx * cy, cx * cy]]
    return [[rot[0][0] * s[0], rot[0][1] * s[1], rot[0][2] * s[2], t[0]],
            [rot[1][0] * s[0], rot[1][1] * s[1], rot[1][2] * s[2], t[1]],
            [rot[2][0] * s[0], rot[2][1] * s[1], rot[2][2] * s[2], t[2]],
            [0.0, 0.0, 0.0, 1.0]]


def _is_ident(m):
    return all(abs(m[i][j] - IDENT[i][j]) < 1e-9 for i in range(3) for j in range(4))


# ---- the scene ----
def _scene_file(fs, path):
    """the bytes of a scene path as written in a reference (X.trscn is stored as X_0.trscn)"""
    for p in (path, path[:-len('.trscn')] + '_0.trscn'):
        d = fs.read(p)
        if d:
            return p, d
    return path, None


def _nested(e):
    from fb import T
    n, p = e.vec(1)
    return T.root(bytes(e.b[p:p + n])) if n else None


def _vec3(t, i, default):
    o = t.off(i) if t is not None else 0
    return struct.unpack_from('<3f', t.b, t.pos + o) if o else default


# objects whose own translation is not applied to their children: the academy ground's `culling_models` carries
# (54.4, 0.25, 35.5) while its children's translations are already the places they stand in the room (with the
# parent's added, the steps would stand outside the wall).
GROUPS_NOT_APPLIED = ('culling_models',)


def scene_placements(fs, path, matrix=None, out=None, trail=(), seen=None, report=None):
    """every model a scene places, sub-scenes followed: [{'model', 'matrix' (cm), 'object', 'path'}];
    report (a dict) collects the other component types met and the sub-scenes that are missing"""
    from fb import T
    out = [] if out is None else out
    seen = set() if seen is None else seen
    report = {} if report is None else report
    real, d = _scene_file(fs, path)
    if d is None:
        report.setdefault('missing_scenes', []).append(path)
        return out
    if real in seen:
        return out
    seen.add(real)
    report.setdefault('scenes', []).append(real)
    folder = posixpath.dirname(real)
    root = T.root(d)

    def walk(e, m, trail, obj):
        typ = e.str(0)
        r = _nested(e)
        if typ == 'SubScene' and r is not None and r.str(0):
            sub = posixpath.normpath(posixpath.join(folder, r.str(0)))
            scene_placements(fs, sub, m, out, trail + (posixpath.basename(sub),), seen, report)
        elif typ == 'trinity_SceneObject' and r is not None:
            name = r.str(0) or ''
            srt = r.table(1)
            s = _vec3(srt, 0, (1.0, 1.0, 1.0))
            rot = _vec3(srt, 1, (0.0, 0.0, 0.0))
            t = _vec3(srt, 2, (0.0, 0.0, 0.0))
            local = mat_trs(tuple(x * CM for x in t), rot, s)
            if name in GROUPS_NOT_APPLIED:
                if not _is_ident(local):
                    report.setdefault('group_transform_not_applied', []).append({'object': name, 'translation_m': [round(x, 3) for x in t]})
                local = IDENT
            m2 = mat_mul(m, local)
            for c in e.vtables(2):
                walk(c, m2, trail + (name,), name)
            return
        elif typ == 'trinity_ModelComponent' and r is not None and r.str(0):
            # (f5, f6, f7: the distances in metres at which the game shows the next level of detail: 40/80/160 on the
            # academy ground's props, 20/40/60 on the ground itself, which has one level only)
            out.append({'model': r.str(0), 'matrix': m, 'object': obj, 'path': list(trail),
                        'lod_distances': [r.sc(k, 'f') for k in (5, 6, 7) if r.has(k)]})
        else:
            report.setdefault('other_components', {})
            report['other_components'][typ] = report['other_components'].get(typ, 0) + 1
        for c in e.vtables(2):
            walk(c, m, trail, obj)
    for e in root.vtables(4):
        walk(e, matrix or IDENT, trail, '')
    return out


# ---- a model ----
# vertex element formats: struct code, bytes, scale (unorm)
FMT = {0x14: ('4B', 4, 1 / 255), 0x16: ('4B', 4, None), 0x27: ('4H', 8, 1 / 65535), 0x2B: ('4e', 8, None),
       0x30: ('2f', 8, None), 0x33: ('3f', 12, None), 0x36: ('4f', 16, None), 0x24: ('I', 4, None)}
POSITION, NORMAL, TANGENT, BINORMAL, COLOR, UV, INDICES, WEIGHTS = 1, 2, 3, 4, 5, 6, 7, 8


def read_shapes(msh, mbf):
    """[{'shape', 'node', 'material', 'positions' (model units, local to the node), 'normals', 'uv0', 'uv1', 'colors',
    'triangles'}], one per (shape, part)"""
    from fb import T
    r, b = T.root(msh), T.root(mbf)
    bufs = b.vtables(1)
    out = []
    for si, shape in enumerate(r.vtables(1)):
        buf = bufs[si]
        ib = buf.vtables(0)[0].vbytes(0)
        vb_t = buf.vtables(1)[0]
        nvb, vstart = vb_t.vec(0)
        acc = shape.vtables(3)[0]
        stride = acc.vtables(1)[0].sc(0, 'I')
        nv = nvb // stride
        cols = {}
        for a in acc.vtables(0):
            kind, layer, fmt, off = a.sc(1, 'I'), a.sc(2, 'I'), a.sc(3, 'I'), a.sc(4, 'I')
            if kind not in (POSITION, NORMAL, COLOR, UV) or (kind, layer) in cols:
                continue
            code, size, scale = FMT[fmt]
            n = len(code) if not code[0].isdigit() else int(code[0])
            # one strided read: the attribute's bytes gathered, then unpacked in one call
            raw = bytearray(nv * size)
            mv = memoryview(vb_t.b)[vstart:vstart + nvb]
            for q in range(size):
                raw[q::size] = mv[off + q::stride][:nv]
            flat = struct.unpack('<%d%s' % (nv * n, code[-1]), raw)
            if scale:
                flat = [x * scale for x in flat]
            cols[(kind, layer)] = [tuple(flat[k * n:(k + 1) * n]) for k in range(nv)]
        index_size = {0: 1, 1: 2, 2: 4}[shape.sc(2, 'I')]
        idx_all = struct.unpack_from('<%d%s' % (len(ib) // index_size, 'BHI'[index_size // 2]), ib, 0)
        node = shape.str(12) if shape.nfields() > 12 else None
        for part in shape.vtables(4):
            count, start, mat = part.sc(0, 'I'), part.sc(1, 'I'), part.str(3)
            idx = idx_all[start:start + count]
            used = sorted(set(idx))
            remap = {v: i for i, v in enumerate(used)}
            pick = lambda key: [cols[key][v] for v in used] if key in cols else []
            out.append({'shape': shape.str(0), 'node': node, 'material': mat,
                        'positions': [p[:3] for p in pick((POSITION, 0))], 'normals': [n[:3] for n in pick((NORMAL, 0))],
                        'uv0': [(u[0], 1.0 - u[1]) for u in pick((UV, 0))], 'uv1': [(u[0], 1.0 - u[1]) for u in pick((UV, 1))], 'colors': pick((COLOR, 0)),   # (BOTH sets run up from the bottom in the files; pictures are read top row first: see TOOL-CHANGES 19:33 and 20:20)
                        'triangles': [(remap[idx[k]], remap[idx[k + 1]], remap[idx[k + 2]]) for k in range(0, len(idx) - 2, 3)]})
    return out


# address modes seen: 1 on every sampler of the academy ground, tiling grass and track included, so 1 is NOT clamp here
# (first render: every tiling floor drawn as streaks); 6 and 7 mirror (trinity.py, from Pokemon bodies). Anything else
# is read as repeat.
WRAP = {0: 'repeat', 1: 'repeat', 6: 'mirror', 7: 'mirror'}


def _sampler_wrap(m, role='BaseColorMap'):
    """a texture's address modes from its sampler (TRMTR material f3; f9 U, f10 V: 0 wrap, 1 clamp, 6/7 mirror)"""
    try:
        tex = next((t for t in m.vtables(2) if t.str(0) == role), None)
        if tex is None:
            return ('repeat', 'repeat')
        si = tex.sc(2, 'I') if tex.has(2) else 0
        smp = m.vtables(3)
        if si >= len(smp):
            return ('repeat', 'repeat')
        s = smp[si]
        return (WRAP.get(s.sc(9, 'I') if s.has(9) else 0, 'repeat'), WRAP.get(s.sc(10, 'I') if s.has(10) else 0, 'repeat'))
    except Exception:
        return ('repeat', 'repeat')


def read_trmtr(data):
    """{material name: {'shader', 'options', 'maps', 'vec4', 'floats', 'alpha_type', 'wrap'}}"""
    from fb import T
    out = {}
    for m in T.root(data).vtables(1):
        maps = {t.str(0): t.str(1) for t in m.vtables(2)}
        vec4 = {}
        for v in m.vtables(7):
            o = v.struct_at(1)
            vec4[v.str(0)] = struct.unpack_from('<4f', v.b, o) if o else (0.0, 0.0, 0.0, 0.0)
        floats = {v.str(0): v.sc(1, 'f') for v in m.vtables(4)}
        shaders = [(sh.str(0), {p.str(0): p.str(1) for p in sh.vtables(1)}) for sh in m.vtables(1)]
        out[m.str(0)] = {'name': m.str(0), 'shader': shaders[0][0] if shaders else '', 'options': shaders[0][1] if shaders else {},
                         'maps': maps, 'vec4': vec4, 'floats': floats, 'alpha_type': m.str(15) if m.nfields() > 15 else None,
                         'wrap': _sampler_wrap(m)}
    return out


LIGHT_WHITE = 1.6   # the light-map value written as white (the maps are linear light, up to about 1.9 in sunlit places)


def _light_map(tex):
    """a BC6H (unsigned, format 0x1f0a) light map as an 8-bit picture: decoded by tools/texdec6 (built from texdec6.c
    beside this file: bcdec's BC6H decoder with texdec's block addressing), each channel (value / LIGHT_WHITE) clipped to 1
    and gamma-encoded (1/2.2), so that multiplying it into an sRGB colour picture gives the lit colour. Alpha 255."""
    import array, subprocess, tempfile
    w, h = tex['width'], tex['height']
    exe = os.environ['LIGHT_DECODER']
    with tempfile.TemporaryDirectory() as td:
        src, dst = os.path.join(td, 'in'), os.path.join(td, 'out')
        open(src, 'wb').write(tex['mip0'])
        subprocess.run([exe, str(w), str(h), str(tex['bhl']), src, dst], check=True)
        f = array.array('f')
        f.frombytes(open(dst, 'rb').read())
    lut = [min(255, int(round(255.0 * (i / 1023.0) ** (1.0 / 2.2)))) for i in range(1024)]
    k = 1023.0 / LIGHT_WHITE
    px = bytearray(b'\xff' * (w * h * 4))
    for c in range(3):
        px[c::4] = bytes(lut[min(1023, int(v * k))] if v > 0 else 0 for v in f[c::3])
    return {'width': w, 'height': h, 'rgba': bytes(px), 'format': 'bc6h light map / %.2f, gamma 2.2' % LIGHT_WHITE, 'srgb': True,
            'light_white': LIGHT_WHITE}


class Textures:
    """decoded pictures by archive path, at their own size"""
    def __init__(self, fs):
        self.fs, self.cache, self.missing = fs, {}, []

    def get(self, path):
        if path not in self.cache:
            import bntx
            d = self.fs.read(path)
            t = None
            if d:
                ts = bntx.textures(d)
                if ts and ts[0]['format'] == 'unknown_1f0a':
                    t = _light_map(ts[0])
                elif ts:
                    w, h, px = bntx.decode(ts[0], None)
                    t = {'width': w, 'height': h, 'rgba': bytes(px), 'format': ts[0]['format'], 'srgb': ts[0]['srgb']}
            if t is None:
                self.missing.append(path)
            self.cache[path] = t
        return self.cache[path]


def _material(m, folder, tex, stage):
    """a TRMTR material as the neutral stage's. Carried: the base colour map (layer 0), its UV scale/offset, the address
    modes, the cut-off, see-through and added kinds, the material's own colour where it has no picture, the emission
    map. Left out and said in 'note': the second colour layer and its mask, normal / roughness / metallic maps, the
    ambient-occlusion map (kept by name in 'ao' for the converter), water and wind."""
    opt, maps, vec4, floats = m['options'], m['maps'], m['vec4'], m['floats']

    def take(role):
        n = maps.get(role)
        if not n:
            return None
        path = posixpath.normpath(posixpath.join(folder, n))
        key = posixpath.basename(path)[:-len('.bntx')] if path.endswith('.bntx') else posixpath.basename(path)
        if key not in stage['textures']:
            t = tex.get(path)
            if not t:
                return None
            stage['textures'][key] = t
        return key
    shader = m['shader']
    albedo = take('BaseColorMap') if opt.get('EnableBaseColorMap', 'True') != 'False' else None
    alpha = 'opaque'
    at = (m['alpha_type'] or 'Opaque').lower()
    if at in ('blend', 'transparent', 'translucent') or shader in ('Transparent', 'Water'):
        alpha = 'blend'
    elif at in ('add', 'additive'):
        alpha = 'add'
    elif opt.get('EnableAlphaTest') == 'True' or at in ('cutout', 'alphatest', 'mask'):
        alpha = 'test'
    so = vec4.get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
    colour = (1.0, 1.0, 1.0, 1.0)
    note = []
    if albedo is None and 'BaseColor' in vec4:
        c = vec4['BaseColor']
        colour = (c[0], c[1], c[2], c[3] if alpha != 'opaque' else 1.0)
        note.append('no picture: the material colour %s' % [round(x, 3) for x in c])
    elif albedo is None and 'BaseColorLayer0' in vec4:
        c = vec4['BaseColorLayer0']
        colour = (c[0], c[1], c[2], 1.0)
    fmax = floats.get('FresnelAlphaMax')
    if alpha == 'add' and shader == 'Effect' and fmax is not None and 0.0 < fmax < 1.0:
        # (scarlet-rooms 20:47) an added Effect material's alpha runs from FresnelAlphaMin to FresnelAlphaMax with the
        # viewing angle: its strongest value is carried as the material colour (the angle itself is not). Before, such
        # a glow was added at full strength (the academy court's lamp glares: white blocks on the tower).
        colour = (colour[0] * fmax, colour[1] * fmax, colour[2] * fmax, colour[3])
        note.append('added Effect: strength FresnelAlphaMax %.2f carried as the colour; the change with the viewing angle left out' % fmax)
    emission = None
    ei = floats.get('EmissionIntensity', 0.0) or 0.0
    if opt.get('EnableEmissionColorMap') == 'True' and ei > 0:
        emission = take('EmissionColorMap')
    ao = take('AOMap') if opt.get('EnableAOMap') == 'True' else None
    light = take('LightMap') if opt.get('EnableLightMap') == 'True' else None   # (the room's baked light, on the second UV set)
    layers = int(opt.get('NumMaterialLayer', '1') or 1)
    second_colour = mask = None
    if layers > 1 and opt.get('EnableBaseColorMap1') == 'True' and maps.get('BaseColorMap1') and maps.get('LayerMaskMap'):
        second_colour, mask = take('BaseColorMap1'), take('LayerMaskMap')
        note.append('second colour layer %s under mask %s left out' % (maps.get('BaseColorMap1'), maps.get('LayerMaskMap')))
    if shader not in ('Standard',):
        note.append('shader %s' % shader)
    left = sorted(k for k in maps if k not in ('BaseColorMap', 'AOMap', 'EmissionColorMap', 'BaseColorMap1', 'LayerMaskMap', 'LightMap'))
    if left:
        note.append('maps left out: %s' % left)
    return {'albedo': albedo, 'second': (light, 'multiply', 1) if light else None, 'alpha': alpha, 'alpha_ref': floats.get('DiscardValue', 0.5) or 0.5,
            'cull': 'none' if shader in ('Tree', 'Effect', 'Transparent', 'Water') and alpha != 'opaque' else 'back',
            'uv': (so[0] or 1.0, so[1] or 1.0, 0.0, so[2], 1.0 - (so[1] or 1.0) - so[3]), 'wrap': m['wrap'], 'colour': colour,   # (scale and offset act on v as stored, bottom up; here v runs down, so the offset becomes 1 - scale - offset: the same for scale 1 offset 0. NOT checked on a material with another scale)
            'emission': emission, 'emission_intensity': ei, 'vertex_colour': opt.get('EnableVertexBaseColor') == 'True',
            'unlit': shader in ('Effect', 'Unlit'), 'shader': shader, 'ao': ao, 'layer2': (second_colour, mask) if second_colour and mask else None,
            'uv1_transform': (lambda t: (t[0], t[1], t[2], 1.0 - (t[1] or 1.0) - t[3]))(vec4.get('UVScaleOffset1', (1.0, 1.0, 0.0, 0.0))),   # (the second colour layer's scale / offset, turned to v running down like 'uv')
            'maps': dict(maps), 'note': '; '.join(note)}


def _point(m, v):
    return (m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2] + m[0][3],
            m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2] + m[1][3],
            m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2] + m[2][3])


def _dir(m, v):
    x = m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2]
    y = m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2]
    z = m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2]
    n = (x * x + y * y + z * z) ** 0.5 or 1.0
    return (x / n, y / n, z / n)


class Models:
    """models read once each (shapes in node-applied model space, cm), then placed any number of times"""
    def __init__(self, fs, stage):
        self.fs, self.stage, self.tex, self.cache = fs, stage, Textures(fs), {}

    def load(self, path, lod=0):
        key0 = (path, lod)
        if key0 in self.cache:
            return self.cache[key0]
        from fb import T
        import trinity
        import stage_read as R
        fs = self.fs
        d = fs.read(path)
        if not d:
            self.stage['missing_models'].append(path)
            self.cache[key0] = None
            return None
        folder = posixpath.dirname(path)
        mdl = T.root(d)
        mesh_files = [m.str(0) for m in mdl.vtables(1)]
        mname = posixpath.basename(path)[:-len('.trmdl')]
        lod = min(lod, len(mesh_files) - 1)
        msh = fs.read(posixpath.join(folder, mesh_files[lod]))
        mbf = fs.read(posixpath.join(folder, T.root(msh).str(2)))
        world = {}
        if mdl.has(2) and mdl.table(2).str(0):
            skl = fs.read(posixpath.join(folder, mdl.table(2).str(0)))
            if skl:
                bones, _rig = trinity.read_skeleton(skl)   # (translations in cm)
                ws = R.world_matrices(bones)
                world = {b['name']: ws[i] for i, b in enumerate(bones)}
        mats = {}
        for f in mdl.vstrs(3)[:1]:
            raw = fs.read(posixpath.join(folder, f))
            if raw:
                mats = read_trmtr(raw)
        shapes = read_shapes(msh, mbf)
        meshes = []
        for s in shapes:
            w = world.get(s['node'])
            if w is not None and _is_ident(w):
                w = None
            pos = [(p[0] * CM, p[1] * CM, p[2] * CM) for p in s['positions']]
            nrm = s['normals']
            if w is not None:
                pos = [_point(w, p) for p in pos]
                nrm = [_dir(w, n) for n in nrm]
            key = '%s/%s' % (mname, s['material'])
            m = mats.get(s['material'])
            if m is not None and m['shader'] == 'Shadow':
                # a shadow caster only: the game never draws it (drawn here it is a grey box round a bench, a roof)
                self.stage['dropped'].append('%s/%s: shadow caster (shader Shadow, material %s)' % (mname, s['shape'], s['material']))
                continue
            if key not in self.stage['materials']:
                self.stage['materials'][key] = _material(m, folder, self.tex, self.stage) if m else {
                    'albedo': None, 'second': None, 'alpha': 'opaque', 'alpha_ref': 0.5, 'cull': 'back', 'uv': (1, 1, 0, 0, 0),
                    'wrap': ('repeat', 'repeat'), 'colour': (1, 1, 1, 1), 'emission': None, 'vertex_colour': False, 'unlit': False,
                    'note': 'no material'}
            meshes.append({'name': '%s/%s' % (mname, s['shape']), 'material': key, 'positions': pos, 'normals': nrm,
                           'uv0': s['uv0'], 'uv1': s['uv1'], 'colors': s['colors'], 'triangles': s['triangles'], 'bone': s['node'] or ''})
        self.stage['pieces'].append({'model': path, 'lod': lod, 'file': mesh_files[lod], 'shapes': len(shapes),
                                     'triangles': sum(len(m['triangles']) for m in meshes), 'nodes': len(world), 'lods': len(mesh_files)})
        self.cache[key0] = meshes
        return meshes

    def place(self, path, matrix=None, tag='', lod=0):
        meshes = self.load(path, lod)
        if not meshes:
            return 0
        still = matrix is None or _is_ident(matrix)
        for me in meshes:
            if still:
                self.stage['meshes'].append(dict(me, name=me['name'] + tag))
            else:
                self.stage['meshes'].append(dict(me, name=me['name'] + tag, positions=[_point(matrix, p) for p in me['positions']],
                                                 normals=[_dir(matrix, n) for n in me['normals']]))
        return len(meshes)


def _new_stage(name, source):
    return {'name': name, 'source': source, 'meshes': [], 'materials': {}, 'textures': {}, 'pieces': [], 'dropped': [],
            'missing_textures': [], 'missing_models': [], 'placements': []}


def read_room(game, scene, name=None, skip_objects=(), lod_centre=None):
    """a scene file and every model it places (sub-scenes followed) as one neutral stage.
    skip_objects: scene object names left out (each is said in stage['dropped']).
    lod_centre: (x, y, z) in cm, where the battle is: a placed model with several levels of detail is read at the level
    the game itself shows from that far (its component's distances); None = always the finest.
    A model placed twice with the very same matrix is taken once (said in stage['dropped'])."""
    fs = open_fs(game)
    report = {}
    places = scene_placements(fs, scene, report=report)
    stage = _new_stage(name or posixpath.basename(scene)[:-len('.trscn')], '%s %s' % (game, scene))
    stage['scene_report'] = report
    models = Models(fs, stage)
    count, placed = {}, {}
    for p in places:
        if p['object'] in skip_objects or any(o in skip_objects for o in p['path']):
            stage['dropped'].append('object %s (%s): asked' % (p['object'], p['model']))
            continue
        sig = (p['model'], tuple(round(x, 4) for row in p['matrix'][:3] for x in row))
        if sig in placed:
            stage['dropped'].append('object %s (%s): the same model at the same place as %s' % (p['object'], p['model'], placed[sig]))
            continue
        placed[sig] = p['object']
        lod, far = 0, None
        if lod_centre is not None:
            far = sum((p['matrix'][q][3] - lod_centre[q]) ** 2 for q in range(3)) ** 0.5 / CM
            lod = sum(1 for d in p.get('lod_distances') or [] if d and far > d)
        k = count.get(p['model'], 0)
        count[p['model']] = k + 1
        n = models.place(p['model'], p['matrix'], '' if not k else '#%d' % k, lod)
        stage['placements'].append({'object': p['object'], 'model': p['model'], 'meshes': n, 'lod': lod,
                                    'metres_from_centre': None if far is None else round(far, 1), 'lod_distances': p.get('lod_distances'),
                                    'at_cm': [round(p['matrix'][q][3], 1) for q in range(3)], 'path': p['path']})
    stage['missing_textures'] = sorted(set(models.tex.missing))
    return stage


def read_models(game, models_in, name):
    """models by path, each with a 4x4 matrix (cm) or None"""
    fs = open_fs(game)
    stage = _new_stage(name, '%s %s' % (game, [m if isinstance(m, str) else m[0] for m in models_in]))
    models = Models(fs, stage)
    count = {}
    for m in models_in:
        path, matrix = (m, None) if isinstance(m, str) else m
        k = count.get(path, 0)
        count[path] = k + 1
        n = models.place(path, matrix, '' if not k else '#%d' % k)
        stage['placements'].append({'model': path, 'meshes': n})
    stage['missing_textures'] = sorted(set(models.tex.missing))
    return stage
