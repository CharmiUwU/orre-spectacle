"""stage_rdat.py: a neutral stage (stage_read.py) as an XD room's model archive (.rdat: scene_data with model sets,
lights, camera, fog), written by StarsMmd's DAT add-on (compose, serialize; GPL-3.0) as 3ds2pkx and switch2pkx write
Pokemon.

  build(stage, fit, template_rdat, log) -> (rdat bytes, report)

fit = {
  'origin': (x, y, z)      source units: the point that becomes the battle's centre on the floor (0, 0, 0)
  'turn': degrees          about the vertical axis, after moving (the battle's two sides stand along x)
  'scale': 1.0             of the whole stage
  'floor': [name parts]    meshes that receive the Pokemon's shadows (model set 0); default: opaque meshes with level
                           triangles at the floor's height inside the battle's area
  'drop': [name parts]     meshes left out (said in the report)
  'format': 'RGBA8'|'AUTO' the textures' GX format (AUTO: the add-on's choice, CMPR for nearly all)
  (a picture 1024 x 2048 is cut in two and its meshes with it when no triangle crosses the cut: see _split_tall)
  'max_texture': 1024      GX's limit; a larger texture is halved until it fits (said in the report)
  'bake': {...}            lit sources only (Sword): a sun and sky baked into the vertex colours (direction, colours)
  'spread': {...}          layers the source lays on the floor a millimetre apart (pitch lines, logos over grass) would
                           flicker: heights within 'band' metres of the floor are multiplied by 'factor'; 'lift' adds
                           metres to named meshes that share a height in the source
  'paint': {name part: [r, g, b]}   a plain colour for a mesh that has no picture of its own in the source (a screen)
  'cutout_cmpr': true      pictures that only cut-out (alpha-tested) materials use are written CMPR with their alpha made
                           on/off at the source's cut-off (see Images.get); otherwise they are RGBA8
  'near': metres           the room camera's near plane (see build)
  'ao_bake': true          the second (ambient-occlusion) map goes into the vertex colours (read at each vertex)
                           instead of a second texture layer
  'additive': [name parts] meshes drawn added to the picture (light effects)
  'sky': {...}             a plain dome of our own behind the stage ('horizon', 'top' colours, 'radius' in metres)
}
The room's lights, camera and fog are the template battlefield's own (read from its .rdat with the add-on's importer), so
the Pokemon and trainers are lit as on that battlefield and its shadow light keeps its number.

Stage geometry is written unlit with vertex colours, as XD's own rooms are: texture x vertex colour, the second
(ambient-occlusion) map multiplied in on its own texture coordinates where the source has one. Every mesh hangs on a
joint of its own at the origin (identity), so nothing depends on joint transforms.

usage: stage_rdat.py SPEC.json   (SPEC: {"source": ["usum", entries...] | ["sword", area, models...], "name", "fit",
                                  "template_rdat", "out"})"""
import json, math, os, re, sys, time


CONVERTER = os.environ['STAGE_CONVERTER']

sys.path.insert(0, CONVERTER)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import importlib.util as _u   # noqa: E402
_s = _u.spec_from_file_location('orre_stubs', os.path.join(CONVERTER, 'stubs', 'sitecustomize.py'))   # (the add-on's importer wants bpy: the stubs, by path)
_m = _u.module_from_spec(_s); _s.loader.exec_module(_m)
import convert as C   # noqa: E402
from convert import (IRScene, IRModel, IRMesh, IRUVLayer, IRColorLayer, IRBoneWeights, IRMaterial, IRTextureLayer, IRImage,   # noqa: E402
                     SkinType, WrapMode, LayerBlendMode, ScaleInheritance, FragmentBlending, StubLogger, refine_bone_flags,
                     compose_scene, serialize, GXTextureFormat)
from shared.IR.enums import LightmapChannel, ColorSource, LightingModel, CoordType, OutputBlendEffect, BlendFactor   # noqa: E402
from importer.phases.extract.extract import extract_dat          # noqa: E402
from importer.phases.route.route import route_sections           # noqa: E402
from importer.phases.parse.parse import parse_sections           # noqa: E402
from importer.phases.describe.describe import describe_scene     # noqa: E402
import stage_read as R   # noqa: E402

# Two faults of the add-on's writer that only show with our kind of file, put right here without changing the add-on:
# 1. compose_meshes starts its made-up vertex-buffer names again for every model, and the serializer writes one buffer per
#    name (the longest): in an archive of two models the second model's first meshes were drawn with the first model's
#    vertices (the sky dome appeared as a grey sheet lying in the pitch). The counter now only ever goes up.
# 2. the pixel engine's alpha reference is always written 0; ours carries the source's cut-off value (stage_ref).
_MESHES = next(m for n, m in sys.modules.items() if n.endswith('compose.helpers.meshes'))
_MATS = next(m for n, m in sys.modules.items() if n.endswith('compose.helpers.materials'))


class _OnlyUp(list):
    def __setitem__(self, i, v):
        if v > self[i]:
            list.__setitem__(self, i, v)


_MESHES._next_synthetic_bp = _OnlyUp(_MESHES._next_synthetic_bp)
_build_pe = _MATS._build_pixel_engine


def _build_pe_ref(fragment_blending):
    pe = _build_pe(fragment_blending)
    if pe is not None and getattr(fragment_blending, 'stage_ref', None) is not None:
        pe.reference_0 = int(fragment_blending.stage_ref)
    return pe


_MATS._build_pixel_engine = _build_pe_ref

WRAPS = {'repeat': WrapMode.REPEAT, 'clamp': WrapMode.CLAMP, 'mirror': WrapMode.MIRROR}
EYE = [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0], [0.0, 0.0, 0.0, 1.0]]
AREA_X, AREA_Z = 16.0, 8.0   # metres: where the battle's Pokemon and trainers can stand (battleGrid.cpp, largest size class)


def read_room(path):
    """an XD room's IRScene (metres)"""
    raw = open(path, 'rb').read()
    opts = {"ik_hack": True, "verbose": False, "max_frame": 1000000000, "section_names": [], "filepath": path}
    for entry in extract_dat(raw, os.path.basename(path), options=opts):
        dat = entry[0] if isinstance(entry, tuple) else getattr(entry, 'dat_bytes', entry)
        sm = route_sections(dat, game=None, logger=StubLogger())
        return describe_scene(parse_sections(dat, sm, opts, logger=StubLogger()), opts, logger=StubLogger())


def _bone(name, parent):
    return C.IRBone(name=name, parent_index=parent, position=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0),
                    inverse_bind_matrix=[r[:] for r in EYE], flags=0, is_hidden=False, inherit_scale=ScaleInheritance.ALIGNED,
                    ik_shrink=False, world_matrix=[r[:] for r in EYE], local_matrix=[r[:] for r in EYE],
                    normalized_world_matrix=[r[:] for r in EYE], normalized_local_matrix=[r[:] for r in EYE],
                    scale_correction=[r[:] for r in EYE], accumulated_scale=(1.0, 1.0, 1.0))


def _halve(px, w, h):
    """a top-down RGBA image at half its size (2 x 2 box)"""
    out = bytearray((w // 2) * (h // 2) * 4)
    row = w * 4
    for y in range(h // 2):
        a, b = px[2 * y * row:(2 * y + 1) * row], px[(2 * y + 1) * row:(2 * y + 2) * row]
        o = y * (w // 2) * 4
        for c in range(4):
            s = [(p + q + r + t + 2) >> 2 for p, q, r, t in zip(a[c::8], a[c + 4::8], b[c::8], b[c + 4::8])]
            out[o + c:o + (w // 2) * 4:4] = bytes(s)
    return bytes(out), w // 2, h // 2


class Images:
    def __init__(self, stage, fit, report):
        self.stage, self.fit, self.report, self.made = stage, fit, report, {}
        self.cut_at = {}   # texture -> the source's alpha cut-off (0..1), for pictures only cut-out materials use

    def get(self, name):
        if name not in self.made:
            t = self.stage['textures'][name]
            w, h, px = t['width'], t['height'], bytes(t['rgba'])
            limit = int(self.fit.get('max_texture', 1024))
            while max(w, h) > limit:
                px, w, h = _halve(px, w, h)
            if (w, h) != (t['width'], t['height']):
                self.report['textures_halved'].append({'name': name, 'source': [t['width'], t['height']], 'written': [w, h]})
            if name in self.cut_at:
                # a cut-out's picture: its alpha made on/off at the source's own cut-off, so that it can be written CMPR
                # (one bit of alpha; the source's is BC3, the same colour blocks) at half a byte a texel instead of four
                cut = self.cut_at[name] * 255.0
                buf = bytearray(px)
                buf[3::4] = bytes(255 if a >= cut else 0 for a in px[3::4])
                px = bytes(buf)
                self.report.setdefault('cutouts_cmpr', []).append({'name': name, 'cut_off': round(self.cut_at[name], 3), 'size': [w, h]})
            alpha = px[3::4]
            see = sum(1 for a in alpha if a < 250)
            kind = 'opaque' if not see else 'blend' if sum(1 for a in alpha if 8 <= a < 248) > len(alpha) // 200 else 'cut'
            flipped = b''.join(px[(h - 1 - y) * w * 4:(h - y) * w * 4] for y in range(h))   # (IR rows run bottom-up)
            fmt = {'RGBA8': GXTextureFormat.RGBA8, 'AUTO': GXTextureFormat.AUTO, 'RGB5A3': GXTextureFormat.RGB5A3,
                   'CMPR': GXTextureFormat.CMPR}[self.fit.get('format', 'AUTO')]
            if fmt == GXTextureFormat.AUTO and kind == 'blend':
                fmt = GXTextureFormat.RGBA8   # (CMPR has one bit of alpha)
            img = IRImage(name=name, width=w, height=h, pixels=bytearray(flipped), image_id=0x7000 + len(self.made), palette_id=0,
                          gx_format_override=fmt)
            self.made[name] = (img, kind)
            self.report['texels_written'] += w * h
        return self.made[name]


def _material(mat, images, has_uv1):
    layers, kind = [], 'opaque'
    if mat['albedo'] and mat['albedo'] in images.stage['textures']:
        img, kind = images.get(mat['albedo'])
        uses_alpha = mat['alpha'] != 'opaque' and kind != 'opaque'
        layers.append(IRTextureLayer(
            image=img, coord_type=CoordType.UV, uv_index=0, rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), translation=(0.0, 0.0, 0.0),
            wrap_s=WRAPS[mat['wrap'][0]], wrap_t=WRAPS[mat['wrap'][1]], repeat_s=1, repeat_t=1, interpolation=None,
            color_blend=LayerBlendMode.MULTIPLY, alpha_blend=LayerBlendMode.MULTIPLY if uses_alpha else LayerBlendMode.NONE,
            blend_factor=1.0, lightmap_channel=LightmapChannel.DIFFUSE, is_bump=False, combiner=None))
    if not layers:
        # no picture of its own: a white one, so that the vertex colours show (without a texture the game draws plain white)
        images.stage['textures'].setdefault('stage_white', {'width': 8, 'height': 8, 'rgba': b'\xff' * 256, 'format': 'made'})
        img, _k = images.get('stage_white')
        layers.append(IRTextureLayer(
            image=img, coord_type=CoordType.UV, uv_index=0, rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), translation=(0.0, 0.0, 0.0),
            wrap_s=WrapMode.REPEAT, wrap_t=WrapMode.REPEAT, repeat_s=1, repeat_t=1, interpolation=None,
            color_blend=LayerBlendMode.MULTIPLY, alpha_blend=LayerBlendMode.NONE,
            blend_factor=1.0, lightmap_channel=LightmapChannel.DIFFUSE, is_bump=False, combiner=None))
    second = mat.get('second')
    if second and second[1] == 'multiply' and second[0] in images.stage['textures'] and (second[2] == 0 or has_uv1):
        img2, _ = images.get(second[0])
        layers.append(IRTextureLayer(
            image=img2, coord_type=CoordType.UV, uv_index=1 if second[2] == 1 else 0, rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0),
            translation=(0.0, 0.0, 0.0), wrap_s=WrapMode.REPEAT, wrap_t=WrapMode.REPEAT, repeat_s=1, repeat_t=1, interpolation=None,
            color_blend=LayerBlendMode.MULTIPLY, alpha_blend=LayerBlendMode.NONE, blend_factor=1.0,
            lightmap_channel=LightmapChannel.DIFFUSE, is_bump=False, combiner=None))
    mode = mat['alpha']
    if mode != 'opaque' and kind == 'opaque' and mat['colour'][3] >= 0.999 and mode != 'add':
        mode = 'opaque'   # (nothing see-through in its texture)
    translucent = mode in ('blend', 'add')
    blending = None
    if mode == 'test':
        blending = FragmentBlending(effect=OutputBlendEffect.OPAQUE, source_factor=BlendFactor.ONE, dest_factor=BlendFactor.ZERO,
                                    alpha_test_threshold_0=4, alpha_test_threshold_1=7,   # (GX compare functions: GREATER, ALWAYS)
                                    alpha_test_op=0, depth_compare=3)
        blending.stage_ref = max(0, min(254, int(round(mat.get('alpha_ref', 0.0) * 255)) - 1))   # (the source's cut-off)
        if mat.get('albedo') in images.cut_at:
            blending.stage_ref = 127   # (its picture's alpha is already on/off at that cut-off)
    elif mode == 'add':
        blending = FragmentBlending(effect=OutputBlendEffect.ADDITIVE_ALPHA, source_factor=BlendFactor.SRC_ALPHA, dest_factor=BlendFactor.ONE,
                                    alpha_test_threshold_0=7, alpha_test_threshold_1=7, alpha_test_op=0, depth_compare=3)
    out = IRMaterial(diffuse_color=(1.0, 1.0, 1.0, 1.0), ambient_color=(1.0, 1.0, 1.0, 1.0), specular_color=(1.0, 1.0, 1.0, 1.0),
                     alpha=float(mat['colour'][3]), shininess=50.0, color_source=ColorSource.VERTEX, alpha_source=ColorSource.VERTEX,
                     lighting=LightingModel.UNLIT, enable_specular=False, is_translucent=translucent, texture_layers=layers,
                     fragment_blending=blending)
    out.no_depth_update = translucent   # (see-through parts do not hide what is behind them)
    if translucent and blending is not None: blending.no_depth_update = True   # (NOTICES 19:45 usum-link-arenas: added meshes wrote depth; spread-all a variant)
    return out, mode


def _uv(uv, t):
    su, sv, rot, tu, tv = t
    u, v = uv[0] * su, uv[1] * sv
    if rot:
        c, s = math.cos(rot), math.sin(rot)
        u, v = u * c - v * s, u * s + v * c
    return (u + tu, 1.0 - (v + tv))   # (the neutral stage's v runs down from the top; IR's up from the bottom)


def _bake(normal, bake):
    """a lit source's vertex colour: sky light from above plus the sun's, Lambert"""
    sx, sy, sz = bake['sun']
    d = max(0.0, normal[0] * sx + normal[1] * sy + normal[2] * sz)
    up = 0.5 + 0.5 * normal[1]
    return tuple(min(1.0, bake['ground'][c] * (1 - up) + bake['sky'][c] * up + bake['sun_colour'][c] * d) for c in range(3)) + (1.0,)


def _split_tall(stage, fit, report):
    """GX takes textures up to 1024 x 1024. A picture twice as tall as that (Sword's crowd sheets, 1024 x 2048) is cut into
    its upper and lower half, and each mesh that uses it into the triangles of each half, so nothing is written below
    the source's size. Only when no triangle crosses the cut (after whole-number repeats are taken off its v) and the
    material's UV transform is a whole-number shift; otherwise the picture is left for Images.get to halve."""
    limit = int(fit.get('max_texture', 1024))
    out, done = [], {}
    for me in stage['meshes']:
        mat = stage['materials'][me['material']]
        t = stage['textures'].get(mat['albedo']) if mat['albedo'] else None
        su, sv, rot, tu, tv = mat['uv']
        n = len(me['positions'])
        ok = (t is not None and t['width'] <= limit < t['height'] <= 2 * limit and t['height'] % 2 == 0 and len(me['uv0']) == n
              and su == 1 and sv == 1 and not rot and float(tv).is_integer() and not any(d in me['name'] for d in (fit.get('drop') or [])))
        halves = {0: [], 1: []}
        if ok:
            for tri in me['triangles']:
                if max(tri) >= n:
                    continue
                vs = [me['uv0'][i][1] for i in tri]
                base = math.floor(min(vs) + 1e-5)
                vs = [v - base for v in vs]
                if max(vs) <= 0.5 + 1e-4:
                    halves[0].append((tri, base))
                elif min(vs) >= 0.5 - 1e-4 and max(vs) <= 1.0 + 1e-4:
                    halves[1].append((tri, base))
                else:
                    ok = False
                    break
        if not ok:
            out.append(me)
            continue
        w, h = t['width'], t['height']
        for half in (0, 1):
            if not halves[half]:
                continue
            tname = '%s#%s' % (mat['albedo'], ('upper', 'lower')[half])
            if tname not in stage['textures']:
                px = bytes(t['rgba'])
                stage['textures'][tname] = dict(t, height=h // 2, rgba=px[half * (h // 2) * w * 4:(half + 1) * (h // 2) * w * 4])
            mkey = '%s#%d' % (me['material'], half)
            stage['materials'].setdefault(mkey, dict(mat, albedo=tname, uv=(1.0, 1.0, 0.0, tu, 0.0), wrap=(mat['wrap'][0], 'clamp')))
            new = {'name': '%s#%s' % (me['name'], ('upper', 'lower')[half]), 'material': mkey, 'positions': [], 'normals': [], 'uv0': [],
                   'uv1': [], 'colors': [], 'triangles': [], 'bone': me.get('bone', '')}
            index = {}
            for tri, base in halves[half]:
                ids = []
                for i in tri:
                    if (i, base) not in index:
                        index[(i, base)] = len(new['positions'])
                        new['positions'].append(me['positions'][i])
                        for key in ('normals', 'uv1', 'colors'):
                            if len(me[key]) == n:
                                new[key].append(me[key][i])
                        u, v = me['uv0'][i]
                        new['uv0'].append((u, min(1.0, max(0.0, (v - base - 0.5 * half) * 2.0))))
                    ids.append(index[(i, base)])
                new['triangles'].append(tuple(ids))
            out.append(new)
        done.setdefault(mat['albedo'], {'name': mat['albedo'], 'source': [w, h], 'written': '2 x %d x %d' % (w, h // 2), 'meshes': []})['meshes'].append(me['name'].split('/')[-1])
    stage['meshes'] = out
    report['textures_split'] = list(done.values())


def build(stage, fit, template_rdat, log=print):
    report = {'name': stage['name'], 'source': stage['source'], 'fit': fit, 'dropped': list(stage.get('dropped') or []),
              'textures_halved': [], 'texels_written': 0, 'models': []}
    _split_tall(stage, fit, report)
    ox, oy, oz = fit.get('origin', (0.0, 0.0, 0.0))
    turn = math.radians(fit.get('turn', 0.0))
    ct, st = math.cos(turn), math.sin(turn)
    k = R.UNIT * fit.get('scale', 1.0)

    # layers the source lays on the floor a millimetre apart (Turffield: grass, centre logo, lines, big logo) would flicker
    # here: heights within 'band' metres of the floor are multiplied by 'factor'; 'lift' adds metres to named meshes that
    # share one height in the source
    spread = fit.get('spread')
    lift = {mi: up for mi, me in enumerate(stage['meshes']) for part, up in ((spread or {}).get('lift') or {}).items() if part in me['name']}

    def point(p, up=0.0):
        x, y, z = (p[0] - ox) * k, (p[1] - oy) * k, (p[2] - oz) * k
        if spread and abs(y) <= spread['band']:
            y = y * spread['factor'] + up
        return (x * ct + z * st, y, -x * st + z * ct)

    def direction(n):
        return (n[0] * ct + n[2] * st, n[1], -n[0] * st + n[2] * ct)
    images = Images(stage, fit, report)
    if fit.get('cutout_cmpr'):
        uses = {}
        for me in stage['meshes']:
            m = stage['materials'][me['material']]
            if m.get('albedo') and not any(d in me['name'] for d in (fit.get('drop') or [])):
                mode = 'add' if any(a in me['name'] for a in (fit.get('additive') or [])) else m['alpha']
                uses.setdefault(m['albedo'], []).append((mode, m.get('alpha_ref', 0.5), m['colour'][3]))
        for name, us in uses.items():
            if all(u[0] == 'test' and u[2] >= 0.999 for u in us):   # (an opaque user would see black where the cut is)
                images.cut_at[name] = min(u[1] for u in us)
    drop, floor_names = fit.get('drop') or [], fit.get('floor')
    bake = fit.get('bake')
    groups = {'floor': [], 'opaque': [], 'test': [], 'blend': []}
    for mi, me in enumerate(stage['meshes']):
        if any(d in me['name'] for d in drop):
            report['dropped'].append(me['name'] + ' (asked)')
            continue
        mat = stage['materials'][me['material']]
        ao = None
        if fit.get('ao_bake') and mat.get('second') and mat['second'][1] == 'multiply' and mat['second'][0] in stage['textures']:
            # the second (ambient-occlusion) map read at each vertex (its red channel: the others hold other data) and
            # multiplied into the vertex colour, in place of a second texture layer
            ao = stage['textures'][mat['second'][0]]
            mat = dict(mat, second=None)
        if any(a in me['name'] for a in (fit.get('additive') or [])):
            mat = dict(mat, alpha='add')   # (a light effect: the source adds it to the picture)
        paint = next((c for part, c in (fit.get('paint') or {}).items() if part in me['name']), None)
        n = len(me['positions'])
        tris = [t for t in me['triangles'] if t[0] != t[1] and t[1] != t[2] and t[0] != t[2] and max(t) < n]
        if not tris:
            continue
        pos = [point(p, lift.get(mi, 0.0)) for p in me['positions']]
        nrm = [direction(v[:3]) for v in me['normals']] if len(me['normals']) == n else None
        has_uv1 = len(me['uv1']) == n
        material, mode = _material(mat, images, has_uv1)
        faces, uvs, uvs1, cols, alphas, normals = [], [], [], [], [], []
        vc = me['colors'] if (mat.get('vertex_colour') and len(me['colors']) == n) else None
        for a, b, c in tris:
            faces.append([a, b, c])
            for vi in (a, b, c):
                uvs.append(_uv(me['uv0'][vi], mat['uv']) if len(me['uv0']) == n else (0.0, 0.0))
                if has_uv1:
                    uvs1.append((me['uv1'][vi][0], 1.0 - me['uv1'][vi][1]))
                if vc is not None:
                    col = (tuple(vc[vi]) + (1.0,) * 4)[:4]
                elif bake and nrm is not None and not mat.get('unlit'):
                    col = _bake(nrm[vi], bake)
                else:
                    col = (1.0, 1.0, 1.0, 1.0)
                if ao is not None and has_uv1:
                    au, av = me['uv1'][vi][0] % 1.0, me['uv1'][vi][1] % 1.0
                    shade = ao['rgba'][(min(ao['height'] - 1, int(av * ao['height'])) * ao['width'] + min(ao['width'] - 1, int(au * ao['width']))) * 4] / 255.0
                    col = (col[0] * shade, col[1] * shade, col[2] * shade, col[3])
                tint = mat['colour']
                if paint is not None:
                    col, tint = tuple(paint) + (1.0,), (1.0, 1.0, 1.0, tint[3])
                cols.append((col[0] * tint[0], col[1] * tint[1], col[2] * tint[2], 1.0))
                alphas.append((col[3] * tint[3],) * 3 + (1.0,))
                normals.append(nrm[vi] if nrm is not None else (0.0, 1.0, 0.0))
        uv_layers = [IRUVLayer(name='uvtex_0', uvs=uvs)]
        if has_uv1 and len(material.texture_layers) > 1 and material.texture_layers[1].uv_index == 1:
            uv_layers.append(IRUVLayer(name='uvtex_1', uvs=uvs1))
        name = 's%03d_%s' % (mi, me['name'].split('/')[-1][:40])
        item = dict(name=name, id=name, vertices=pos, faces=faces, uv_layers=uv_layers,
                    color_layers=[IRColorLayer(name='color_0', colors=cols), IRColorLayer(name='alpha_0', colors=alphas)],
                    normals=normals, material=material, cull_back=mat['cull'] in ('back',), cull_front=mat['cull'] == 'front')
        if floor_names is not None:
            is_floor = any(f in me['name'] for f in floor_names)
        else:
            is_floor = mode == 'opaque' and _level_area(pos, tris) > 4.0
        key = 'floor' if is_floor and mode in ('opaque', 'test') else 'opaque' if mode == 'opaque' else 'test' if mode == 'test' else 'blend'
        groups[key].append((mat.get('layer', 0), mat.get('priority', 0), mi, item, len(tris)))
    if fit.get('depth_spread'):
        # (spread-all group A, 2026-12-13; copied from the flicker job's hook) parallel faces nearer to each other than
        # the battle camera's depth buffer can tell apart are moved apart along their normal: see depth_spread.py.
        import depth_spread as DS
        dm = []
        for gk, items in groups.items():
            for _l, _p, mi_, item, _n in items:
                m_ = item['material']
                md = ('top' if item['name'].endswith('_top') else 'add' if (m_.is_translucent and m_.fragment_blending is not None)
                      else 'blend' if m_.is_translucent else 'test' if m_.fragment_blending is not None else 'opaque')
                dm.append({'name': item['name'], 'material': stage['meshes'][mi_]['material'] if mi_ >= 0 else '', 'mesh': stage['meshes'][mi_]['name'] if mi_ >= 0 else '',
                           'mode': md, 'vertices': item['vertices'], 'faces': item['faces'], 'cull_back': item['cull_back'], 'cull_front': item['cull_front']})
        if fit['depth_spread'].get('measure_only'):
            m = DS.spread(dm, dict(fit['depth_spread'], measure_only=True), log)
            report['depth_spread_measure'] = m
            log('depth_spread MEASURE: %d pairs, %d lack room (%.1f m2; %.1f m2 nearer than 150 m), %d crossing pairs (%.1f m2)' % (
                m['pairs'], m['pairs_lacking_room'], m['lacking_m2'], m['lacking_m2_nearer_than_150m'], m['crossing_pairs'], m['crossing_lacking_m2']))
        else:
            before = DS.spread(dm, dict(fit['depth_spread'], measure_only=True), log)
            report['depth_spread'] = DS.spread(dm, fit['depth_spread'], log)
            for _again in range(int(fit['depth_spread'].get('passes', 2)) - 1):
                r2 = DS.spread(dm, fit['depth_spread'], log)
                report['depth_spread'].setdefault('later_passes', []).append({k: r2[k] for k in ('pairs_lacking_room_before', 'pairs_lacking_room_after', 'lacking_m2_before', 'lacking_m2_after', 'pieces_moved', 'vertices_moved', 'largest_move_mm', 'still_lacking', 'crossing')})
            report['depth_spread']['measured_before'] = before
            report['depth_spread']['measured_after'] = DS.spread(dm, dict(fit['depth_spread'], measure_only=True), log)
            log('depth_spread: measured again: %d pairs lack room (%.0f m2; %.0f m2 nearer than 150 m), before %d (%.0f m2; %.0f m2)' % (
                report['depth_spread']['measured_after']['pairs_lacking_room'], report['depth_spread']['measured_after']['lacking_m2'], report['depth_spread']['measured_after']['lacking_m2_nearer_than_150m'],
                before['pairs_lacking_room'], before['lacking_m2'], before['lacking_m2_nearer_than_150m']))
    sky = fit.get('sky')
    if sky:
        # not the source's: a plain dome behind everything (the source game draws its sky as a separate model that is
        # not part of the area), its colour running from the horizon's to the top's; an 8 x 8 white texture
        stage['textures'].setdefault('stage_white', {'width': 8, 'height': 8, 'rgba': b'\xff' * 256, 'format': 'made'})
        white = {'albedo': 'stage_white', 'second': None, 'alpha': 'opaque', 'alpha_ref': 0.0, 'cull': 'none', 'uv': (1, 1, 0, 0, 0),
                 'wrap': ('repeat', 'repeat'), 'colour': (1, 1, 1, 1), 'emission': None, 'vertex_colour': True, 'unlit': True}
        material, _mode = _material(white, images, False)
        rad, rings, segs = float(sky.get('radius', 250.0)), 8, 24
        pts, cols = [], []
        for r in range(rings + 1):
            el = -0.12 + (math.pi / 2 + 0.12) * r / rings
            t = max(0.0, math.sin(el)) ** 0.6
            col = tuple(sky['horizon'][c] * (1 - t) + sky['top'][c] * t for c in range(3)) + (1.0,)
            for q in range(segs):
                az = 2 * math.pi * q / segs
                pts.append((rad * math.cos(el) * math.cos(az), rad * math.sin(el), rad * math.cos(el) * math.sin(az)))
                cols.append(col)
        faces, fc, fa, fn, fu = [], [], [], [], []
        for r in range(rings):
            for q in range(segs):
                i0, i1, i2, i3 = r * segs + q, r * segs + (q + 1) % segs, (r + 1) * segs + q, (r + 1) * segs + (q + 1) % segs
                for tri in ((i0, i1, i2), (i1, i3, i2)):
                    faces.append(list(tri))
                    for vi in tri:
                        fc.append(cols[vi]); fa.append((1.0, 1.0, 1.0, 1.0)); fn.append((0.0, -1.0, 0.0)); fu.append((0.5, 0.5))
        item = dict(name='sky_dome', id='sky_dome', vertices=pts, faces=faces, uv_layers=[IRUVLayer(name='uvtex_0', uvs=fu)],
                    color_layers=[IRColorLayer(name='color_0', colors=fc), IRColorLayer(name='alpha_0', colors=fa)], normals=fn,
                    material=material, cull_back=False, cull_front=False)
        groups['opaque'].insert(0, (0, 0, -1, item, len(faces)))
        report['sky'] = sky
    scene_models = []
    for label, keys in (('floor', ['floor']), ('stage', ['opaque', 'test', 'blend'])):
        items = []
        for kname in keys:
            items += sorted(groups[kname], key=lambda g: g[:3]) if kname == 'blend' else groups[kname]
        if not items:
            continue
        bones = [_bone('%s_root' % label, None)]
        meshes = []
        for _l, _p, _mi, item, _n in items:
            bones.append(_bone('%s_%03d' % (label, len(bones)), 0))
            bi = len(bones) - 1
            meshes.append(IRMesh(bone_weights=IRBoneWeights(type=SkinType.RIGID, bone_name=bones[bi].name), parent_bone_index=bi, **item))
            bones[bi].mesh_indices.append(len(meshes) - 1)
        refine_bone_flags(bones, meshes, logger=StubLogger())
        C._xlu_flags(bones, meshes)
        scene_models.append(IRModel(name='%s_%s' % (stage['name'], label), bones=bones, meshes=meshes, bone_animations=[]))
        report['models'].append({'model': label, 'meshes': len(meshes), 'triangles': sum(g[4] for g in items),
                                 'names': [g[3]['name'] for g in items][:200]})
    room = read_room(template_rdat)
    if fit.get('near') and room.cameras:
        # the room camera's near plane (metres): the template's 1 cm leaves the depth buffer too coarse for a stage 200 m
        # across (layers 10 cm apart flicker 40 m away); XD's own bigger rooms use 0.3 m (D2_crater_colo_bf)
        room.cameras[0].near = float(fit['near'])
    scene = IRScene(models=scene_models, lights=room.lights, cameras=room.cameras[:1], fogs=room.fogs[:1])
    report['lights'] = [str(l)[:200] for l in room.lights]
    report['receive'] = [0] if groups['floor'] else []
    report['textures'] = len(images.made)
    t0 = time.time()
    roots, sections = compose_scene(scene, {}, StubLogger())
    dat = serialize(roots, sections, StubLogger())
    report['rdat_bytes'] = len(dat)
    report['seconds'] = round(time.time() - t0, 1)
    return dat, report


def _level_area(pos, tris):
    """square metres of level, upward triangles within 5 cm of the floor inside the battle's area"""
    area = 0.0
    for a, b, c in tris:
        pa, pb, pc = pos[a], pos[b], pos[c]
        if max(abs(pa[1]), abs(pb[1]), abs(pc[1])) > 0.05:
            continue
        cx, cz = (pa[0] + pb[0] + pc[0]) / 3, (pa[2] + pb[2] + pc[2]) / 3
        if abs(cx) > AREA_X or abs(cz) > AREA_Z:
            continue
        nx = (pb[2] - pa[2]) * (pc[0] - pa[0]) - (pb[0] - pa[0]) * (pc[2] - pa[2])
        area += abs(nx) / 2
    return area


def check(stage, fit, rdat_path, log=print):
    """the written archive read back: its triangles, textures and bounds against the neutral stage's"""
    sc = read_room(rdat_path)
    tris = sum(len(me.faces) for m in sc.models for me in m.meshes)
    vs = [v for m in sc.models for me in m.meshes for v in me.vertices]
    lo = [round(min(v[q] for v in vs), 2) for q in range(3)]
    hi = [round(max(v[q] for v in vs), 2) for q in range(3)]
    texs = {}
    for m in sc.models:
        for me in m.meshes:
            for tl in me.material.texture_layers:
                texs[tl.image.name] = (tl.image.width, tl.image.height)
    return {'models': len(sc.models), 'triangles_read_back': tris, 'bounds_m': [lo, hi], 'textures': len(texs),
            'lights': len(sc.lights), 'cameras': len(sc.cameras)}
