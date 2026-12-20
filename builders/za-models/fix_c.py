"""cfix.py (megas2 CONV-C): per-look fixes for rows 17-23, on top of final-4's and skinbake's.

Tatsugiri's Mega (pm1056_51_00) is ONE model for the three Megas (catalogue forms 3, 4, 5 of Tatsugiri all name it, with
the same TRMMT): three Tatsugiri, each its own mesh shape, bone tree (root_waist_a/b/c under waist), eyes, material and
roe crown, on a shared dish with two rows of spikes (efe_mesh_shape, material body_e; spike bones left_feeler_* at
x = +12 cm, right_feeler_* at x = -11 cm):
  body_a_mesh_shape  material body_a  yellow     (0.94, 0.69, 0.02) = Stretchy   roe crown ikura_a (bones feeler_c/d/e)
  body_b_mesh_shape  material body_b  pink-red   (0.91, 0.10, 0.21) = Droopy     roe crown ikura_b (feeler_g/h/i)
  body_c_mesh_shape  materials body_c + body_d orange (1.0, 0.36, 0.17) = Curly  roe crown ikura_c (feeler_k/m/n)
In the files all three bodies sit at the SAME place (the rest skeleton puts root_waist_a/b/c at the waist; no motion has
a track for them) and the battle idle hides the three roe crowns; the game places them by form, which no file read here
says how. Seen in the game's own renders (serebii 978-m/-md/-ms) and Bulbapedia's description: the form that Mega
Evolved sits in the middle wearing the roe crown, the other two beside it beyond the spike rows, in the cyclic order
Stretchy | Curly | Droopy | Stretchy | Curly: Curly form = Stretchy on its right (-x), Droopy on its left (+x); Droopy
form = Curly right, Stretchy left; Stretchy form = Droopy right, Curly left. Done here per look: the two side bodies
(bones + bind-pose vertices together, so every motion moves them alike) moved to x = -/+SIDE_X, z = +/-SIDE_Z (the right
row of spikes sits ~11 cm further forward than the left, so the right copy forward, the left one back), the middle
body's roe crown shown, the other two crowns left hidden. TATSU_ONE=1: only the middle body (the first try).

Baxcalibur's Mega (pm1055_51_00): its ice (body_b_00/01/02, Z-A's crystal shader FresnelEffect) has an albedo already
painted in the ice's own colours (pale blue-grey with the purple spikes), not the plain white the crystal rule
(trinity/skinbake: albedo x BaseColorLayer1, for Mega Diancie's white diamonds) was made for: multiplied again by its
BaseColorLayer1 (0.43, 0.6, 0.6) the ice came out a dull dark grey, where Pokemon HOME shows it pale icy blue. Its
BaseColorLayer1 is read as white (vec4_override, both material sets), so the albedo is kept as painted.

Glimmora's Mega (pm1071_51_00): the petal bulbs' layers are metallic (MetallicLayer3 0.75, 4 0.5); skinbake bakes a
metal layer's reflection of a neutral probe into the texture (SKIN_METAL_ENV, made for Mega Skarmory's gold), which gave
the deep-blue bulbs fixed grey-lavender patches that HOME's bulbs do not have (smooth deep blue, lighter at the round
end). Baked with SKIN_METAL_ENV=0 for this model only.

Tatsugiri's HUD face (portrait.render, the converter's face.png): all six eye meshes are eyes to it and its 'head' is
the first bone named like one (head_a = Stretchy), so every Tatsugiri Mega's face showed Stretchy's. For these looks
only the middle body's eyes (the eye parts nearest x = 0, where cfix leaves the middle body) count as eyes and no
vertex counts as head, so the face is framed on the eyes of the form that Mega Evolved.


Revision 2 (coordinator review):
Baxcalibur's ice was baked from its painted albedo alone (fresnel_00_alb, tiled 2x1: pale grey-blue with darker
crystal patches, mean sRGB 166,183,192; fresnel_01_alb on the belly, 188,208,214): shaded, the patches read as mottled
grey stone in the game and the overlay. Z-A draws this crystal (FresnelEffect, Metallic 1, LocalSpecularProbeIntensity 3)
mostly by a reflection of its probe, which a metal tints by its base colour, i.e. albedo x BaseColor (0.434, 0.597,
0.597) x a bright probe; the probe is BC6H and not decodable here. BAX_ICE (both shared ice textures): in linear light the
ice's patches are pulled to its mean (BAX_ICE_DETAIL 0.45 of their contrast kept), then x BaseColor x BAX_ICE_GAIN
(2.3, the reflection folded in) x BAX_ICE_TINT (0.95, 1.0, 1.12: a sky-lit probe) + BAX_ICE_LIFT (0.14, on the ice only), fitted to HOME's sampled colours (belly
225,250,251, knee 190,225,235, spikes 134,135,196); the purple spikes painted in the albedo (picked by hue) keep their
detail and take the same gain, which turns them from saturated violet into HOME's lavender-blue. AO and facet normals
are baked as before.

Glimmora's spike (body_a_02, IkCharacterTransparent, BlendPreMultiAlpha, Thin refraction; layer 1 = the whole spike,
dark teal (0.109, 0.25, 0.332), MetallicLayer1 0.5): Z-A shows it as pale silver glass by its probe reflection and its
refraction. GLI_SPIKE_FOLD: layer 1's colour = (1 - M) x colour + M x GLI_PROBE (M = MetallicLayer1, GLI_PROBE the
probe's assumed average, a sky-lit (0.88, 0.88, 1.0): its BC6H cube is not decodable here, so fitted to HOME's spike), and the material is drawn see-through
(translucent, alpha GLI_SPIKE_ALPHA 0.4, inside the 0.35-0.85 the converter's glass rule allows), so the red eyes
inside it show, as in HOME. The spike is two meshes on the same triangles (head_a opaque, body_a_00 layer 1, the same
dark teal; head_b this shell) with the eyes between them: the inner one takes the same folded colour. The eyes (layer
1 over the whole eye, black base, red emission (1, 0.026, 0.041) x 9) are baked as that red; the eye bake's glow rule
had made them salmon pink."""
import os

CURRENT = ['']
DONE = []
TATSU = 'pm1056_51_00'
BAX = 'pm1055_51_00'
BAX_ICE = ('body_b_00', 'body_b_01', 'body_b_02')
GLIMMORA = 'pm1071_51_00'
FACE_WIDE = {'Glimmora-Mega': 2.6}   # HUD face window scale (env CFIX_FACE_WIDE_<SPECIES>)
REV = int(os.environ.get('CFIX_REV', '3'))          # 1, 2 = the earlier deliveries (for BEFORE pictures)
BAX_ICE_GAIN = float(os.environ.get('BAX_ICE_GAIN', '2.3'))
BAX_ICE_LIFT = float(os.environ.get('BAX_ICE_LIFT', '0.14'))
BAX_ICE_TINT = tuple(float(x) for x in os.environ.get('BAX_ICE_TINT', '0.95,1.0,1.12').split(','))
BAX_ICE_DETAIL = float(os.environ.get('BAX_ICE_DETAIL', '0.45'))
GLI_PROBE = tuple(float(x) for x in os.environ.get('GLI_PROBE', '0.88,0.88,1.0').split(','))
GLI_SPIKE_ALPHA = float(os.environ.get('GLI_SPIKE_ALPHA', '0.4'))
GLI_SPIKE = 'body_a_02'
GLI_INNER = 'body_a_00'
GLI_SHELL_SHAPE = 'pm1071_51_00_head_b_mesh_shape'    # the glass shell over the spike (revision 3: not drawn)
GLI_SPIKE_SHAPE = 'pm1071_51_00_head_a_mesh_shape'    # the solid spike under it
GLI_SPIKE_BASE = tuple(float(x) for x in os.environ.get('GLI_SPIKE_BASE', '214,206,224').split(','))   # sRGB at the eyes
GLI_SPIKE_TIP = tuple(float(x) for x in os.environ.get('GLI_SPIKE_TIP', '226,230,240').split(','))     # sRGB at the tip
SIDE_X = float(os.environ.get('CFIX_SIDE_X', '24'))
SIDE_Z = float(os.environ.get('CFIX_SIDE_Z', '8'))
# look -> (middle, right side (-x), left side (+x)) by body letter
TATSU_LAYOUT = {'Tatsugiri-Curly-Mega': ('c', 'a', 'b'),
                'Tatsugiri-Droopy-Mega': ('b', 'c', 'a'),
                'Tatsugiri-Stretchy-Mega': ('a', 'b', 'c')}


def _layout():
    lay = TATSU_LAYOUT.get(CURRENT[0])
    if not lay:
        raise ValueError('Tatsugiri Mega model asked for by an unknown look: %r' % CURRENT[0])
    return lay


def _place(model):
    mid, right, left = _layout()
    bones = model['skeleton']
    names = [b['name'] for b in bones]
    idx = {n: i for i, n in enumerate(names)}
    def under(i, root):
        while i >= 0:
            if i == root:
                return True
            p = bones[i]['parent_index']
            i = p if p != i else -1
        return False
    if os.environ.get('TATSU_ONE') == '1':
        return
    offs = {right: (-SIDE_X, SIDE_Z), left: (SIDE_X, -SIDE_Z)}
    moved = {}
    for letter, (X, Z) in offs.items():
        r = idx['root_waist_' + letter]
        b = bones[r]
        # (waist's rest rotation is 90 degrees about z: a world offset (X, 0, Z) is (0, -X, Z) in its frame)
        assert bones[b['parent_index']]['name'] == 'waist' and abs(bones[b['parent_index']]['rotation'][2] - 1.5708) < 1e-3
        t = b['translation']
        b['translation'] = (t[0], t[1] - X, t[2] + Z)
        sub = {i for i in range(len(bones)) if under(i, r)}
        n = 0
        for me in model['meshes']:
            new = []
            for p, w in zip(me['positions'], me['weights']):
                tot = sum(wt for _bi, wt in w) or 1.0
                f = sum(wt for bi, wt in w if bi in sub) / tot
                if f:
                    n += 1
                    p = (p[0] + X * f, p[1], p[2] + Z * f)
                new.append(p)
            me['positions'] = new
        moved[letter] = n
    DONE.append('tatsugiri %s: middle %s, right(-x) %s, left(+x) %s at x %+.0f/%+.0f z %+.0f/%+.0f cm; vertices moved %s'
                % (CURRENT[0], mid, right, left, -SIDE_X, SIDE_X, SIDE_Z, -SIDE_Z, moved))


def install():
    import trinity
    if getattr(trinity, '_cfix', False):
        return
    trinity._cfix = True
    orig_hidden = trinity.hidden_shapes
    def hidden_shapes(read_anm, model_id):
        out = set(orig_hidden(read_anm, model_id))
        if model_id == TATSU:
            mid, right, left = _layout()
            crown = '%s_ikura_%s_mesh_shape' % (TATSU, mid)
            out.discard(crown)
            if os.environ.get('TATSU_ONE') == '1':
                out |= {'%s_body_%s_mesh_shape' % (TATSU, x) for x in (right, left)}
            DONE.append('tatsugiri: roe crown %s shown' % crown)
        return out
    trinity.hidden_shapes = hidden_shapes
    orig_load = trinity.load
    metal0 = os.environ.get('SKIN_METAL_ENV')
    def load(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, vec4_override=None, colour_variant=None):
        # (the bake runs after this returns, in skinbake's load: the per-model setting stays until the next model)
        if model_id == GLIMMORA:
            os.environ['SKIN_METAL_ENV'] = '0'
            DONE.append('glimmora: SKIN_METAL_ENV=0 (no baked probe reflection on the bulbs)')
        elif metal0 is None:
            os.environ.pop('SKIN_METAL_ENV', None)
        else:
            os.environ['SKIN_METAL_ENV'] = metal0
        if model_id == BAX:
            vec4_override = dict(vec4_override or {})
            for mname in BAX_ICE:
                vec4_override[mname] = dict(vec4_override.get(mname, {}), BaseColorLayer1=(1.0, 1.0, 1.0, 1.0))
            DONE.append('baxcalibur: ice %s kept as painted (BaseColorLayer1 read as white)' % (BAX_ICE,))
        if model_id == GLIMMORA and REV >= 3:
            _hide_shell()
        _bake_hook()
        _see_through_hook()
        _portrait_hook()
        model = orig_load(fs, folder, model_id, max_texture, motion_names, layout, vec4_override, colour_variant)
        if model_id == TATSU:
            _place(model)
        if model_id == BAX and REV >= 2:
            # (the ice textures are tiled on the model (UVScaleOffset 2x1 and 4x4): baked shading in a tiled texture puts
            # the AO and facets of 2 or 16 places of the body into one tile, which then shows everywhere: the blotches.
            # The tiling moves into the albedo (pre-tiled to cover UV 0-1) and the material samples it once)
            for mset in (model['materials_raw'], model.get('rare_materials_raw', {})):
                for mname in BAX_ICE:
                    m = mset.get(mname)
                    if not m:
                        continue
                    so = m['vec4'].get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
                    if tuple(so[:4]) == (1.0, 1.0, 0.0, 0.0):
                        continue
                    ICE_TILE[m['maps'].get('BaseColorMap')] = (int(round(so[0] or 1.0)), int(round(so[1] or 1.0)))
                    m['vec4']['UVScaleOffset'] = (1.0, 1.0, 0.0, 0.0)
                    DONE.append('baxcalibur ice %s: tiling %s moved into its albedo' % (mname, tuple(so[:2])))
        if model_id == GLIMMORA and REV >= 2:
            for mset in (model['materials_raw'], model.get('rare_materials_raw', {})):
                m = mset.get(GLI_SPIKE)
                if not m:
                    continue
                c = m['vec4'].get('BaseColorLayer1')
                mt = m['floats'].get('MetallicLayer1', 0.0) or 0.0
                f = tuple((1 - mt) * c[q] + mt * GLI_PROBE[q] for q in range(3)) + (1.0,)
                m['vec4']['BaseColorLayer1'] = f
                m['floats']['MetallicLayer1'] = 0.0      # (folded: not shaded as metal again)
                DONE.append('glimmora spike: layer 1 %s -> %s (metal %.2f, probe %s folded)' % (
                    tuple(round(x, 3) for x in c[:3]), tuple(round(x, 3) for x in f[:3]), mt, GLI_PROBE))
                # (the spike is two meshes on the same triangles: head_a, opaque, body_a_00's layer 1 (the same dark
                # teal), and head_b, this glass shell, with the eyes between them. Drawn see-through, the shell let the
                # teal through, and the overlay's loader may draw the inner one last: the inner spike takes the
                # shell's folded colour too (body_a_00's layer 1 is only the spike: its other meshes use layers 2-4))
                inner = mset.get(GLI_INNER)
                if inner and inner['vec4'].get('BaseColorLayer1'):
                    ci = inner['vec4']['BaseColorLayer1']
                    inner['vec4']['BaseColorLayer1'] = f
                    DONE.append('glimmora inner spike %s: layer 1 %s -> %s' % (
                        GLI_INNER, tuple(round(x, 3) for x in ci[:3]), tuple(round(x, 3) for x in f[:3])))
        return model
    trinity.load = load


ICE_TILE = {}


def _tiled(t, sx, sy):
    """texture t repeated sx x sy times, in a picture of at most 1024 a side (each repeat scaled down to fit)"""
    w, h = t['width'], t['height']
    W, H = w * sx, h * sy
    k = max(W, H) / 1024.0 if max(W, H) > 1024 else 1.0
    W, H = int(W / k), int(H / k)
    src = t['rgba']
    px = bytearray(W * H * 4)
    for y in range(H):
        sy_ = int((y * sy * h / H)) % h
        for x in range(W):
            sx_ = int((x * sx * w / W)) % w
            i, j = (y * W + x) * 4, (sy_ * w + sx_) * 4
            px[i:i + 4] = src[j:j + 4]
    return dict(t, width=W, height=H, rgba=bytes(px), source=(W, H) + tuple((t.get('source') or (0, 0, 0))[2:]))


def _hide_shell():
    """revision 3 (owner rule 2026-12-14: no see-through or glass parts): Glimmora's glass shell over the spike is not
    drawn; the solid spike under it carries the crystal's look (painted by _paint_spike), the eyes sit on it"""
    import trinity
    if getattr(trinity, '_cfix_shell', False):
        return
    trinity._cfix_shell = True
    orig = trinity.hidden_shapes
    def hidden_shapes(read_anm, model_id):
        out = set(orig(read_anm, model_id))
        if model_id == GLIMMORA and REV >= 3:
            out.add(GLI_SHELL_SHAPE)
            DONE.append('glimmora: glass shell %s not drawn (no see-through parts)' % GLI_SHELL_SHAPE)
        return out
    trinity.hidden_shapes = hidden_shapes


def _solid(tex, names):
    """every texel opaque (alpha 255): Glimmora's albedo carries alpha 219 over the spike's islands, which made every
    material of that texture an alpha-blended one (glb BLEND / pkx translucent)"""
    px = bytearray(tex['rgba'])
    low = sum(1 for i in range(3, len(px), 4) if px[i] < 255)
    for i in range(3, len(px), 4):
        px[i] = 255
    DONE.append('glimmora %s: alpha made 255 (%d texels were below)' % ('/'.join(sorted(set(n for n in names if n))), low))
    return dict(tex, rgba=bytes(px))


def _paint_spike(tex, meshes, mat):
    """the solid spike (head_a) painted as the pale crystal: in its UV triangles, a gradient from GLI_SPIKE_BASE at the
    eyes' end to GLI_SPIKE_TIP at the tip (along the spike's own axis), times the bake's shading relative to its mean"""
    import trinity
    lin, srgb = trinity.TO_LIN, trinity.to_srgb
    spike = [m for m in meshes if m.get('shape') == GLI_SPIKE_SHAPE and not m.get('skip')]
    if not spike:
        DONE.append('glimmora spike paint: spike mesh not found')
        return tex
    W, H = tex['width'], tex['height']
    P = [p for m in spike for p in m['positions']]
    cx, cy, cz = (sum(p[q] for p in P) / len(P) for q in range(3))
    # (the axis: the farthest vertex from the centre is the tip; the base is the far end opposite it)
    tip = max(P, key=lambda p: (p[0] - cx) ** 2 + (p[1] - cy) ** 2 + (p[2] - cz) ** 2)
    ax = (tip[0] - cx, tip[1] - cy, tip[2] - cz)
    proj = lambda p: (p[0] - cx) * ax[0] + (p[1] - cy) * ax[1] + (p[2] - cz) * ax[2]
    lo, hi = min(proj(p) for p in P), max(proj(p) for p in P)
    px = bytearray(tex['rgba'])
    covered = {}
    so = mat['vec4'].get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
    ws, wt = mat.get('_wrap', (0, 0))
    def tc(x, scale, off, wrap):
        # (the material's UV transform and wrap: Glimmora's body_a samples u x 2, mirrored)
        x = x * (scale or 1.0) + off
        if wrap == 2:
            x = x % 2.0
            return 2.0 - x if x > 1.0 else x
        return x % 1.0 if wrap == 0 and not (0.0 <= x <= 1.0) else x
    for m in spike:
        Pm, UV = m['positions'], m['uv0']
        for tri in m['triangles']:
            pts = [(tc(UV[v][0], so[0], so[2], ws) * W, (1.0 - tc(UV[v][1], so[1], so[3], wt)) * H if FLIP_V[0] else tc(UV[v][1], so[1], so[3], wt) * H, (proj(Pm[v]) - lo) / ((hi - lo) or 1.0)) for v in tri]
            (x0, y0, t0), (x1, y1, t1), (x2, y2, t2) = pts
            d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(d) < 1e-9:
                continue
            for y in range(max(0, int(min(y0, y1, y2)) - 1), min(H, int(max(y0, y1, y2)) + 2)):
                for x in range(max(0, int(min(x0, x1, x2)) - 1), min(W, int(max(x0, x1, x2)) + 2)):
                    a = ((y1 - y2) * (x + 0.5 - x2) + (x2 - x1) * (y + 0.5 - y2)) / d
                    b = ((y2 - y0) * (x + 0.5 - x2) + (x0 - x2) * (y + 0.5 - y2)) / d
                    c = 1.0 - a - b
                    if min(a, b, c) >= -0.02:
                        covered[(x, y)] = a * t0 + b * t1 + c * t2
    if not covered:
        DONE.append('glimmora spike paint: no texels covered')
        return tex
    shade = {k: sum(lin[px[(k[1] * W + k[0]) * 4 + q]] for q in range(3)) for k in covered}
    mean = sum(shade.values()) / len(shade)
    base = [lin[int(v)] for v in GLI_SPIKE_BASE]
    tipc = [lin[int(v)] for v in GLI_SPIKE_TIP]
    for (x, y), t in covered.items():
        t = min(1.0, max(0.0, t))
        k = shade[(x, y)] / mean if mean else 1.0
        i = (y * W + x) * 4
        for q in range(3):
            px[i + q] = srgb(min(1.0, (base[q] + (tipc[q] - base[q]) * t) * k))
    DONE.append('glimmora spike painted: %d texels, %s at the eyes -> %s at the tip, x the bake shading (flip_v %s)' % (
        len(covered), GLI_SPIKE_BASE, GLI_SPIKE_TIP, FLIP_V[0]))
    return dict(tex, rgba=bytes(px))


FLIP_V = [os.environ.get('GLI_FLIP_V', '0') == '1']


def _bake_hook():
    """skinbake.bake_texture wrapped: Baxcalibur's ice albedo remade as albedo x BaseColor + emission (revision 2)"""
    import skinbake
    if getattr(skinbake, '_cfix_bake', False):
        return
    skinbake._cfix_bake = True
    orig = skinbake.bake_texture
    def bake_texture(mats, meshes, decode, target, log=None):
        if REV >= 2 and CURRENT[0] == 'Baxcalibur-Mega' and mats and (mats[0]['shader'][0][0] if mats[0]['shader'] else '') == 'FresnelEffect':
            import trinity
            m = mats[0]
            bc = m['vec4'].get('BaseColor', (1.0, 1.0, 1.0, 1.0))
            alb_name = m['maps'].get('BaseColorMap')
            lin, srgb = trinity.TO_LIN, trinity.to_srgb
            def decode2(name, _d=decode):
                t = _d(name)
                if name != alb_name or not t:
                    return t
                if name in ICE_TILE:
                    t = _tiled(t, *ICE_TILE[name])
                px = bytearray(t['rgba'])
                n = len(px) // 4
                # purple weight from the hue (painted spikes: R - G about +30 in sRGB, the ice about -17)
                w = [min(1.0, max(0.0, (px[i] - px[i + 1] + 5) / 25.0)) for i in range(0, len(px), 4)]
                ice = [i for i in range(n) if w[i] < 0.5] or list(range(n))
                mean = [sum(lin[px[4 * i + q]] for i in ice) / len(ice) for q in range(3)]
                for i in range(n):
                    k = (1.0 - w[i]) * (1.0 - BAX_ICE_DETAIL)
                    for q in range(3):
                        v = lin[px[4 * i + q]]
                        v = v + k * (mean[q] - v)                       # the ice's marbling pulled to its mean
                        v = v * bc[q] * BAX_ICE_GAIN * BAX_ICE_TINT[q] + (1.0 - w[i]) * BAX_ICE_LIFT
                        px[4 * i + q] = srgb(min(1.0, v))
                return dict(t, rgba=bytes(px))
            DONE.append('baxcalibur ice %s: detail x%.2f about its mean, x BaseColor %s x %.2f x tint %s, + %.2f on the ice' % (
                alb_name, BAX_ICE_DETAIL, tuple(round(x, 3) for x in bc[:3]), BAX_ICE_GAIN, BAX_ICE_TINT, BAX_ICE_LIFT))
            return orig(mats, meshes, decode2, target, log)
        if REV >= 3 and CURRENT[0] == 'Glimmora-Mega' and mats and not str(mats[0]['maps'].get('BaseColorMap', '')).endswith('_eye_alb.bntx'):
            new = orig(mats, meshes, decode, target, log)
            if any(m.get('name') == GLI_INNER for m in mats):
                new = _paint_spike(new, meshes, [m for m in mats if m.get('name') == GLI_INNER][0])
            return _solid(new, [m.get('name') for m in mats])
        if REV >= 2 and CURRENT[0] == 'Glimmora-Mega' and mats and str(mats[0]['maps'].get('BaseColorMap', '')).endswith('_eye_alb.bntx'):
            # (Glimmora's eyes: layer 1 over the whole eye (eye_lym all red), black base, red emission (1, 0.026, 0.041)
            # x 9: Z-A draws them a solid glowing red. The eye bake's glow rule lifted them to salmon pink (255,105,129),
            # which the spike drawn over them washed out: they are the emission colour, at the bake's relative shade)
            import trinity
            new = orig(mats, meshes, decode, target, log)
            ec = mats[0]['vec4'].get('EmissionColorLayer1', (1.0, 0.0, 0.0, 1.0))
            px = bytearray(new['rgba'])
            lum = [px[i] + px[i + 1] + px[i + 2] for i in range(0, len(px), 4)]
            top = max(lum) or 1
            for j, i in enumerate(range(0, len(px), 4)):
                k = lum[j] / top
                for q in range(3):
                    px[i + q] = trinity.to_srgb(min(1.0, ec[q] * k))
            DONE.append('glimmora eye: baked as its emission colour %s' % (tuple(round(x, 3) for x in ec[:3]),))
            new = dict(new, rgba=bytes(px))
            return _solid(new, [m.get('name') for m in mats]) if REV >= 3 else new
        return orig(mats, meshes, decode, target, log)
    skinbake.bake_texture = bake_texture


def _see_through_hook():
    """run_trinity.see_through wrapped: Glimmora's spike drawn see-through (revision 2)"""
    import run_trinity
    if getattr(run_trinity, '_cfix_glass', False):
        return
    run_trinity._cfix_glass = True
    orig = run_trinity.see_through
    def see_through(model, fs, folder, layout=None):
        done = orig(model, fs, folder, layout)
        if REV == 2 and CURRENT[0] == 'Glimmora-Mega':
            mat = model['materials'].get(GLI_SPIKE)
            if mat is not None:
                mat['translucent'] = True
                mat['alpha'] = GLI_SPIKE_ALPHA
                done = list(done) + ['%s alpha %.2f (cfix: the spike as glass)' % (GLI_SPIKE, GLI_SPIKE_ALPHA)]
                DONE.append('glimmora spike: see-through, alpha %.2f' % GLI_SPIKE_ALPHA)
        return done
    run_trinity.see_through = see_through


def _portrait_hook():
    try:
        import portrait
    except ImportError:
        return
    if getattr(portrait, '_cfix', False):
        return
    portrait._cfix = True
    orig_render = portrait.render
    def render(parts, has_head=True, layout_cache=None):
        if CURRENT[0] in TATSU_LAYOUT and not (layout_cache and 'vpts' in layout_cache):
            eyes = [i for i, p in enumerate(parts) if p.get('eye')]
            if eyes:
                def mx(p):
                    return abs(sum(v[0] for v in p['vertices']) / max(1, len(p['vertices'])))
                near = min(mx(parts[i]) for i in eyes)
                far = max(mx(parts[i]) for i in eyes)
                cut = near + 0.3 * (far - near)   # (the model's units here are metres: sides at +-0.24)
                keep = {i for i in eyes if mx(parts[i]) <= cut}
                # (limb cleared on the kept eyes: Droopy's and Curly's eyes hang from bones the portrait counts as
                # limbs, so it dropped them and framed the whole model)
                parts = [dict(p, eye=(i in keep), head=[0.0] * len(p['head']), **({'limb': None} if i in keep else {}))
                         if p.get('eye') or any(p['head']) else p for i, p in enumerate(parts)]
                DONE.append('tatsugiri face: framed on %d of %d eye parts (|x| <= %.1f); eye part centres %s' % (
                    len(keep), len(eyes), cut, [tuple(round(sum(v[k] for v in parts[i]['vertices']) / len(parts[i]['vertices']), 1) for k in range(3)) for i in eyes]))
                has_head = False
        f = float(os.environ.get('CFIX_FACE_WIDE_' + CURRENT[0].split('-')[0].upper(), FACE_WIDE.get(CURRENT[0], 1.0)))
        if f != 1.0 and not (layout_cache and 'vpts' in layout_cache):
            # (the HUD face drawn wider about the same eyes: the rule framed Glimmora's tiny eyes at 12 % of the body,
            # a close-up of the spike's base, and Zeraora's eye and ear edge to edge; the eyes stay at the same height
            # in the picture, the shiny reuses the window through the shared cache)
            cache = layout_cache if layout_cache is not None else {}
            orig_render(parts, has_head, cache)
            x, y, side = cache['face_window']
            cx, ey = x + side / 2, y + side * 0.6
            cache['face_window'] = (cx - side * f / 2, ey - side * f * 0.6, side * f)
            DONE.append('%s face: window %.2fx wider (side %.4f -> %.4f)' % (CURRENT[0], f, side, side * f))
            return orig_render(parts, has_head, cache)
        return orig_render(parts, has_head, layout_cache)
    portrait.render = render
