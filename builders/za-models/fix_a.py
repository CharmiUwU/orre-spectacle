"""megafix.py: CONV-A's per-look fixes for the Z-A update Megas, keyed by what the review found differs from the real
form. install() is called in each worker after legs_fix, before final4's hooks (it patches skinbake's module functions,
which bake_model looks up at call time).

1. Z-A's 'InsideEmissionParallax' shader (Mega Heatran's 'magma' body: the red arms and legs, the dark belly) was
   baked as its layer colours only: no tool here reads it, so the lava that glows through the body in the game (HOME:
   the orange-yellow spots on the shoulders, the yellow-orange bands round the feet, the yellow lines across the dark
   belly) came out plain red and dark red. What the material holds:
     ParallaxMap ............................ (magma_01_msk, grey, in UV0) where the inside glow shows and how much:
                                              white bands at the feet, the belly's thin seam strips, soft grey spots
                                              on the shoulders, black elsewhere
     InsideEmissionParallaxIntensityMap ..... (magma_00_msk, colour, 1024 px) the glowing lava itself, orange with
                                              yellow, in a 4 x 4 lattice of the same cell, read through UV1 (the second
                                              UV set lies in one lattice cell)
     InsideEmissionParallaxHeight 0, Intensity 1.0
   Baked here as glow: per texel of UV0, the shaded colour taken towards lava(UV1) by mask(UV0) (EnableLerpBaseColor-
   Emission; unshaded, as skinbake adds its other glow): the lava map's black is no glow (its UV1 layout puts the back
   in the black, and Heatran's back stays red), its dark rims partial cover of its colour (taken against its
   commonest, ground colour, the orange), the bake made at the lava's 1024 px (the material's albedo and layer mask are 32 and 128 px, so
   'auto' size had made it 128). The view-dependent parallax is left out (its height is 0 at rest).
   Settings: MEGAFIX_IEP=off (leave out), MEGAFIX_IEP_MODE lerp|add, MEGAFIX_IEP_LATTICE 1|4 (UV1 x 1 or x 4),
   MEGAFIX_IEP_GAIN (1.0), MEGAFIX_IEP_SIZE (1024).
2. skinbake._lit_glow bakes every emission layer the battle idle animates at SKIN_GLOW (0.8), meant for a glow the game
   pulses (Coalossal's coal). Mega Raichu X's and Y's idles animate their cheeks' emission: a grey-white spark colour
   (0.708 / 0.871 grey; shiny 0.708, 0.631, 0.571) that flashes over the red (X) / yellow (Y) cheek. Baked at 0.8 it
   turned the red cheeks pink (X normal, Y shiny) and the yellow ones pale; HOME and Z-A's own icons show the cheeks at
   rest, red and yellow. So an animated layer whose emission colour is achromatic (a flash, as an eye's) is left at its
   rest value; coloured ones (Raichu X's tail: orange and yellow, its own colours) still glow.
   MEGAFIX_FLASH=keep bakes them as before.
3. Z-A's eyes are 'IkCharacter' materials with EnableEyeOptions (not an 'Eye' shader), so skinbake's eye branch, which
   adds the eye's shine from its HighlightMaskMap, never ran for them: the eyes came out without the white catchlight
   dot that HOME and Z-A's icons show (Mega Raichu X's red eyes, flat). Added here as skinbake does for its eyes:
   towards white by the mask's red, where EnableHighlight is True. MEGAFIX_HIGHLIGHT=off leaves it out.
4. Z-A's bodies keep their colour maps as mirrored halves (UVScaleOffset 2, 1: a 512 x 1024 albedo and layer mask) but
   their normal map AND occlusion map whole (square, both sides: UVScaleOffsetNormal 1, 1). skinbake samples the
   normal map through its own transform (flag 128) but the occlusion map at the albedo's texel, so the occlusion of
   the wrong place was multiplied in: ghost shapes of the face, ears and arms across the body (Mega Raichu Y's belly:
   grey blocks; seen at full size in the overlay's render, not in HOME). Here the occlusion map is first laid out in
   the albedo's space: for each albedo texel a triangle covers, the occlusion at that point of the mesh through the
   normal transform (texels several triangles share - the mirrored halves - take their average; texels no triangle
   covers stay white), and skinbake is given that map. MEGAFIX_AO=off leaves it as it was."""
import os

FIXES = {'InsideEmissionParallax': 'inside glow baked from ParallaxMap x InsideEmissionParallaxIntensityMap (UV1)',
         'flash': 'an idle-animated achromatic emission layer is left at rest (0)',
         'highlight': "Z-A eyes (IkCharacter + EnableEyeOptions) get their HighlightMaskMap's shine",
         'ao_space': 'the occlusion map sampled through UVScaleOffsetNormal, laid out in the albedo space'}
LOG = []


def _sample(t, u, v):
    """nearest texel of a decoded map at texture coords (u, v) (wrapped), RGBA tuple"""
    w, h = t['width'], t['height']
    x = int((u % 1.0) * w) % w
    y = int((v % 1.0) * h) % h
    i = (y * w + x) * 4
    p = t['rgba']
    return p[i], p[i + 1], p[i + 2], p[i + 3]


def _fill_colour(t):
    """the lava's own ground colour: the commonest colour (in steps of 8) among its non-black texels"""
    import collections
    p = t['rgba']; c = collections.Counter()
    for i in range(0, len(p), 4 * 7):
        if p[i] + p[i + 1] + p[i + 2] > 48:
            c[(p[i] // 8, p[i + 1] // 8, p[i + 2] // 8)] += 1
    (r, g, b), _n = c.most_common(1)[0]
    return (r * 8 + 4, g * 8 + 4, b * 8 + 4)


def _bilinear(t, u, v):
    w, h = t['width'], t['height']
    fx = (u % 1.0) * w - 0.5
    fy = (v % 1.0) * h - 0.5
    x0, y0 = int(fx // 1), int(fy // 1)
    ax, ay = fx - x0, fy - y0
    p = t['rgba']
    out = [0.0, 0.0, 0.0, 0.0]
    for dx, dy, wt in ((0, 0, (1 - ax) * (1 - ay)), (1, 0, ax * (1 - ay)), (0, 1, (1 - ax) * ay), (1, 1, ax * ay)):
        i = (((y0 + dy) % h) * w + ((x0 + dx) % w)) * 4
        px = p[i:i + 4]
        for q in range(4):
            out[q] += px[q] * wt
    return out


def inside_glow(meshes, mask, lava, N, lattice=1, ground=236.0):
    """(N x N RGB floats 0..1 as a flat list of 3-lists or None per texel) the inside glow in UV0 texture space"""
    glow = [None] * (N * N)
    for m in meshes:
        U0, U1 = m.get('uv0') or [], m.get('uv1') or []
        if not U0 or not U1:
            continue
        for a, b, c in m['triangles']:
            p0, p1, p2 = U0[a], U0[b], U0[c]
            ou = min(p0[0], p1[0], p2[0]) // 1.0
            ov = min(p0[1], p1[1], p2[1]) // 1.0
            P = [((q[0] - ou) * N, (q[1] - ov) * N) for q in (p0, p1, p2)]
            Q = [U1[a], U1[b], U1[c]]
            (x0, y0), (x1, y1), (x2, y2) = P
            den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(den) < 1e-12:
                continue
            xmin, xmax = int(max(0, min(x0, x1, x2) - 1)), int(min(N - 1, max(x0, x1, x2) + 1))
            ymin, ymax = int(max(0, min(y0, y1, y2) - 1)), int(min(N - 1, max(y0, y1, y2) + 1))
            for py in range(ymin, ymax + 1):
                cy = py + 0.5
                for px in range(xmin, xmax + 1):
                    cx = px + 0.5
                    l0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den
                    l1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den
                    l2 = 1.0 - l0 - l1
                    if l0 < -0.01 or l1 < -0.01 or l2 < -0.01:
                        continue
                    i = py * N + px
                    if glow[i] is not None:
                        continue
                    u0 = (cx / N) + ou
                    v0 = (cy / N) + ov
                    k = _bilinear(mask, u0, v0)[0] / 255.0
                    if k <= 0.004:
                        glow[i] = (0.0, 0.0, 0.0, 0.0)
                        continue
                    u1 = l0 * Q[0][0] + l1 * Q[1][0] + l2 * Q[2][0]
                    v1 = l0 * Q[0][1] + l1 * Q[1][1] + l2 * Q[2][1]
                    r, g, bb, _a = _bilinear(lava, u1 * lattice, v1 * lattice)
                    # (black is no glow (the lava's back half is black: Heatran's back stays red); the dark rims
                    # where black meets the lava are partial cover of the lava's colour, not a darker lava)
                    cov = min(1.0, max(r, g, bb) / ground)
                    if cov <= 0.02:
                        glow[i] = (0.0, 0.0, 0.0, 0.0)
                        continue
                    w = k * cov
                    glow[i] = (w * min(255.0, r / cov) / 255.0, w * min(255.0, g / cov) / 255.0,
                               w * min(255.0, bb / cov) / 255.0, w)
    # (two texels of padding round each island, so the texture filter doesn't pull the base colour in at the seams)
    for _ in range(2):
        add = {}
        for i, g in enumerate(glow):
            if g is not None:
                continue
            y, x = divmod(i, N)
            for j in ((y * N + x - 1) if x > 0 else -1, (y * N + x + 1) if x < N - 1 else -1,
                      ((y - 1) * N + x) if y > 0 else -1, ((y + 1) * N + x) if y < N - 1 else -1):
                if j >= 0 and glow[j] is not None:
                    add[i] = glow[j]
                    break
        for i, g in add.items():
            glow[i] = g
    return glow


def _resample(tex, N):
    """a baked texture (dict width/height/rgba) to N x N, nearest (only used when the bake came out another size)"""
    w, h, p = tex['width'], tex['height'], tex['rgba']
    if (w, h) == (N, N):
        return bytearray(p)
    out = bytearray(N * N * 4)
    for y in range(N):
        sy = y * h // N
        for x in range(N):
            sx = x * w // N
            i, j = (y * N + x) * 4, (sy * w + sx) * 4
            out[i:i + 4] = p[j:j + 4]
    return out


def _wrapi(x, n, mode):
    if mode == 1:
        return 0 if x < 0 else n - 1 if x >= n else x
    if mode == 2:
        m = x % (2 * n)
        return 2 * n - 1 - m if m >= n else m
    return x % n


def ao_in_albedo_space(meshes, ao, uvt, nuvt, W, H, wrap):
    """the occlusion map (sampled through nuvt at the mesh's UV) laid out as the albedo (uvt): W x H RGBA bytes"""
    acc = [0.0] * (W * H); cnt = [0] * (W * H)
    aw, ah, ap = ao['width'], ao['height'], ao['rgba']
    def aos(u, v):
        x = (u % 1.0) * aw - 0.5; y = (v % 1.0) * ah - 0.5
        x0, y0 = int(x // 1), int(y // 1); fx, fy = x - x0, y - y0
        s = 0.0
        for dx, dy, w in ((0, 0, (1 - fx) * (1 - fy)), (1, 0, fx * (1 - fy)), (0, 1, (1 - fx) * fy), (1, 1, fx * fy)):
            s += w * ap[(((y0 + dy) % ah) * aw + ((x0 + dx) % aw)) * 4]
        return s
    for m in meshes:
        U = m.get('uv0') or []
        if not U:
            continue
        for a, b, c in m['triangles']:
            q = (U[a], U[b], U[c])
            px = [(t[0] * uvt[0] + uvt[2]) * W for t in q]
            py = [(t[1] * uvt[1] + uvt[3]) * H for t in q]
            minx, maxx, miny, maxy = min(px), max(px), min(py), max(py)
            if maxx - minx > 4 * W or maxy - miny > 4 * H:
                continue
            area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])
            if abs(area) < 1e-9:
                continue
            for y in range(int(miny // 1), int(-(-maxy // 1)) + 1):
                cy = y + 0.5
                for x in range(int(minx // 1), int(-(-maxx // 1)) + 1):
                    cx = x + 0.5
                    b0 = ((px[1] - cx) * (py[2] - cy) - (px[2] - cx) * (py[1] - cy)) / area
                    b1 = ((px[2] - cx) * (py[0] - cy) - (px[0] - cx) * (py[2] - cy)) / area
                    b2 = 1 - b0 - b1
                    if b0 < -0.02 or b1 < -0.02 or b2 < -0.02:
                        continue
                    mu = b0 * q[0][0] + b1 * q[1][0] + b2 * q[2][0]
                    mv = b0 * q[0][1] + b1 * q[1][1] + b2 * q[2][1]
                    i = _wrapi(y, H, wrap[1]) * W + _wrapi(x, W, wrap[0])
                    acc[i] += aos(mu * nuvt[0] + nuvt[2], mv * nuvt[1] + nuvt[3]); cnt[i] += 1
    out = bytearray(W * H * 4)
    for i in range(W * H):
        v = int(acc[i] / cnt[i] + 0.5) if cnt[i] else 255
        out[i * 4:i * 4 + 4] = bytes((v, v, v, 255))
    return {'width': W, 'height': H, 'rgba': bytes(out), 'source': ao.get('source')}


def _achromatic(c):
    hi, lo = max(c[:3]), min(c[:3])
    return hi > 0 and (hi - lo) < 0.25 * hi


def install_flash():
    if os.environ.get('MEGAFIX_FLASH') == 'keep':
        return
    import skinbake
    if getattr(skinbake, '_megafix_flash', False):
        return
    skinbake._megafix_flash = True

    def _lit_glow(m, names, log=None):
        if not names or m['name'] not in names or 'eye' in m['name'].lower():
            return
        for k in range(1, 6):
            key = 'EmissionIntensityLayer%d' % k
            c = m['vec4'].get('EmissionColorLayer%d' % k)
            if key in names and not m['floats'].get(key) and c and tuple(round(x, 2) for x in c[:3]) != (1.0, 1.0, 1.0):
                if _achromatic(c):
                    msg = '  %s: layer %d animated by the idle with a grey flash %s: left at rest' % (
                        m['name'], k, tuple(round(x, 3) for x in c[:3]))
                    LOG.append(msg)
                    if log: log(msg)
                    continue
                m['floats'][key] = skinbake.GLOW
                if log: log('  %s: layer %d glows (animated by the idle; baked at %.1f)' % (m['name'], k, skinbake.GLOW))
        if 'EmissionIntensity' in names and not m['floats'].get('EmissionIntensity'):
            c = m['vec4'].get('EmissionColor')
            if c and tuple(round(x, 2) for x in c[:3]) != (1.0, 1.0, 1.0) and not _achromatic(c):
                m['floats']['EmissionIntensity'] = skinbake.GLOW

    skinbake._lit_glow = _lit_glow


def install():
    install_flash()
    import skinbake, trinity
    if getattr(skinbake, '_megafix_iep', False):
        return
    skinbake._megafix_iep = True
    orig = skinbake.bake_texture

    def bake_texture(mats, meshes, decode, target, log=None):
        m = mats[0]
        uv0 = m['vec4'].get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
        nuv = m['vec4'].get('UVScaleOffsetNormal')
        ao_name = m['maps'].get('AOMap') or m['maps'].get('OcclusionMap')
        if (os.environ.get('MEGAFIX_AO') != 'off' and nuv and ao_name and m['shader'] and m['shader'][0][0] == 'IkCharacter'
                and tuple(round(x, 4) for x in nuv[:4]) != tuple(round(x, 4) for x in uv0[:4])):
            ao = decode(ao_name)
            alb = decode(m['maps'].get('BaseColorMap'))
            if ao and alb and min(ao['rgba'][0::4]) < 250:
                W, H = alb['width'], alb['height']
                while max(W, H) < 1024 and max(W, H) < max(ao['width'], ao['height']) * 2:
                    W, H = W * 2, H * 2
                ws, wt = m.get('_wrap', (0, 0))
                wrap = ({0: 0, 1: 1, 2: 2, 3: 1}.get(ws, 0), {0: 0, 1: 1, 2: 2, 3: 1}.get(wt, 0))
                uvt = (uv0[0] or 1.0, uv0[1] or 1.0, uv0[2], uv0[3])
                nt = (nuv[0] or 1.0, nuv[1] or 1.0, nuv[2], nuv[3])
                ao2 = ao_in_albedo_space(meshes, ao, uvt, nt, W, H, wrap)
                inner = decode
                def decode(name, _ao2=ao2, _n=ao_name, _inner=inner):
                    return _ao2 if name == _n else _inner(name)
                msg = '  %s: occlusion %s laid out in the albedo space (%dx%d, UV %s -> normal UV %s)' % (
                    m['name'], ao_name, W, H, tuple(uvt), tuple(nt))
                LOG.append(msg)
                if log: log(msg)
        tex = _bake_iep(mats, meshes, decode, target, log)
        params = dict(sum((list(p.items()) for _, p in m['shader']), []))
        hl_name = m['maps'].get('HighlightMaskMap')
        if (os.environ.get('MEGAFIX_HIGHLIGHT') != 'off' and params.get('EnableEyeOptions') == 'True'
                and params.get('EnableHighlight') == 'True' and hl_name and not skinbake.is_eye(m['shader'][0][0])):
            hl = decode(hl_name)
            if hl and max(hl['rgba'][0::4]) >= 8:
                ow, oh = tex['width'], tex['height']
                px = bytearray(tex['rgba']); hw, hh = hl['width'], hl['height']
                for y in range(oh):
                    row = (y * hh // oh) * hw
                    for x in range(ow):
                        a = hl['rgba'][(row + x * hw // ow) * 4]
                        if a:
                            i = (y * ow + x) * 4
                            for q in range(3):
                                px[i + q] += (255 - px[i + q]) * a // 255
                tex = dict(tex, rgba=bytes(px))
                msg = '  %s: eye shine from %s added' % (m['name'], hl_name)
                LOG.append(msg)
                if log: log(msg)
        return tex

    def _bake_iep(mats, meshes, decode, target, log=None):
        m = mats[0]
        shader = m['shader'][0][0] if m['shader'] else ''
        maps = m['maps']
        lava_name, mask_name = maps.get('InsideEmissionParallaxIntensityMap'), maps.get('ParallaxMap')
        lava = decode(lava_name) if shader == 'InsideEmissionParallax' and lava_name else None
        mask = decode(mask_name) if lava and mask_name else None
        if (os.environ.get('MEGAFIX_IEP') == 'off' or not lava or not mask or max(lava['rgba'][0::4]) < 8
                or max(mask['rgba'][0::4]) < 8):
            return orig(mats, meshes, decode, target, log)
        N = int(os.environ.get('MEGAFIX_IEP_SIZE', '1024'))
        old = os.environ.get('SKIN_SIZE')
        os.environ['SKIN_SIZE'] = str(N)
        try:
            tex = orig(mats, meshes, decode, N, log)
        finally:
            if old is None:
                os.environ.pop('SKIN_SIZE', None)
            else:
                os.environ['SKIN_SIZE'] = old
        lattice = float(os.environ.get('MEGAFIX_IEP_LATTICE', '1'))
        gain = float(os.environ.get('MEGAFIX_IEP_GAIN', '1.0')) * (m['floats'].get('InsideEmissionParallaxIntensity', 1.0) or 1.0)
        mode = os.environ.get('MEGAFIX_IEP_MODE', 'lerp')
        fill = _fill_colour(lava)
        glow = inside_glow(meshes, mask, lava, N, lattice, float(max(fill)))
        px = _resample(tex, N)
        lit = 0
        for i, g in enumerate(glow):
            if not g or g[0] + g[1] + g[2] <= 0:
                continue
            lit += 1
            j = i * 4
            for q in range(3):
                base = trinity.TO_LIN[px[j + q]]
                e = trinity.TO_LIN[min(255, int(g[q] / max(g[3], 1e-6) * 255 + 0.5))] if mode == 'lerp' else None
                if mode == 'lerp':
                    lin = base + (e - base) * min(1.0, g[3] * gain)
                else:
                    lin = base + trinity.TO_LIN[min(255, int(g[q] * 255 + 0.5))] * gain
                px[j + q] = trinity.to_srgb(min(1.0, lin))
        tex = dict(tex, width=N, height=N, rgba=bytes(px))
        msg = '  %s: inside glow (%s) baked: %s x %s via UV1%s, %d texels lit, %s, its ground colour %s, %dx%d' % (
            m['name'], shader, mask_name, lava_name, ' x %g' % lattice if lattice != 1 else '', lit, mode, fill, N, N)
        LOG.append(msg)
        if log:
            log(msg)
        return tex

    skinbake.bake_texture = bake_texture


# ---- 5. HUD face framing per look (revision 2: the coordinator's review of the HP-box faces) -------------------------
# portrait.render (the converter's body/face pictures) frames the face on the eyes from YAW 28 deg. Per model id:
#   'yaw'   the camera's turn in degrees for the face (the box picture keeps the standard view),
#   'wide'  the face window this many times wider about the same eye point,
#   'dx'    the window moved across by this share of its side (+ = towards the picture's right),
#   'eye_y' where the eyes sit, as a share of the side up from the window's bottom (standard 0.6).
# MEGAFIX_FACE=off leaves them out; MEGAFIX_FACE_PROBE=DIR writes trial faces for MEGAFIX_FACE_PROBE_SET instead.
CURRENT = ['']
FACE_VIEW = {}


def _face_render(portrait, orig, parts, has_head, view):
    import math
    saved = (portrait._CY, portrait._SY)
    try:
        if 'yaw' in view:
            y = math.radians(view['yaw'])
            portrait._CY, portrait._SY = math.cos(y), math.sin(y)
        f, dx, eyey = view.get('wide', 1.0), view.get('dx', 0.0), view.get('eye_y', 0.6)
        if f == 1.0 and not dx and eyey == 0.6:
            face = orig(parts, has_head, None)[1]
        else:
            cache = {}
            orig(parts, has_head, cache)
            x, y0, side = cache['face_window']
            cx, ey = x + side / 2, y0 + side * 0.6
            s2 = side * f
            cache['face_window'] = (cx - s2 / 2 + dx * s2, ey - s2 * eyey, s2)
            face = orig(parts, has_head, cache)[1]
    finally:
        portrait._CY, portrait._SY = saved
    body = orig(parts, has_head, None)[0] if 'yaw' in view else None
    return body, face


def install_pictures():
    if os.environ.get('MEGAFIX_FACE') == 'off':
        return
    import switch2pkx  # noqa: F401  (puts the converter, and its portrait module, on the path)
    import portrait
    if getattr(portrait, '_megafix_face', False):
        return
    portrait._megafix_face = True
    orig = portrait.render
    probe = os.environ.get('MEGAFIX_FACE_PROBE')
    count = {}

    def render(parts, has_head=True, layout_cache=None):
        mid = CURRENT[0]
        if probe:
            import json
            n = count[mid] = count.get(mid, 0) + 1
            for tag, view in json.loads(os.environ.get('MEGAFIX_FACE_PROBE_SET', '{}')).get(mid, {}).items():
                body, face = _face_render(portrait, orig, parts, has_head, view)
                for k, png in (('face', face),):
                    if png:
                        open(os.path.join(probe, '%s-%d-%s-%s.png' % (mid, n, tag, k)), 'wb').write(png)
        view = FACE_VIEW.get(mid)
        if view and layout_cache is None:
            LOG.append('  %s HUD face: %s (box picture as before)' % (mid, ', '.join('%s %s' % kv for kv in sorted(view.items()))))
            body, face = _face_render(portrait, orig, parts, has_head, view)
            if body is None:
                body = orig(parts, has_head, None)[0]   # (the same picture as without the override)
            return body, face
        return orig(parts, has_head, layout_cache)
    portrait.render = render
