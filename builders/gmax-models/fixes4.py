"""fixes4.py: final-4's per-look fixes (final4_build.py installs them in each worker). Each is keyed by model id and says
what it changes and why. FIXES4=off turns all of them off (for a before/after); FIXES4_ONLY=name,name keeps only those."""
import os, sys


def _hdr_glow(mats, names=None, white=0.2):
    """A layer whose emission colour is far over 1 (Eternatus's core: 30, 0.6, 15) is a light the game blooms; the bake
    adds emission channel by channel and clips, so every channel reached 1 and the core came out pale pink-white. Such a
    layer is drawn in its emission's own hue instead: the colour scaled so its largest channel is 1, mixed with
    `white` of white for the bloom (the source's own picture shows the core a light magenta, about 224, 128, 208),
    unshaded, and the layer's base colour (which the shader fades into the emission) left out."""
    for name, m in mats.items():
        if names and name not in names:
            continue
        for k in range(1, 5):
            c = m['vec4'].get('EmissionColorLayer%d' % k); li = m['floats'].get('EmissionIntensityLayer%d' % k, 0.0) or 0.0
            if not c or li <= 0 or max(c[:3]) <= 2.0:
                continue
            top = max(c[:3])
            hue = [x / top * (1 - white) + white for x in c[:3]]
            m['vec4']['EmissionColorLayer%d' % k] = tuple(x / (0.6 * li) for x in hue) + (1.0,)   # (the bake adds colour x intensity x 0.6)
            m['vec4']['BaseColorLayer%d' % k] = (0.002, 0.002, 0.002, 1.0)


def _opaque(mats, names):
    """A 'Transparent' material whose alpha is 1 at every angle (FresnelAlphaMin = FresnelAlphaMax = 1) is not glass:
    drawn as glass at 0.85 its inside showed through it. It becomes an ordinary opaque material."""
    for n in names:
        m = mats.get(n)
        if not m or not m['shader'] or m['shader'][0][0] != 'Transparent':
            continue
        f = m['floats']
        if f.get('FresnelAlphaMin', 0.0) >= 1.0 and f.get('FresnelAlphaMax', 0.0) >= 1.0:
            m['shader'] = [('Standard', dict(m['shader'][0][1]))] + list(m['shader'][1:])
            m['alpha_type'] = 'Opaque'


def eternatus(mats):
    """The chest: its cage (body_b_01, body_b_02) is opaque red in Scarlet, and the core inside glows magenta."""
    _opaque(mats, ('body_b_01', 'body_b_02'))
    _hdr_glow(mats)


def _unlit(mats, name, layers):
    """A glow the bake lit because the battle idle's material animation names its parameter, although the idle holds
    it at 0 (its keys carry no value: tools/tracm_tracks.py in the run folder) or names it for another material.
    White is the bake's own mark for 'no glow here' (skinbake._lit_glow)."""
    m = mats.get(name)
    if m:
        for k in layers:
            m['vec4']['EmissionColorLayer%d' % k] = (1.0, 1.0, 1.0, 1.0)
            m['floats']['EmissionIntensityLayer%d' % k] = 0.0


def tauros_aqua(mats):
    """Horns and face spots: the idle keys EmissionIntensityLayer1 at 0 (frames 0 and 120); they are grey, not lit blue."""
    _unlit(mats, 'body_a_01', (1,))


def tauros_blaze(mats):
    """The same for the Blaze breed's layer 2 (keys at frames 0 and 80, value 0): not lit red."""
    _unlit(mats, 'body_a_01', (2,))


def pecharunt(mats):
    """The open shells' rim (body_a_03, layer 2): the idle animates that material's layers 3 and 4 only; layer 2 was lit
    white (1.2) because body_a_02's track has the same parameter name. And the idle sets the shell's own layers 4 and 9
    (body_a_01) to 0.0331, dark, where the material file has 0.871."""
    _unlit(mats, 'body_a_03', (2,))
    m = mats.get('body_a_01')
    if m:
        for k in (4, 9):
            m['vec4']['BaseColorLayer%d' % k] = (0.0331, 0.0331, 0.0331, 1.0)


def rabsca(mats):
    """The haze round the ball ('smoke'): an opaque, lumpy magenta mesh in Scarlet (alpha type Opaque; its
    DisplacementMap only moves its points by 0.03), flatter than the ball so the ball shows in front. It was drawn as
    a see-through aura through that map, at most 0.6, and all but vanished. Drawn as the opaque mesh it is."""
    m = mats.get('smoke')
    if m:
        m['maps'].pop('DisplacementMap', None)


def dragalge_mega(mats):
    """The fins (hair mesh, layer 2 of body_b_01): the layer's own colour is unused (black with a black shadow), and
    Z-A colours them by the material's BaseColor (0.152, 0.074, 0.409, purple) times the grey albedo; the bake left
    BaseColor out, so they were grey. The layer takes BaseColor, and BaseColor x ShadowingColor as its shadow."""
    m = mats.get('body_b_01')
    if m and m['vec4'].get('BaseColor'):
        b = m['vec4']['BaseColor']; sh = m['vec4'].get('ShadowingColor', (1.0, 1.0, 1.0, 1.0))
        m['vec4']['BaseColorLayer2'] = tuple(b[:3]) + (1.0,)
        m['vec4']['ShadowingColorLayer2'] = tuple(b[q] * sh[q] for q in range(3)) + (0.0,)


def zacian_crowned(mats):
    """Its sword (body_b_01): gold in Scarlet's picture. The battle idle's material animation names the four layers'
    EmissionIntensity and holds them at 0 (tracm_tracks.py: keys of 0.0002 or none), so the bake lit them all at its
    fixed value and the blade came out white and pink (EmissionColorLayer1 is a pale cyan over the whole blade)."""
    _unlit(mats, 'body_b_01', (1, 2, 3, 4))


FIXES = {'pm0940_00_00': eternatus, 'pm0128_13_51': tauros_aqua, 'pm0128_12_51': tauros_blaze, 'pm1131_00_00': pecharunt,
         'pm1027_00_00': rabsca, 'pm0710_51_00': dragalge_mega, 'pm0938_12_00': zacian_crowned}

# Skins baked at 1024 although their colour map is 512, because their relief (normal map) is 1024: Dialga-Origin's head
# is a small part of its sheet and came out in blocks on the HP plate's face.
BIG = {'pm0483_12_00': ('body_a_00', 'body_b_00', 'body_b_01')}
_big = set()


def install():
    if os.environ.get('FIXES4') == 'off':
        return
    import trinity
    if getattr(trinity, '_fixes4', False):
        return
    trinity._fixes4 = True
    only = set(filter(None, os.environ.get('FIXES4_ONLY', '').split(',')))
    load = trinity.load
    def load4(fs, folder, model_id, *a, **k):
        fix = FIXES.get(model_id)
        if fix and only and fix.__name__ not in only:
            fix = None
        rm = trinity.read_materials
        if fix:
            def read_materials(data):
                mats = rm(data)
                fix(mats)
                return mats
            trinity.read_materials = read_materials
        try:
            model = load(fs, folder, model_id, *a, **k)
        finally:
            trinity.read_materials = rm
        if model_id in BIG and (not only or 'big' in only):
            model['_fixes4_big'] = set(BIG[model_id])
        return model
    trinity.load = load4
    import skinbake
    bake_model, bake_texture = skinbake.bake_model, skinbake.bake_texture
    def bake_model4(model, read_map, log=None):
        global _big
        _big = model.get('_fixes4_big') or set()
        try:
            return bake_model(model, read_map, log)
        finally:
            _big = set()
    def bake_texture4(mats, meshes, decode, target, log=None):
        if mats and mats[0]['name'] in _big:
            alb = mats[0]['maps'].get('BaseColorMap')
            def decode4(name):
                t = decode(name)
                if t and name == alb and t.get('source'):
                    t = dict(t, source=(1024, 1024) + tuple(t['source'][2:]))
                return t
            return bake_texture(mats, meshes, decode4, target, log)
        return bake_texture(mats, meshes, decode, target, log)
    skinbake.bake_model = bake_model4
    skinbake.bake_texture = bake_texture4


# ---- Sword models drawn mostly by their sphere map (final-4: Meltan, Melmetal) ----
# Their liquid-metal body has a near-black colour texture (Meltan's body 62,57,54) and takes its silver from the
# material's sphere map (SphereMapEnable, SphereMapTex: sphere_0891b_env is a bright dome), which the port does not
# draw: in game both came out charcoal where Sword's own picture is silver. The reflection is painted into the colour
# texture instead, as seen from straight ahead: each texel takes the sphere map where its normal points (x right, y up),
# added to its colour as the shader adds it. Only for the models and materials listed (every other Sword look is as
# it was reviewed); the eyes keep their sheet. Off with FIXES4_SPHERE=off.
SPHERE = {'pm0891_00_00': ('BodyEnv01', 'BodyEnv00', 'BodyEnvVco'),
          'pm0892_00_00': ('BodyBEnv', 'BodyCVcoEnv00', 'BodyCVcoEnv01')}
SPHERE_REACH = 0.85   # (how far out on the sphere map a normal at right angles to the view reaches: 1 = its dark rim)


def _wrapi(x, n, mode):
    if mode in (1, 3):
        return 0 if x < 0 else n - 1 if x >= n else x
    if mode == 2:
        m = x % (2 * n)
        return 2 * n - 1 - m if m >= n else m
    return x % n


def sword_sphere(model, names, log=None):
    """on the model as sword.load gives it (V still counted from the bottom: 1 - v is the row)"""
    import math
    by_tex = {}
    for me in model['meshes']:
        if me['material'] in names and me.get('uv0') and me.get('normals'):
            by_tex.setdefault(model['materials'][me['material']]['maps'].get('Col0Tex'), []).append(me)
    for key, meshes in by_tex.items():
        tex = model['texture_data'].get(key)
        if not tex:
            continue
        W, H = tex['width'], tex['height']
        acc = [0.0] * (W * H * 3); cnt = [0] * (W * H)
        for me in meshes:
            mat = model['materials'][me['material']]
            sph = model['texture_data'].get(mat['maps'].get('SphereMapTex'))
            if not sph or not mat['switches'].get('SphereMapEnable'):
                continue
            sw, sh, sp = sph['width'], sph['height'], sph['rgba']
            v = mat['values']
            su, sv = v.get('ColorUVScaleU', 1.0) or 1.0, v.get('ColorUVScaleV', 1.0) or 1.0
            tu, tv = v.get('ColorUVTranslateU', 0.0) or 0.0, v.get('ColorUVTranslateV', 0.0) or 0.0
            ws, wt = mat['wraps'].get('Col0Tex', (0, 0))
            col = mat['colours'].get('SphereMapColor', (1.0, 1.0, 1.0, 0.0))
            k = v.get('SphereMapColorVal', 1.0) or 1.0
            UV, N = me['uv0'], me['normals']
            for tri in me['triangles']:
                px = [(UV[i][0] * su + tu) * W for i in tri]
                py = [((1.0 - UV[i][1]) * sv + tv) * H for i in tri]
                area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])
                if abs(area) < 1e-9 or max(px) - min(px) > 4 * W or max(py) - min(py) > 4 * H:
                    continue
                n0, n1, n2 = N[tri[0]], N[tri[1]], N[tri[2]]
                for y in range(int(math.floor(min(py))), int(math.ceil(max(py))) + 1):
                    cy = y + 0.5
                    for x in range(int(math.floor(min(px))), int(math.ceil(max(px))) + 1):
                        cx = x + 0.5
                        b0 = ((px[1] - cx) * (py[2] - cy) - (px[2] - cx) * (py[1] - cy)) / area
                        b1 = ((px[2] - cx) * (py[0] - cy) - (px[0] - cx) * (py[2] - cy)) / area
                        b2 = 1.0 - b0 - b1
                        if b0 < -0.25 or b1 < -0.25 or b2 < -0.25:   # (a margin past each edge, so no seam is left dark)
                            continue
                        nx = b0 * n0[0] + b1 * n1[0] + b2 * n2[0]; ny = b0 * n0[1] + b1 * n1[1] + b2 * n2[1]
                        nz = b0 * n0[2] + b1 * n1[2] + b2 * n2[2]
                        ln = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
                        fx = min(sw - 1.001, max(0.0, (0.5 + 0.5 * SPHERE_REACH * nx / ln) * sw - 0.5))
                        fy = min(sh - 1.001, max(0.0, (0.5 - 0.5 * SPHERE_REACH * ny / ln) * sh - 0.5))
                        x0, y0 = int(fx), int(fy); ax, ay = fx - x0, fy - y0
                        i00 = (y0 * sw + x0) * 4; i10 = i00 + 4; i01 = i00 + sw * 4; i11 = i01 + 4
                        j = _wrapi(y, H, wt) * W + _wrapi(x, W, ws)
                        inside = b0 >= -0.02 and b1 >= -0.02 and b2 >= -0.02
                        if not inside and cnt[j] > 0:
                            continue   # (the margin only fills texels no triangle covers)
                        if inside and cnt[j] < 0:
                            cnt[j] = 0; acc[j * 3] = acc[j * 3 + 1] = acc[j * 3 + 2] = 0.0
                        for q in range(3):
                            s = (sp[i00 + q] * (1 - ax) + sp[i10 + q] * ax) * (1 - ay) + (sp[i01 + q] * (1 - ax) + sp[i11 + q] * ax) * ay
                            acc[j * 3 + q] += s * col[q] * k
                        cnt[j] += 1 if inside else -1
        out = bytearray(tex['rgba'])
        lit = 0
        for j in range(W * H):
            c = abs(cnt[j])
            if not c:
                continue
            lit += 1
            for q in range(3):
                out[j * 4 + q] = min(255, int(out[j * 4 + q] + acc[j * 3 + q] / c + 0.5))
        model['texture_data'][key] = dict(tex, rgba=bytes(out))
        if log: log('  %s: the sphere map painted in over %d of %d texels (%s)' % (key, lit, W * H, ', '.join(sorted(names))))
    return model


# ---- final-4b: Melmetal's hexagonal nuts (material BodyAVco) ----
# Their colour texture is near black (mean 62, 57, 54) and the material has no sphere map: Sword's grey on them is its
# specular and rim light (SpecularColor 0.471, 0.514, 0.515; RimColor 0.437, 0.422, 0.389), which the port does not
# draw, so they came out charcoal where Sword's own picture has them a mid grey (lit 137, 146, 148; shaded 80, 90, 104).
# The material's SpecularColor is added to its colour texture at LIFT's share: 0.66 brings the texture to about
# 141, 144, 141, the lit grey of the picture; the port's own shading darkens the far side. Texels with a colour of
# their own (max - min over 40: the texture's red patch) are left as they are. Off with FIXES4_LIFT=off.
LIFT = {'pm0892_00_00': {'BodyAVco': 0.66}}


def sword_lift(model, shares, log=None):
    done = set()
    for name, k in shares.items():
        mat = model['materials'].get(name)
        if not mat:
            continue
        key = mat['maps'].get('Col0Tex'); tex = model['texture_data'].get(key)
        if not tex or key in done:
            continue
        done.add(key)
        sc = mat['colours'].get('SpecularColor', (1.0, 1.0, 1.0, 0.0))
        add = [int(255 * sc[q] * k + 0.5) for q in range(3)]
        out = bytearray(tex['rgba']); n = 0
        for j in range(0, len(out), 4):
            r, g, b = out[j], out[j + 1], out[j + 2]
            if max(r, g, b) - min(r, g, b) > 40:
                continue
            out[j] = min(255, r + add[0]); out[j + 1] = min(255, g + add[1]); out[j + 2] = min(255, b + add[2]); n += 1
        model['texture_data'][key] = dict(tex, rgba=bytes(out))
        if log: log('  %s: %s lifted by %s on %d of %d texels' % (key, name, add, n, len(out) // 4))
    return model


def install_sword():
    """wraps sword.load (after final4_build._sword_hidden, before skinbake's own wrap)"""
    if os.environ.get('FIXES4_SPHERE') == 'off':
        return
    import sword
    if getattr(sword, '_fixes4_sphere', False):
        return
    sword._fixes4_sphere = True
    orig = sword.load
    def load(pak_path, model_id, max_texture=256, shiny=False):
        model = orig(pak_path, model_id, max_texture, shiny)
        if model_id in SPHERE:
            sword_sphere(model, set(SPHERE[model_id]), print)
        if model_id in LIFT and os.environ.get('FIXES4_LIFT') != 'off':
            sword_lift(model, LIFT[model_id], print)
        return model
    sword.load = load
