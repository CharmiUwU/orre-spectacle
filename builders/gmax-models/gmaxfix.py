"""gmaxfix.py: the Gigantamax looks' own fixes, on top of the reviewed Sword chain (sw/skins/final4_build.py: idle-hidden
meshes, fixes4, skinbake). gmax_build.py installs them in each worker. Each fix is keyed by model id and says what it
changes and why. GMAXFIX=off turns all of them off (for a before/after); GMAXFIX_ONLY=name,name keeps only those.

Where they act:
  - load(): wraps sword.load inside skinbake's own wrap, so on the model as Sword's files give it (V not yet flipped),
    for the normal and the shiny model alike, before the bake;
  - _sword_blend: after skinbake reads each material's see-through flag (field 6 = 5), the materials made solid here
    lose it, so the bake treats them as the opaque materials they now are;
  - materials(): wraps run_sword.materials, for what is decided per material of the converted model (left out, drawn).
Nothing here makes a see-through material: every part is opaque or a hard cut-out (alpha 0 or 255, the port's alpha
test), never blended."""
import os, sys, math

ON = os.environ.get('GMAXFIX') != 'off'
ONLY = set(filter(None, os.environ.get('GMAXFIX_ONLY', '').split(',')))
LOG = []


def _on(name):
    return ON and (not ONLY or name in ONLY)


def log(s):
    LOG.append(s)
    print(s)


# ---- what each look gets ----------------------------------------------------------------------------------------
# SKIP: parts left out. Each is an effect drawn see-through in Sword, not a surface of the Pokemon.
SKIP = {
    # Gengar: 'Yuka' (floor) is a 416 cm box under the ground (y -204..0, a dummy texture): the depth-only floor Sword
    # draws so the part of Gengar under the ground is hidden. Drawn, it was a white block under Gengar.
    'pm0094_81_00': {'Yuka'},
    # Lapras: BodyG, 40 triangles of star sparkles (white, alpha only: twinkles on the shell).
    'pm0131_81_00': {'BodyG'},
    # Orbeetle: BodyEInc, 44 triangles of white glints under the dome (alpha only).
    'pm0932_81_00': {'BodyEInc'},
    # Eternamax: BodyCInc00 / BodyCInc01, two 58-triangle glow cards (pale lilac, a soft blob of alpha) at the core.
    'pm0940_81_00': {'BodyCInc00', 'BodyCInc01'},
}
# SOLID: see-through materials (field 6 = 5) drawn opaque, alpha set to 255. ('their colour texture's alpha is only a
# fade': Inteleon's water column (alpha 0.8 all over), Duraludon's window panels (alpha 0.67 where the glass is))
SOLID = {
    'pm0953_81_00': {'Water'},
    'pm0929_81_00': {'BodyBEnvInc01'},
}
# CUT: see-through materials whose colour texture's alpha draws a shape (wings, eyelids, flames, glints): a hard
# cut-out at THRESH (alpha >= it: solid; below: not drawn).
CUT = {
    'pm0012_81_00': {'BodyC01IncNon': 128, 'BodyD01IncNon': 128},   # Butterfree's glowing wings
    'pm0094_81_00': {'LBEye': 128, 'RBEye': 128},                    # Gengar's eyelid shapes
    'pm0953_81_00': {'LEyeB': 128, 'REyeB': 128},                    # Inteleon's eyelids
    'pm0916_81_00': {'LBEye': 128, 'RBEye': 128, 'BodyBInc': 128},   # Centiskorch's eyelids, the glints on its side
    'pm0956_81_00': {'BodyC': 110},                                  # Cinderace's fireball (flame tongues at the top)
    'pm0937_81_00': {'Dust': 128},                                   # Sandaconda's flying grit
    'pm0940_81_00': {'BodyBInc02': 128},                             # Eternamax: the light lines
    'pm0131_81_00': {'BodyEEnvNon00': 128, 'BodyEEnvNon01': 128},    # Lapras: the ring of lines round it
    # Orbeetle: BodyDInc, the cyan glow under the dome (HOME's picture from below: a cyan disc in the middle of the
    # underside); a 44-triangle column whose alpha fades downwards: kept where it is solid enough, the top of it.
    'pm0932_81_00': {'BodyDInc': 100},
}
# EMIT_LAYER: Sword draws layer 1 (LyCol0Tex) where the emission mask's red channel is set, as the lit part
# (EmissionMaskUse with Layer1Enable): Corviknight's glowing wing stripes (the colour texture has them dark red, the
# layer bright red), Centiskorch's gold ribbon with its rings (colour texture: red; layer: gold rings), Coalossal's
# embers... Pokemon HOME's pictures of the Gigantamax forms show these lit colours. So for every such material
# (eyes excepted: their layer is the iris sheet) the layer is laid over the colour by the emission mask's red.
# (generic, for every Gigantamax model; reviewed per form on the sheets)
EMIT_LAYER = True
# LAYER_ONLY: materials with no colour texture of their own (Col0Tex is Sword's 'dummy_col', white) that take their
# whole colour from layer 1 (Sandaconda's sand coil and sand ring: drawn white). Layer 1 becomes the colour texture.
LAYER_ONLY = {'pm0937_81_00': {'BodyB', 'BodyCVco'}}
# Melmetal: the liquid-metal parts are lit by their sphere maps (fixes4.SPHERE, as for Sword's Melmetal, reviewed in
# game 2026-12-12): the same fix on the Gigantamax model's materials.
SPHERE = {'pm0892_81_00': ('BodyBEnv', 'BodyCEnv', 'BodyDVcoEnv00', 'BodyDVcoEnv01', 'BodyAVcoEnv')}


def _bary_raster(model, names, fn, key_of=lambda m: m['maps'].get('Col0Tex'), attr=None):
    """for each texel of each listed material's colour texture covered by a triangle (V counted from the bottom, as
    sword.load gives it): fn(rgba list, position, normal) -> new rgba list. Returns the texels changed per texture."""
    by_tex = {}
    for me in model['meshes']:
        if me['material'] in names and me.get('uv0'):
            by_tex.setdefault(key_of(model['materials'][me['material']]), []).append(me)
    done = {}
    for key, meshes in by_tex.items():
        tex = model['texture_data'].get(key)
        if not tex:
            continue
        W, H = tex['width'], tex['height']
        src = tex['rgba']; out = bytearray(src); seen = bytearray(W * H)
        for me in meshes:
            mat = model['materials'][me['material']]; v = mat['values']
            su, sv = v.get('ColorUVScaleU', 1.0) or 1.0, v.get('ColorUVScaleV', 1.0) or 1.0
            tu, tv = v.get('ColorUVTranslateU', 0.0) or 0.0, v.get('ColorUVTranslateV', 0.0) or 0.0
            UV, P = me['uv0'], me['positions']; N = me.get('normals') or [(0.0, 1.0, 0.0)] * len(P)
            for tri in me['triangles']:
                px = [(UV[i][0] * su + tu) * W for i in tri]
                py = [((1.0 - UV[i][1]) * sv + tv) * H for i in tri]
                area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])
                if abs(area) < 1e-9 or max(px) - min(px) > 4 * W or max(py) - min(py) > 4 * H:
                    continue
                for y in range(int(math.floor(min(py))), int(math.ceil(max(py))) + 1):
                    for x in range(int(math.floor(min(px))), int(math.ceil(max(px))) + 1):
                        cx, cy = x + 0.5, y + 0.5
                        b0 = ((px[1] - cx) * (py[2] - cy) - (px[2] - cx) * (py[1] - cy)) / area
                        b1 = ((px[2] - cx) * (py[0] - cy) - (px[0] - cx) * (py[2] - cy)) / area
                        b2 = 1.0 - b0 - b1
                        if b0 < -0.15 or b1 < -0.15 or b2 < -0.15:
                            continue
                        j = (y % H) * W + (x % W)
                        if seen[j] == 2 or (seen[j] == 1 and min(b0, b1, b2) < 0):
                            continue
                        pos = tuple(b0 * P[tri[0]][q] + b1 * P[tri[1]][q] + b2 * P[tri[2]][q] for q in range(3))
                        nrm = tuple(b0 * N[tri[0]][q] + b1 * N[tri[1]][q] + b2 * N[tri[2]][q] for q in range(3))
                        if attr:
                            A = me[attr]
                            extra = b0 * A[tri[0]] + b1 * A[tri[1]] + b2 * A[tri[2]]
                            out[j * 4:j * 4 + 4] = bytes(fn(list(src[j * 4:j * 4 + 4]), pos, nrm, extra))
                        else:
                            out[j * 4:j * 4 + 4] = bytes(fn(list(src[j * 4:j * 4 + 4]), pos, nrm))
                        seen[j] = 2 if min(b0, b1, b2) >= 0 else 1
        model['texture_data'][key] = dict(tex, rgba=bytes(out))
        done[key] = sum(1 for s in seen if s)
    return done


def _unmirror(model, name):
    """a colour texture Sword repeats across U (ColorUVScaleU 2, mirrored: wrap 2), so both halves of the body share
    each texel, made the whole width (the texture, then its mirror image) at U scale 1: each texel is then one place
    on the body, so a per-place colour (Gengar's height glow) can be painted in"""
    m = model['materials'][name]; v = m['values']
    key = m['maps'].get('Col0Tex'); t = model['texture_data'].get(key)
    if not t or (v.get('ColorUVScaleU', 1.0) or 1.0) != 2.0 or m['wraps'].get('Col0Tex', (0, 0))[0] != 2:
        return
    W, H = t['width'], t['height']; px = t['rgba']; out = bytearray(W * 2 * H * 4)
    for y in range(H):
        row = px[y * W * 4:(y + 1) * W * 4]
        mir = b''.join(row[(W - 1 - x) * 4:(W - x) * 4] for x in range(W))
        out[y * W * 8:(y + 1) * W * 8] = row + mir
    model['texture_data'][key] = dict(t, width=W * 2, rgba=bytes(out))
    v['ColorUVScaleU'] = 1.0
    for other in model['materials'].values():   # (every material on this texture reads it at the new scale)
        if other is not m and other['maps'].get('Col0Tex') == key:
            other['values']['ColorUVScaleU'] = 1.0
    log('  %s: %s unmirrored to %dx%d (U scale 1)' % (name, key, W * 2, H))


GENGAR_POW, GENGAR_MAX = 1.5, 0.65


# ---- Gengar: the ground glow ---------------------------------------------------------------------------------------
# PokeMegaGangarShader (Gengar's body, arms, tail): Sword fades the body to GroundEffectCol (1.0, 0.024, 0.539, a hot
# magenta) towards the ground, below TopLine (68 cm; the model is 170 cm tall), with LerpPow 3, through a 6x tiled noise
# mask. The official picture shows it: purple above, the lower body and the arms turning magenta-pink to the ground.
# Painted into the colour texture by each texel's height in the bind pose (the texture unmirrored first, so each
# texel is one place): k = ((TopLine - y) / TopLine) clamped to 0..1, ** GENGAR_POW, times GENGAR_MAX, so the purple
# still shows through at the floor line (the picture's bottom edge is a deep pink, not a flat magenta). The shader's
# own curve is not known; these were set by eye against the official picture at full size (2026-12-15).
def gengar_ground(model):
    names = {n for n, m in model['materials'].items() if m['shader'] == 'PokeMegaGangarShader' and 'Eye' not in n}
    if not names:
        return
    m0 = model['materials'][sorted(names)[0]]
    col = m0['colours'].get('GroundEffectCol', (1.0, 0.024, 0.539, 0.0))[:3]
    top = m0['values'].get('TopLine', 68.0) or 68.0
    tgt = [int(255 * c ** (1 / 2.2) + 0.5) for c in col]   # (the colour as a texel: gamma-encoded like the textures)
    for n in names:
        _unmirror(model, n)
    def fn(px, pos, _n):
        k = max(0.0, min(1.0, (top - pos[1]) / top)) ** GENGAR_POW * GENGAR_MAX
        return [int(px[q] * (1 - k) + tgt[q] * k + 0.5) for q in range(3)] + [px[3]]
    done = _bary_raster(model, names, fn)
    log('  gengar ground glow: %s (%s) under %g cm, colour %s' % (sorted(names), done, top, tgt))


def _sample(t, u, v):
    """texel of t at normalised (u, v) (wrapped), as a list of 4"""
    w, h = t['width'], t['height']
    x = int((u % 1.0) * w) % w; y = int((v % 1.0) * h) % h
    j = (y * w + x) * 4
    return t['rgba'][j:j + 4]


def emit_layer(model):
    """see EMIT_LAYER. On a copy of the colour texture when another material without the rule also uses it."""
    for n, m in sorted(model['materials'].items()):
        sw, mp = m['switches'], m['maps']
        if not (sw.get('EmissionMaskUse') and sw.get('Layer1Enable')) or 'eye' in n.lower():
            continue
        col = model['texture_data'].get(mp.get('Col0Tex')); ly = model['texture_data'].get(mp.get('LyCol0Tex'))
        emi = model['texture_data'].get(mp.get('EmissionMaskTex'))
        if not col or not ly or not emi or mp.get('LyCol0Tex') == 'dummy_col' or mp.get('EmissionMaskTex') == 'dummy_col':
            continue
        key = mp['Col0Tex']
        others = [o for o, x in model['materials'].items() if o != n and x['maps'].get('Col0Tex') == key and not (
            x['switches'].get('EmissionMaskUse') and x['switches'].get('Layer1Enable') and x['maps'].get('LyCol0Tex') == mp['LyCol0Tex'])]
        v = m['values']
        su = v.get('ColorUVScaleU', 1.0) or 1.0; sv = v.get('ColorUVScaleV', 1.0) or 1.0
        lu = v.get('Layer1UVScaleU', 1.0) or 1.0; lv = v.get('Layer1UVScaleV', 1.0) or 1.0
        W, H = col['width'], col['height']; out = bytearray(col['rgba']); lit = 0
        for y in range(H):
            for x in range(W):
                u, vv = (x + 0.5) / W, (y + 0.5) / H
                k = _sample(emi, u, vv)[0] / 255.0
                if k <= 0.0:
                    continue
                L = _sample(ly, u / su * lu, vv / sv * lv)
                j = (y * W + x) * 4
                for q in range(3):
                    out[j + q] = int(out[j + q] * (1 - k) + L[q] * k + 0.5)
                lit += 1
        if others:
            key = '%s__emit_%s' % (key, n); mp['Col0Tex'] = key
        model['texture_data'][key] = dict(col, name=key, rgba=bytes(out))
        log('  %s: layer 1 %s laid over by the emission mask (%d of %d texels)%s' % (
            n, mp['LyCol0Tex'], lit, W * H, ' on its own copy (%s share it)' % ', '.join(others) if others else ''))


# Sandaconda's sand ring (BodyCVco): Sword shades it by its vertex colours' red channel (0.05-0.75, mean 0.41); Pokemon
# HOME's picture shows the ring a mid brown, where the texture alone is cream (drawn: a pale cream ring). The red
# channel is painted into the texture as a shade: colour x (VCO_FLOOR + (1 - VCO_FLOOR) x red).
VCO_SHADE = {'pm0937_81_00': {'BodyCVco'}}
VCO_FLOOR = 0.25


def vco_shade(model, names):
    for me in model['meshes']:
        if me['material'] in names and me.get('colors'):
            me['_vco_r'] = [c[0] for c in me['colors']]
    def fn(px, pos, _n, r=None):
        f = VCO_FLOOR + (1 - VCO_FLOOR) * (1.0 if r is None else r)
        return [int(px[q] * f + 0.5) for q in range(3)] + [px[3]]
    done = _bary_raster(model, names, fn, attr='_vco_r')
    log('  %s: vertex colour red painted in as shade (%s)' % (sorted(names), done))


def layer_only(model, names):
    for n in names:
        m = model['materials'].get(n)
        if not m:
            continue
        ly = m['maps'].get('LyCol0Tex')
        if m['maps'].get('Col0Tex') not in (None, 'dummy_col') or ly not in model['texture_data']:
            continue
        v = m['values']
        m['maps']['Col0Tex'] = ly
        v['ColorUVScaleU'] = v.get('Layer1UVScaleU', 1.0) or 1.0; v['ColorUVScaleV'] = v.get('Layer1UVScaleV', 1.0) or 1.0
        v['ColorUVTranslateU'] = v.get('Layer1UVTranslateU', 0.0) or 0.0; v['ColorUVTranslateV'] = v.get('Layer1UVTranslateV', 0.0) or 0.0
        m['wraps']['Col0Tex'] = m['wraps'].get('LyCol0Tex', m['wraps'].get('Col0Tex', (0, 0)))
        m['switches']['Layer1Enable'] = 0
        log('  %s: no colour texture of its own: layer 1 %s is its colour' % (n, ly))


def alpha_rule(model, name, thresh):
    """thresh None: opaque; else a hard cut at thresh. On the material's colour texture (a copy if others share it)"""
    m = model['materials'].get(name)
    if not m:
        return
    key = m['maps'].get('Col0Tex'); tex = model['texture_data'].get(key)
    if not tex:
        return
    users = [n for n, x in model['materials'].items() if x['maps'].get('Col0Tex') == key]
    if len(users) > 1:   # (Duraludon's BodyB_col also colours its opaque body: a copy for this material only)
        nk = '%s__%s' % (key, name)
        tex = dict(tex, name=nk)
        model['texture_data'][nk] = tex; m['maps']['Col0Tex'] = key = nk
    a = bytearray(tex['rgba'])
    for j in range(3, len(a), 4):
        a[j] = 255 if thresh is None or a[j] >= thresh else 0
    model['texture_data'][key] = dict(tex, rgba=bytes(a))
    log('  %s: %s' % (name, 'opaque (was see-through)' if thresh is None else 'hard cut-out at alpha %d (was see-through)' % thresh))


# ---- the red Gigantamax cloud ---------------------------------------------------------------------------------------
# Sword draws on every Gigantamax Pokemon its red cloud (Pikachu's ring round the bolt, Machamp's belt, Meowth's
# collar...): a common model (g_effect.gfpak: 33 puffs, G_poke_Cloud_MT, red (1.0, 0, 0.009) with a dark shadow and a
# bright red rim, no alpha) moved by a 150-frame motion that repeats every 30 frames (three clusters flowing round a
# circle of 1000 units, puffs born small and growing), hung from a bone named per model in gpokemon/<model>.gfpak
# (tools/gcfg.py: the bone, a scale, an offset). Here it is posed at CLOUD_FRAME of its motion, puffs under
# CLOUD_MIN_SCALE (a puff being born) left out, scaled by the model's scale / CLOUD_G, moved by its offset x scale /
# CLOUD_OFF_G (both divisors fitted on HOME's stills of Pikachu, Machamp, Garbodor and Copperajah), and baked onto the
# bone's bind place, every point weighted to that bone (no new bones: it follows the bone in every motion), solid red.
CLOUD = os.environ.get('GMAX_CLOUD', 'on') != 'off'
CLOUD_FRAME = int(os.environ.get('GMAX_CLOUD_FRAME', '15'))
CLOUD_MIN_SCALE = 0.25
CLOUD_G = float(os.environ.get('GMAX_CLOUD_G', '13'))
CLOUD_OFF_G = float(os.environ.get('GMAX_CLOUD_OFF_G', '24'))
CLOUD_MAX_TURN = 20.0   # (degrees: the cloud is weighted to the first bone up from the named one turning at most this much
#                         from its bind rotation in the idle motion: HOME and Sword keep the ring level while a tail or ear
#                         bone under it swings round by 70-115 degrees)
CLOUD_KEY = 'gmax_red_cloud'
# (its shader is a hard two-tone (LightTableTex fxmt_cmn_poke001_m_lta: black below the middle, white above): lit in
# ConstantColor01's red, the side turned from the light in its dark Shadow_Color. Baked here as a 2-colour texture
# picked per point by its normal against CLOUD_LIGHT (from above and in front, in the idle pose); the two colours
# measured on HOME's Gigantamax Pikachu (the most common lit and shadow red of the cloud's pixels))
# (the offset rule above puts the cloud of the two models hung from EffCenter01 with a long offset far below where HOME
# shows it (Inteleon: round the column under the platform; Coalossal: over the volcano's peak): their height (Sword
# units, idle pose) as measured on HOME's stills instead)
CLOUD_AT_Y = {'pm0953_81_00': 267.0, 'pm0935_81_00': 280.0}   # (Inteleon, Coalossal)
CLOUD_LIT = (216, 40, 76)
CLOUD_DARK = (104, 20, 36)
CLOUD_LIGHT = (0.27, 0.80, 0.53)


def _cloud_cfg(model_id):
    import struct
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import gcfg
    d = gcfg.cfg(model_id)

    def fields(pos):
        vt = pos - struct.unpack_from('<i', d, pos)[0]; vlen = struct.unpack_from('<H', d, vt)[0]
        return {i: pos + o for i in range((vlen - 4) // 2) for o in [struct.unpack_from('<H', d, vt + 4 + 2 * i)[0]] if o}
    root = struct.unpack_from('<I', d, 0)[0]; F = fields(root)
    sub = F[9] + struct.unpack_from('<I', d, F[9])[0]; S = fields(sub)
    s0 = S[0] + struct.unpack_from('<I', d, S[0])[0]; n = struct.unpack_from('<I', d, s0)[0]
    bone = d[s0 + 4:s0 + 4 + n].decode()
    scale = struct.unpack_from('<f', d, S[2])[0] if 2 in S else 1.0
    off = [0.0, 0.0, 0.0]
    if 1 in S:
        v = S[1] + struct.unpack_from('<I', d, S[1])[0]; V = fields(v)
        off = [struct.unpack_from('<f', d, V[k])[0] if k in V else 0.0 for k in range(3)]
    return bone, scale, off


def _idle_pose(model):
    """bind and idle-motion world transforms of the skeleton (Sword's ba10_waitA01, read from the same pack):
    (B, poses) with B[i] = (quat, translation) and poses a list over the motion (frame 0 first); poses None if none"""
    import struct
    import sword, gfpak
    from fb import T
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import gcloud
    mid = model['_gmax_id']; sk = model['skeleton']
    tr = None
    try:
        p = gfpak.GFPak(model['_gmax_pak'])
        d = p.read('bin/pokemon/%s/anm/%s_ba10_waitA01.gfbanm' % (mid, mid))
        r = T.root(d); frames = r.table(0).sc(1, 'I')
        vec = lambda b, o: struct.unpack_from('<3f', b, o)
        q = lambda b, o: sword.quat(*struct.unpack_from('<3H', b, o))
        tr = {}
        for bt in (r.table(1).vtables(0) if r.has(1) else []):
            tr[bt.str(0)] = (sword._track(bt.table(4) if bt.has(4) else None, bt.sc(3, 'B'), frames, q, 6),
                             sword._track(bt.table(6) if bt.has(6) else None, bt.sc(5, 'B'), frames, vec, 12))
    except Exception as error:
        log('  red cloud: no idle motion (%r): placed on the bind pose' % error)

    def fk(f):
        W = {}
        for i, b in enumerate(sk):
            t = tr.get(b['name']) if f is not None else None
            rot = t[0][f] if t and t[0] else gcloud.e2q(b['rotation'])
            loc = t[1][f] if t and t[1] else tuple(b['translation'])
            pi = b['parent_index']
            if 0 <= pi < len(sk) and pi != i:
                pq, pp = W[pi]
                W[i] = (gcloud.qmul(pq, rot), tuple(pp[k] + gcloud.qrot(pq, loc)[k] for k in range(3)))
            else:
                W[i] = (rot, tuple(loc))
        return W
    B = fk(None)
    if tr is None:
        return B, None
    return B, [fk(f) for f in range(0, frames, max(1, frames // 12))]


def _steady_bone(sk, bi, B, poses):
    """the named bone or the first one up its parent chain whose world rotation stays within CLOUD_MAX_TURN of its bind
    rotation through the idle motion"""
    if not poses:
        return bi
    i = bi
    while True:
        turn = max(math.degrees(2 * math.acos(min(1.0, abs(sum(x * y for x, y in zip(P[i][0], B[i][0])))))) for P in poses)
        pi = sk[i]['parent_index']
        if turn <= CLOUD_MAX_TURN or not (0 <= pi < len(sk)) or pi == i:
            return i
        i = pi


def add_cloud(model, model_id):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import gcloud
    bone, scale, off = _cloud_cfg(model_id)
    sk = model['skeleton']
    names = [b['name'] for b in sk]
    if bone not in names:
        log('  red cloud: bone %s not in the skeleton: not added' % bone); return
    bi = names.index(bone)
    B, poses = _idle_pose(model)
    P0 = poses[0] if poses else B
    wb = _steady_bone(sk, bi, B, poses)
    # (placed, level, where the named bone is in the idle motion's first frame, then carried back to the bind pose
    # through the weighted bone: so in the idle motion it sits as HOME shows it and moves with that bone)
    at = P0[bi][1]
    k = scale / CLOUD_G
    centre = [at[q] + off[q] * scale / CLOUD_OFF_G for q in range(3)]
    if model_id in CLOUD_AT_Y:
        centre[1] = CLOUD_AT_Y[model_id]
    pq, pt = P0[wb]; bq, bt = B[wb]
    back = gcloud.qmul(bq, (-pq[0], -pq[1], -pq[2], pq[3]))

    def to_bind(v):
        r = gcloud.qrot(back, tuple(v[c] - pt[c] for c in range(3)))
        return tuple(r[c] + bt[c] for c in range(3))
    Wc = gcloud.world(CLOUD_FRAME); Bc = gcloud.world(None)
    m, _t, _f = gcloud._load()
    n_tri = 0; n_mesh = 0
    for me in m['meshes']:
        jb = me['weights'][0][0][0]
        if Wc[jb][2][0] < CLOUD_MIN_SCALE:
            continue
        pos, nrm, uv = [], [], []
        for v, nv, w in zip(me['positions'], me['normals'], me['weights']):
            p = [0.0, 0.0, 0.0]; nn = [0.0, 0.0, 0.0]
            for b2, wt in w:
                q, t, sc = Wc[b2]
                lv, ln = gcloud.unbind(Bc, b2, v, nv)
                sp = gcloud.qrot(q, (lv[0] * sc[0], lv[1] * sc[1], lv[2] * sc[2])); sn = gcloud.qrot(q, ln)
                for c in range(3):
                    p[c] += wt * (sp[c] + t[c]); nn[c] += wt * sn[c]
            l = math.sqrt(sum(x * x for x in nn)) or 1.0
            nw = tuple(x / l for x in nn)
            pos.append(to_bind(tuple(centre[c] + p[c] * k for c in range(3)))); nrm.append(gcloud.qrot(back, nw))
            uv.append((0.25 if sum(nw[c] * CLOUD_LIGHT[c] for c in range(3)) >= 0.0 else 0.75, 0.5))
        model['meshes'].append({'name': 'GmaxCloud%02d' % n_mesh, 'material': 'GmaxCloud', 'bone': wb,
                                'positions': pos, 'normals': nrm, 'uv0': uv, 'uv1': [],
                                'colors': [(1.0, 1.0, 1.0, 1.0)] * len(pos), 'weights': [[(wb, 1.0)]] * len(pos),
                                'triangles': list(me['triangles'])})
        n_tri += len(me['triangles']); n_mesh += 1
    tex = (bytes(CLOUD_LIT + (255,)) * 2 + bytes(CLOUD_DARK + (255,)) * 2) * 4
    model['texture_data'][CLOUD_KEY] = {'name': CLOUD_KEY, 'width': 4, 'height': 4, 'rgba': tex, 'source': None}
    model['materials']['GmaxCloud'] = {
        'name': 'GmaxCloud', 'shader': 'PokeDefaultShader', 'maps': {'Col0Tex': CLOUD_KEY},
        'wraps': {'Col0Tex': (1, 1)}, 'values': {}, 'switches': {}, 'colours': {}}
    log('  red cloud: %d puffs, %d triangles, at %s by %s (scale %.2f / %g, offset %s x scale / %g), weighted to %s, frame %d' % (
        n_mesh, n_tri, [round(x) for x in centre], bone, scale, CLOUD_G, off, CLOUD_OFF_G, sk[wb]['name'], CLOUD_FRAME))


# ---- Centiskorch: the flames ----------------------------------------------------------------------------------------
# run_sword._fire draws a flame core (PokeFireCoreShader1) opaque all over, in BaseColor0 / LayerColor0 by its Blend0Tex
# noise: right for the small cores of Sword's Centiskorch, but the Gigantamax cores are 40 cm volumes round the head and
# the tail end, which came out as four solid blobs, where Sword's icon and the official picture show thin flickering
# streaks. Here the core is cut by the same noise: drawn where Blend0Tex (streaks) is over FIRE_CUT, so it is the
# streaks, solid, in the red-to-gold mix.
FIRE_CUT = 120


def centiskorch_fire(model, out):
    for n, m in model['materials'].items():
        if not m['shader'].startswith('PokeFireCore'):
            continue
        key = out.get(n, {}).get('albedo')
        tex = model['texture_data'].get(key); noise = model['texture_data'].get(m['maps'].get('Blend0Tex'))
        if not tex or not noise:
            continue
        a = bytearray(tex['rgba']); src = noise['rgba']
        for j in range(0, len(a), 4):
            a[j + 3] = 255 if src[j] >= FIRE_CUT else 0
        model['texture_data'][key] = dict(tex, rgba=bytes(a))
        log('  %s: flame core cut to its streaks (noise >= %d)' % (n, FIRE_CUT))


# ---- install --------------------------------------------------------------------------------------------------------
def install():
    if not ON:
        return
    import sword, skinbake, run_sword, fixes4
    if getattr(sword, '_gmaxfix', False):
        return
    sword._gmaxfix = True
    if _on('sphere'):
        fixes4.SPHERE.update(SPHERE)
    orig = sword.load

    def load(pak_path, model_id, max_texture=256, shiny=False):
        model = orig(pak_path, model_id, max_texture, shiny)
        model['_gmax_id'] = model_id
        model['_gmax_pak'] = pak_path
        if CLOUD and _on('cloud') and model_id.endswith(('_81_00', '_82_00')) and model_id != 'pm0940_81_00':   # (Eternamax: none)
            add_cloud(model, model_id)
        if model_id == 'pm0094_81_00' and _on('gengar'):
            gengar_ground(model)
        if model_id in LAYER_ONLY and _on('layer'):
            layer_only(model, LAYER_ONLY[model_id])
        if model_id in VCO_SHADE and _on('vco'):
            vco_shade(model, VCO_SHADE[model_id])
        if EMIT_LAYER and _on('emit'):
            emit_layer(model)
        if _on('alpha'):
            for n in sorted(SOLID.get(model_id, ())):
                alpha_rule(model, n, None)
            for n, t in sorted(CUT.get(model_id, {}).items()):
                alpha_rule(model, n, t)
        return model
    sword.load = load

    # after skinbake's bake (it re-samples the colour textures, which softens a cut edge into graded alpha that the pkx
    # writer then draws see-through): every texture left with graded alpha gets a hard cut (CUT's threshold, else 128).
    # The catch-all of 'nothing see-through' (Alcremie's cream edges were drawn blended).
    orig_bake = skinbake.bake_sword
    def bake_sword(model, log=None):
        model = orig_bake(model, log)
        if _on('alpha'):
            mid = model.get('_gmax_id')
            done = set()
            for n, m in sorted(model['materials'].items()):
                key = m['maps'].get('Col0Tex')
                if n in SKIP.get(mid, ()) or key in done or key not in model['texture_data']:
                    continue
                done.add(key)
                t = model['texture_data'][key]; a = t['rgba'][3::4]
                graded = sum(1 for x in a if 16 <= x <= 240)
                if not graded:
                    continue
                th = CUT.get(mid, {}).get(n, 128)
                out = bytearray(t['rgba'])
                out[3::4] = bytes(255 if x >= th else 0 for x in a)
                model['texture_data'][key] = dict(t, rgba=bytes(out))
                log_ = '  %s (%s): %d graded alpha texels after the bake (%.2f%%): hard cut at %d' % (
                    key, n, graded, 100.0 * graded / len(a), th)
                LOG.append(log_); print(log_)
        return model
    skinbake.bake_sword = bake_sword

    orig_blend = skinbake._sword_blend
    def sword_blend(model, pak_path, model_id, shiny):
        orig_blend(model, pak_path, model_id, shiny)
        if _on('alpha'):
            for n in set(SOLID.get(model_id, ())):
                if n in model['materials']:
                    model['materials'][n]['_blend'] = 0
    skinbake._sword_blend = sword_blend

    orig_mats = run_sword.materials
    def materials(model):
        out = orig_mats(model)
        mid = model.get('_gmax_id')
        if _on('skip'):
            for n in SKIP.get(mid, ()):
                if n in out:
                    out[n]['skip'] = True
                    log('  %s: left out (an effect Sword draws see-through)' % n)
        if mid == 'pm0916_81_00' and _on('fire'):
            centiskorch_fire(model, out)
        return out
    run_sword.materials = materials
