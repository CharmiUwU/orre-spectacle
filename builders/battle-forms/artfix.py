"""artfix.py (forms2-art, 2026-12-14): per-look fixes for the converted form looks, on top of final-4's (fixes4.FIXES)
and skinbake's. install() after final3/final4/fixes4/skinbake hooks are in place (art_build.py and dump_baked.py do).

Why (see PROGRESS.md):
  - Scarlet draws the emission of a 'FresnelBlend' material, and of a material with EnableFresnelEmission, by the
    Fresnel term: strong at the outline, weak face-on. The bake added each layer's emission at full strength and
    summed the layers' glows where their masks overlap: Terastal's mint/yellow-green/cyan fur came out near white
    and its shell bright blue. Here a material's glows are weighted by the Fresnel term's mean over the visible
    hemisphere, bias + (1 - bias) * 2 / ((p + 1) (p + 2)) for FresnelPower p, and each layer's glow covers the one under
    it as its colour does (skinbake_art: flag 1024), instead of adding up.
  - Terastal's clear coat ('Transparent', body_d1) has a 2x2 layer mask whose alpha paints layer 4, pure blue (a
    metallic reflection tint in Scarlet), over all of it; at the converter's glass alpha (FresnelAlphaMin 1 -> 0.85)
    it hid the hexagons and their symbols under flat blue. Scarlet's own base alpha for it is 0.2: it is drawn at the
    converter's lowest glass alpha (0.35) in a pale blue-white (the reflection's tint at 0.65 metal over white).
"""
import os, sys, struct

HERE = os.path.dirname(os.path.abspath(__file__))
EXE_ART = os.environ['SKIN_ART']
_lerp = [False]


def fresnel_mean(p, bias=0.0):
    return bias + (1.0 - bias) * 2.0 / ((p + 1.0) * (p + 2.0))


def _fresnel_glow(m, p, bias=0.0, extra=1.0):
    """weight a material's emission by the Fresnel term's mean; mark it for the in-order glow mix"""
    w = fresnel_mean(p, bias) * extra
    f = m['floats']
    for k in range(1, 6):
        key = 'EmissionIntensityLayer%d' % k
        if (f.get(key) or 0) > 0:
            f[key] = f[key] * w
        elif m['vec4'].get('EmissionColorLayer%d' % k):
            # (a layer the idle animates (skinbake._lit_glow would light it at 0.8): its glow is a Fresnel glow too)
            f[key] = 0.8 * w
    if (f.get('EmissionIntensity') or 0) > 0:
        f['EmissionIntensity'] = f['EmissionIntensity'] * w
    m['_art_lerp'] = True


def terastal(mats):
    for name, m in mats.items():
        sh = m['shader'][0][0] if m['shader'] else ''
        params = dict(sum((list(p.items()) for _, p in m['shader']), []))
        f = m['floats']
        if sh == 'FresnelBlend':           # the fur (body_c1)
            _fresnel_glow(m, f.get('FresnelPower', 1.0) or 1.0, f.get('FresnelAngleBias', 0.0) or 0.0, FUR_GLOW)
        elif params.get('EnableFresnelEmission') == 'True':   # the shell (body_b_01) and its symbols (body_b_02)
            _fresnel_glow(m, f.get('FresnelPower', 5.0) or 5.0, f.get('FresnelAngleBias', 0.0) or 0.0)
        elif sh == 'Transparent':          # the clear coat (body_d1)
            m['vec4']['BaseColorLayer4'] = GLASS_TINT
            m['_art_glass'] = GLASS_ALPHA


def stellar(mats):
    """Stellar: the top turtle's fur as Terastal's; the 18 jewels and the top glass ('Transparent' body_b_01, Scarlet's
    base alpha 0.3) drawn at JEWEL_ALPHA so the type symbols inside them (body_b_02, at the jewels' middle) show; the
    star the jewels' layer mask A lights white (EmissionIntensityLayer4 1.0) kept at STAR_GLOW of it, as it sat over the
    symbols; the dome (FresnelEffect body_a: a flat blue, its colour in Scarlet comes from the light it refracts and
    reflects) given its facets' colours: each texel's relief normal reflects the battle camera's view into the Stellar
    crown effect's own rainbow texture (ej_crown99.ptcl cpt_3_flow0604s), IRIS_AMOUNT of it mixed in."""
    for name, m in mats.items():
        sh = m['shader'][0][0] if m['shader'] else ''
        f = m['floats']
        if sh == 'FresnelBlend':           # the top turtle's fur (body_e)
            _fresnel_glow(m, f.get('FresnelPower', 1.0) or 1.0, f.get('FresnelAngleBias', 0.0) or 0.0, FUR_GLOW)
        elif sh == 'Transparent':          # the jewels and the glass (body_b_01)
            m['_art_glass'] = JEWEL_ALPHA
            if (f.get('EmissionIntensityLayer4') or 0) > 0:
                f['EmissionIntensityLayer4'] = f['EmissionIntensityLayer4'] * STAR_GLOW
        elif sh == 'FresnelEffect':        # the dome (body_a)
            m['_art_iris'] = (IRIS_AMOUNT, IRIS_GAIN)


FUR_GLOW = float(os.environ.get('ART_FUR_GLOW', '0'))
GLASS_TINT = (0.08, 0.155, 1.0, 1.0)   # (sRGB 80, 110, 255: navy cells under it come out as HOME's 25, 40, 180)
GLASS_ALPHA = 0.35
JEWEL_ALPHA = float(os.environ.get('ART_JEWEL_ALPHA', '0.35'))
STAR_GLOW = float(os.environ.get('ART_STAR_GLOW', '0'))
IRIS_AMOUNT = float(os.environ.get('ART_IRIS', '0.55'))
IRIS_GAIN = float(os.environ.get('ART_IRIS_GAIN', '1.0'))

FIXES = {'pm1130_12_00': terastal, 'pm1130_13_00': stellar}

# ---- the Stellar crown (Scarlet draws it as a battle effect, effect/battle_ej/ej_99/ej_crown99.ptcl, over a Stellar
# Pokemon's head; the model files have none): its ring, ring jewels, crystal Terapagos with the star crest, and the
# back marks, as parts of the model on the bone under the top glass, scaled CROWN_SCALE (cm per metre of the effect)
CROWN_GAME = 'scarlet-upd'
CROWN_PATH = 'effect/battle_ej/ej_99/ej_crown99.ptcl'
CROWN_PARTS = ('upm_ej_18_nj_ring', 'upm_ej_18_nj_ring_jewel', 'upm_ej_18_nj_body', 'upm_ej_18_nj_mark_back')
CROWN_SCALE = float(os.environ.get('ART_CROWN_SCALE', '29'))
CROWN_AT = (0.0, float(os.environ.get('ART_CROWN_Y', '104')), 0.0)
CROWN_BONE = 'waist_a'
_crown = {}


def _crown_data():
    if _crown:
        return _crown
    import run_trinity, bntx, crown_parse
    data = run_trinity.fs_for(CROWN_GAME).read(CROWN_PATH)
    g = data.index(b'G3PR'); fres = data.index(b'FRES', g)
    _crown['models'] = {m['name']: m for m in crown_parse.parse_bfres(data[fres:])}
    b = data.index(b'BNTX', data.index(b'GRTF'))
    tex = {}
    for t in bntx.textures(data[b:]):
        if t['name'] in ('upt_3_ej_nj_color1601', 'cpt_3_flow0604s'):
            w, h, px = bntx.decode(t, 1024)
            tex[t['name']] = {'width': w, 'height': h, 'rgba': bytes(px)}
    _crown['tex'] = tex
    return _crown


def _crown_atlas():
    """the effect's colour sheet (its 18 type colours, the crystal Terapagos's mint and blue), 256 px, with its unused
    grey band made white for the ring (the ring's own texture, upt_3_ej_rainbow_color1601, is not in the file)"""
    from PIL import Image
    t = _crown_data()['tex']['upt_3_ej_nj_color1601']
    im = Image.frombytes('RGBA', (t['width'], t['height']), t['rgba']).convert('RGBA').resize((256, 256), Image.BOX)
    px = im.load()
    for y in range(256):
        for x in range(256):
            r, g, b, a = px[x, y]
            if abs(r - 192) < 6 and abs(g - 192) < 6 and abs(b - 192) < 6:
                px[x, y] = (236, 244, 255, 255)
    return {'name': 'pm1130_13_00_crown_atlas', 'width': 256, 'height': 256, 'rgba': im.tobytes()}


RING_UV = None   # (found on the atlas: a white texel)


def add_crown(model, shiny, log=print):
    """the crown's meshes into a trinity model (bind pose, cm), its atlas into both texture sets"""
    d = _crown_data()
    sk = model['skeleton']
    bone = next(i for i, b in enumerate(sk) if b['name'] == CROWN_BONE)
    atlas = _crown_atlas()
    key = atlas['name']
    model['texture_data'][key] = dict(atlas)
    shiny[key] = dict(atlas, name=key + '_rare')
    model['materials']['art_crown'] = {'albedo': key, 'wrap': (0, 0), 'uv_transform': (1.0, 1.0, 0.0, 0.0), 'translucent': False, 'cull': False}
    # a white texel of the atlas for the ring
    px = atlas['rgba']; white = None
    for y in range(256):
        for x in range(256):
            i = (y * 256 + x) * 4
            if px[i:i + 3] == bytes((236, 244, 255)):
                white = ((x + 0.5) / 256, (y + 0.5) / 256)
                break
        if white: break
    s = CROWN_SCALE
    tris = 0
    for part in CROWN_PARTS:
        m = d['models'][part]
        P = m['cols']['_p0']; N = m['cols'].get('_n0') or [(0.0, 1.0, 0.0)] * len(P); U = m['cols'].get('_u0') or [(0.0, 0.0)] * len(P)
        if part.endswith('nj_ring'):
            U = [white] * len(P)
        model['meshes'].append({
            'name': 'art_crown_' + part.split('_nj_')[1], 'material': 'art_crown', 'bone': bone,
            'positions': [(p[0] * s + CROWN_AT[0], p[1] * s + CROWN_AT[1], p[2] * s + CROWN_AT[2]) for p in P],
            'normals': [tuple(n[:3]) for n in N], 'uv0': [(u[0], u[1]) for u in U], 'uv1': [], 'colors': [],
            'weights': [[(bone, 1.0)] for _ in P], 'triangles': [tuple(t) for t in m['tris']], 'shape': 'art_crown'})
        tris += len(m['tris'])
    log('  forms2-art: Stellar crown added (%d triangles, scale %.1f, at %s on %s)' % (tris, s, CROWN_AT, CROWN_BONE))
    return tris


CROWN_FOR = {'pm1130_13_00'}


def install():
    import trinity, skinbake, fixes4, run_trinity
    if getattr(trinity, '_artfix', False):
        return
    trinity._artfix = True
    sys.path.insert(0, HERE)
    fixes4.FIXES.update(FIXES)
    run0 = skinbake.run
    def run(job, out_w, out_h):
        if _lerp[0]:
            job = bytearray(job)
            fl = struct.unpack_from('<I', job, 20)[0] | 1024
            struct.pack_into('<I', job, 20, fl)
            old = skinbake.EXE
            skinbake.EXE = EXE_ART
            try:
                return run0(bytes(job), out_w, out_h)
            finally:
                skinbake.EXE = old
        return run0(job, out_w, out_h)
    skinbake.run = run
    bt0 = skinbake.bake_texture
    def bake_texture(mats, meshes, decode, target, log=None):
        _lerp[0] = bool(mats and mats[0].get('_art_lerp'))
        try:
            return bt0(mats, meshes, decode, target, log)
        finally:
            _lerp[0] = False
    skinbake.bake_texture = bake_texture
    st0 = run_trinity.see_through
    def see_through(model, fs, folder, layout=None):
        done = st0(model, fs, folder, layout)
        for name, m in model['materials_raw'].items():
            a = m.get('_art_glass')
            mat = model['materials'].get(name)
            if a and mat is not None and mat.get('translucent'):
                mat['alpha'] = a
                done.append('%s alpha %.2f (forms2-art)' % (name, a))
        return done
    run_trinity.see_through = see_through
    bt1 = skinbake.bake_texture
    def bake_texture_iris(mats, meshes, decode, target, log=None):
        _iris[0] = mats[0].get('_art_iris') if mats else None
        try:
            return bt1(mats, meshes, decode, target, log)
        finally:
            _iris[0] = None
    skinbake.bake_texture = bake_texture_iris
    run1 = skinbake.run
    def run_iris(job, out_w, out_h):
        if _iris[0]:
            t = _crown_data()['tex']['cpt_3_flow0604s']
            job = bytearray(job)
            struct.pack_into('<I', job, 20, struct.unpack_from('<I', job, 20)[0] | 2048)
            job += struct.pack('<II', t['width'], t['height']) + t['rgba'] + struct.pack('<2f', *_iris[0])
            old = skinbake.EXE
            skinbake.EXE = EXE_ART
            try:
                return run1(bytes(job), out_w, out_h)
            finally:
                skinbake.EXE = old
        return run1(job, out_w, out_h)
    skinbake.run = run_iris
    import switch2pkx
    cp0 = switch2pkx.convert_pair
    def convert_pair(model, shiny_textures, name, out_dir, max_texture=256, log=print):
        if name in CROWN_FOR and not model.get('_art_crown'):
            model['_art_crown'] = add_crown(model, shiny_textures, log)
        return cp0(model, shiny_textures, name, out_dir, max_texture, log)
    switch2pkx.convert_pair = convert_pair
    install_recolour()
    install_portraits()


_iris = [None]


# ---- Cramorant's Gulping and Gorging pictures (forms2-art) ----
# Their idle holds the head tipped back with the catch in the open pouch. Seen from the portrait's usual side (turned
# 28 degrees to the picture's left) the pouch and catch cover the eye, and the face window (eyes x 2, at most the head)
# showed only the pouch. Gulping is drawn from the other side (-28: the eye and the Arrokuda together), Gorging turned
# further the usual way (75: Cramorant's eye beside the Pikachu's face, its shut eye and open mouth, as Pokemon HOME
# shows them); the face window on the head and the catch together (the box of the eyes and every head-carried point).
# (Palafin's Hero Form: its face picture was a chest crop (the window, eyes x 2 wide, sat between the eyes and the
# heart); framed on the eyes instead (EYE_FRAME: 2.0 x their span, their middle at 36 % of the height): head, both
# eyes and the top of the heart, from the usual side)
SIDE_PORTRAIT = {'pm1038_12_00': 28.0, 'pm0917_12_00': -28.0, 'pm0917_13_00': float(os.environ.get('ART_SIDE_GORGING', '75'))}
FACE_FILL_SIDE = 1.05
EYE_FRAME = {'pm1038_12_00': (float(os.environ.get('ART_HERO_K', '2.0')), float(os.environ.get('ART_HERO_AT', '0.36')))}
_side = [None, None]


def _render_side(portrait, parts, has_head=True, layout_cache=None):
    import math
    yaw = math.radians(_side[0])
    keep = (portrait._CY, portrait._SY)
    portrait._CY, portrait._SY = math.cos(yaw), math.sin(yaw)
    try:
        if layout_cache and 'vpts' in layout_cache and len(layout_cache['vpts']) == len(parts):
            work_parts = [dict(p, _vpts=vp, _vnrm=vn) for p, vp, vn in zip(parts, layout_cache['vpts'], layout_cache['vnrm'])]
            body_window, face_window = layout_cache['body_window'], layout_cache['face_window']
        else:
            vpts_list = [[portrait._view(v) for v in p['vertices']] for p in parts]
            vnrm_list = [[portrait._view(n) for n in p['normals']] for p in parts]
            work_parts = [dict(p, _vpts=vp, _vnrm=vn) for p, vp, vn in zip(parts, vpts_list, vnrm_list)]
            framed = [p for p in work_parts if p['kind'] != 'add'] or work_parts
            seen = portrait._framed_points(framed)
            x0, y0, x1, y1 = portrait._box(seen)
            side = max(x1 - x0, y1 - y0) / (1.0 - 2 * portrait.MARGIN)
            body_window = ((x0 + x1 - side) / 2, (y0 + y1 - side) / 2, side)
            eyes = [vp for p in framed if p.get('eye') for vp in p['_vpts']]
            head = [vp for p in framed for vp, w in zip(p['_vpts'], p['head']) if w >= 0.5]
            frame = EYE_FRAME.get(_side[1])
            if frame and len(eyes) >= 4:   # (on the eyes: k times their span, their middle at `at` of the height)
                k, at = frame
                ex0, ey0, ex1, ey1 = portrait._box(eyes)
                fside = max(ex1 - ex0, ey1 - ey0) * k
                face_window = ((ex0 + ex1 - fside) / 2, (ey0 + ey1) / 2 - fside * at, fside)
            else:
                hx0, hy0, hx1, hy1 = portrait._box(eyes + head)
                fside = max(hx1 - hx0, hy1 - hy0) * FACE_FILL_SIDE
                face_window = ((hx0 + hx1 - fside) / 2, (hy0 + hy1 - fside) / 2, fside)
            if layout_cache is not None:
                layout_cache.update(vpts=vpts_list, vnrm=vnrm_list, body_window=body_window, face_window=face_window, hidden_map=None)
        S, B, F = portrait.SUPER, portrait.BODY, portrait.FACE
        body = portrait._down(portrait._draw(work_parts, B * S, body_window), B * S, S)
        face_parts = work_parts
        if _side[1] in EYE_FRAME:   # (a limb in front of the eyes left out of the face, as portrait.render does)
            eyes = [vp for p in work_parts if p.get('eye') for vp in p['_vpts']]
            face_parts, _hm = portrait._unblocked(work_parts, eyes, face_window)
        face = portrait._down(portrait._draw(face_parts, F * S, face_window), F * S, S, background=(0, 0, 0))
        return portrait.gftexture.encode_png(B, B, bytes(body)), portrait.gftexture.encode_png(F, F, bytes(face))
    finally:
        portrait._CY, portrait._SY = keep


def install_portraits():
    import switch2pkx, portrait
    if getattr(portrait, '_artfix', False):
        return
    portrait._artfix = True
    r0 = portrait.render
    def render(parts, has_head=True, layout_cache=None):
        if _side[0] is not None:
            return _render_side(portrait, parts, has_head, layout_cache)
        return r0(parts, has_head, layout_cache)
    portrait.render = render
    cp0 = switch2pkx.convert_pair
    def convert_pair(model, shiny_textures, name, out_dir, max_texture=256, log=print):
        _side[0], _side[1] = SIDE_PORTRAIT.get(name), name
        try:
            return cp0(model, shiny_textures, name, out_dir, max_texture, log)
        finally:
            _side[0] = _side[1] = None
    switch2pkx.convert_pair = convert_pair


# ---- Gorging's Pikachu (forms2-art) ----
# Its colour map (pm0917_11_00_body_c_alb, 'SSS', no layers) is a pale yellow, 237, 210, 108 (saturation 0.55); Scarlet
# shows it as bright Pikachu yellow (HOME's Gorging picture: 246, 224, 58, hue 0.148, saturation 0.76), and Pikachu's
# own model bakes here to a fully saturated yellow. The yellow fur of the baked skin (hue 0.09-0.19, value above 0.5)
# is moved to HOME's hue and saturation, each texel keeping its own shading; the brown stripes, red cheeks, black ear
# tips and the eyes are not in that band and stay as they are.
RECOLOUR = {'pm0917_13_00': {'body_c': (0.148, 0.76 / 0.547)}}


def _recolour(tex, hue, sat_gain):
    import colorsys
    px = bytearray(tex['rgba'])
    for i in range(0, len(px), 4):
        r, g, b = px[i] / 255, px[i + 1] / 255, px[i + 2] / 255
        h, s, v = colorsys.rgb_to_hsv(r, g, b)
        if v < 0.45 or s < 0.2 or not 0.08 <= h <= 0.20:
            continue
        w = min(1.0, (v - 0.45) / 0.1) * min(1.0, (s - 0.2) / 0.1) * min(1.0, (h - 0.08) / 0.02, (0.20 - h) / 0.02)
        nh = h + (hue - h) * w
        ns = min(1.0, s * (1 + (sat_gain - 1) * w))
        r, g, b = colorsys.hsv_to_rgb(nh, ns, v)
        px[i], px[i + 1], px[i + 2] = int(r * 255 + 0.5), int(g * 255 + 0.5), int(b * 255 + 0.5)
    return dict(tex, rgba=bytes(px))


def install_recolour():
    import trinity, skinbake, fixes4
    if getattr(skinbake, '_artfix_recolour', False):
        return
    skinbake._artfix_recolour = True
    def mark(mid, table):
        prev = fixes4.FIXES.get(mid)
        def fix(mats):
            if prev:
                prev(mats)
            for n, v in table.items():
                if n in mats:
                    mats[n]['_art_recolour'] = v
        fix.__name__ = 'artfix_recolour'
        fixes4.FIXES[mid] = fix
    for mid, table in RECOLOUR.items():
        mark(mid, table)
    bt = skinbake.bake_texture
    def bake_texture(mats, meshes, decode, target, log=None):
        tex = bt(mats, meshes, decode, target, log)
        rc = mats[0].get('_art_recolour') if mats else None
        if rc:
            tex = _recolour(tex, *rc)
            if log: log('  forms2-art: %s recoloured (hue %.3f, saturation x%.2f)' % (mats[0]['name'], rc[0], rc[1]))
        return tex
    skinbake.bake_texture = bake_texture
