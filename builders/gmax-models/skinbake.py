"""skinbake.py: the Switch Pokémon's finished skins, baked per material in UV space by ./skinbake (C), in place of the
flat albedo the converter took before (trinity.textures: BaseColorMap x LayerMaskMap colours only).

What goes in, per texture the game gets (materials that share an albedo are baked together, from all their meshes):
  - the albedo, with the colour layers painted over it where the material has them (LayerMaskMap channel k -> layer k,
    in linear light); the eye shaders' layers too (the iris, pupil, outline and highlight: they were left out before, as
    the eye materials don't say NumMaterialLayer, so the eyes came out as their blank white albedo);
  - the ambient occlusion map, multiplied in;
  - shading: the mesh rasterised in UV space in its rest pose, each texel's tangent-space normal (the normal map) turned
    into a model-space normal and lit by a soft key light from the upper front plus a fill, as a gentle ramp: the
    normal map's relief at full weight, the body's own form at a fraction (the game lights the vertices again);
  - glow: the material's emission (its emission map or albedo, EmissionColor x EmissionIntensity) and each layer's
    emission, added unshaded.
Hooks (install()): trinity.read_meshes keeps tangents, trinity.load bakes after loading, convert.colour.vivid (the 3DS
models' chroma boost, 1.5x) is left out for these textures, and the size the converter writes (SKIN_SIZE, default 256).
Settings by environment: SKIN_SIZE, SKIN_FLIP_G (1: the normal maps' green is down), SKIN_DEBUG_SHADE (1: shade only)."""
import os, struct, subprocess, sys, tempfile
import bntx, trinity

HERE = os.path.dirname(os.path.abspath(__file__))
EXE = os.environ.get('SKIN_EXE') or os.path.join(HERE, 'skinbake')
KEY = (0.0, 0.75, 0.66)             # (model space: Y up, the Pokémon facing +Z: upper front; square on, as most skins
                                    # are mirrored across the middle and both halves share their texels)
LIGHT = dict(key_strength=1.0, fill_strength=0.5, ambient=0.78, detail=0.9, form=0.55, ao=1.0)
WORK_MAX = 1024
IK_GAIN = float(os.environ.get('SKIN_IK_GAIN', '1.3'))

def size():
    v = os.environ.get('SKIN_SIZE', '256')
    return 1024 if v == 'auto' else int(v)

# ---- meshes with their tangents (trinity.read_meshes, which drops them, plus TANGENT and BINORMAL) ----
_orig_read_meshes = trinity.read_meshes

def read_meshes_t(msh, mbf, rig):
    from fb import T
    meshes = _orig_read_meshes(msh, mbf, rig)
    r, b = T.root(msh), T.root(mbf)
    bufs = b.vtables(1)
    by_shape = {}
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
            if kind not in (trinity.TANGENT, trinity.BINORMAL) or layer != 0:
                continue
            code, _s, scale = trinity.FMT[fmt]
            vals = [struct.unpack_from('<' + code, vb_t.b, vstart + k * stride + off) for k in range(nv)]
            if scale: vals = [tuple(x * scale for x in v) for v in vals]
            cols[kind] = vals
        index_size = {0: 1, 1: 2, 2: 4}[shape.sc(2, 'I')]
        idx_all = struct.unpack_from('<%d%s' % (len(ib) // index_size, 'BHI'[index_size // 2]), ib, 0)
        for part in shape.vtables(4):
            count, start, mat = part.sc(0, 'I'), part.sc(1, 'I'), part.str(3)
            used = sorted(set(idx_all[start:start + count]))
            by_shape['%s_%d' % (mat, si)] = {k: [v[i] for i in used] for k, v in cols.items()}
    for m in meshes:
        t = by_shape.get(m['name'], {})
        m['tangents'] = [tuple(x[:4]) if len(x) >= 4 else tuple(x[:3]) + (1.0,) for x in t.get(trinity.TANGENT, [])]
        m['binormals'] = [tuple(x[:3]) for x in t.get(trinity.BINORMAL, [])]
    return flip_v(meshes)

def flip_v(meshes):
    """The Switch games' UVs count V from the bottom of the texture (as GL does); trinity.py and sword.py read them as
    counting from the top, so every texture was sampled upside down (Meowscarada's head took the pink of its collar,
    Basculegion's fins the magenta of its stripes, Sword's eyes the fainted row of their expression sheet). V -> 1 - V"""
    for m in meshes:
        for k in ('uv0', 'uv1'):
            if m.get(k):
                m[k] = [(u, 1.0 - v) + tuple(rest) for u, v, *rest in m[k]]
    return meshes


# ---- chains the games swing by physics, given as bone lists (trinity.settle_chains takes prefix+number chains of 3+) ----
# Koraidon's wings: two bones from its head that no motion moves; at rest they stand straight out sideways, 1.4 m each,
# across the whole picture (the streak in the first proof). Its picture has them folded up over its head, a crest of
# blue and pink with the white feathers on top: folded, up and then back over its body (a two-step curl).
CURL_STEP = float(os.environ.get('SKIN_CURL_STEP', '34'))
LISTED_CHAINS = {
    'pm1102': {('left_wing_01', 'left_wing_02', 'left_wing_a'): ((0.4, 1.0, 0.1), 0.9, (-1.0, 0.0, 0.0), 80.0),
               ('right_wing_01', 'right_wing_02', 'right_wing_a'): ((-0.4, 1.0, 0.1), 0.9, (-1.0, 0.0, 0.0), 80.0),
               # (its two long head feelers: the battle idle keys them as a spring's goal, a straight line; its picture
               # has them rising from the head and curling back in a loop over its back. A curl: (goal, weight, axis,
               # degrees each segment turns further about the axis) - up, then back, down and round)
               tuple('left_feeler_b_%02d' % k for k in range(1, 11)): ((0.25, 1.0, -0.2), 0.9, (-1.0, 0.0, 0.0), CURL_STEP),
               tuple('right_feeler_b_%02d' % k for k in range(1, 11)): ((-0.25, 1.0, -0.2), 0.9, (-1.0, 0.0, 0.0), CURL_STEP)},
}

def bend_listed_chains(model, model_id):
    """trinity.settle_chains for chains given as bone lists (LISTED_CHAINS): their names aren't one prefix and
    numbers, or they are two bones long (Koraidon's wings)"""
    import math, sys
    import gfmotion
    spec = LISTED_CHAINS.get(model_id[:6])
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
    for names, how in spec.items():
        goal, weight = how[0], how[1]
        c = [idx[n] for n in names if n in idx]
        if len(c) == len(names) and len(c) >= 2:
            g = trinity._norm(goal)
            if len(how) > 2:   # (a curl: each segment's goal turned `step` degrees further about `axis`)
                ax = trinity._norm(how[2])
                goals = [trinity._mv(trinity._axis_angle(ax, math.radians(how[3] * k)), g) for k in range(len(c))]
            else:
                goals = [g] * len(c)
            chains.append((c, goals, weight))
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
                    R = trinity._m3_from_euler(r)
                    p = sk[i].get('parent_index')
                    if isinstance(p, int) and p >= 0:
                        PR, PP = world(p)
                        out = (trinity._mm(PR, R), [PP[k] + v for k, v in enumerate(trinity._mv(PR, t))])
                    else:
                        out = (R, list(t))
                    cache[i] = out
                    return out
                for c, goal, weight in chains:
                    p = sk[c[0]].get('parent_index')
                    PR, PP = world(p) if isinstance(p, int) and p >= 0 else ([[1, 0, 0], [0, 1, 0], [0, 0, 1]], [0, 0, 0])
                    for k, i in enumerate(c):
                        t, r, s = local(i, f)
                        R = trinity._mm(PR, trinity._m3_from_euler(r))
                        P = [PP[q] + v for q, v in enumerate(trinity._mv(PR, t))]
                        if k < len(c) - 1:
                            ct, _cr, _cs = local(c[k + 1], f)
                            d = trinity._norm(trinity._mv(R, ct))
                            d2 = trinity._norm([d[q] * (1 - weight) + goal[k][q] * weight for q in range(3)])
                            axis = [d[1] * d2[2] - d[2] * d2[1], d[2] * d2[0] - d[0] * d2[2], d[0] * d2[1] - d[1] * d2[0]]
                            sa = math.sqrt(sum(a * a for a in axis)); ca = sum(d[q] * d2[q] for q in range(3))
                            if sa > 1e-6:
                                R = trinity._mm(trinity._axis_angle([a / sa for a in axis], math.atan2(sa, ca)), R)
                            e = trinity._euler_from_m3(trinity._mm(trinity._tr(PR), R))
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

def apply_eyes_moving(motions, eye):
    """trinity.apply_eyes, but a motion that only holds a lid bone still (constant keys) gets the blink too. blink once in the middle of each idle motion and close the eyes as it faints, from the model's eye01 motion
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
            if n in mot['bones'] and any(len(set(round(v, 4) for _f, v, _s in t)) > 1
                                         for t in mot['bones'][n]['tracks'] if t):
                continue   # (the motion moves its eyelids itself; held keys don't count: Kingambit's idle holds all 8)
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


# ---- the bake ----
def _tex_bytes(t):
    if not t:
        return struct.pack('<II', 0, 0)
    return struct.pack('<II', t['width'], t['height']) + bytes(t['rgba'])

def _tri_bytes(meshes):
    out = bytearray()
    n = 0
    for m in meshes:
        P, N, UV, TG, BN = m['positions'], m['normals'], m['uv0'], m.get('tangents') or [], m.get('binormals') or []
        if not UV or not N:
            continue
        for tri in m['triangles']:
            for v in tri:
                nx, ny, nz = N[v]
                if TG:
                    tx, ty, tz, tw = TG[v]
                    if BN:   # (the handedness from the binormal: is it N x T or the other way)
                        bx, by, bz = BN[v]
                        cx, cy, cz = ny * tz - nz * ty, nz * tx - nx * tz, nx * ty - ny * tx
                        tw = 1.0 if cx * bx + cy * by + cz * bz >= 0 else -1.0
                else:
                    tx, ty, tz, tw = 1.0, 0.0, 0.0, 1.0
                out += struct.pack('<9f', UV[v][0], UV[v][1], nx, ny, nz, tx, ty, tz, tw)
            n += 1
    return struct.pack('<I', n) + bytes(out)

def run(job, out_w, out_h):
    with tempfile.TemporaryDirectory() as d:
        a, b = os.path.join(d, 'in'), os.path.join(d, 'out')
        open(a, 'wb').write(job)
        r = subprocess.run([EXE, a, b], check=True, capture_output=True, text=True)
        data = open(b, 'rb').read()
    w, h = struct.unpack_from('<II', data, 0)
    return {'width': w, 'height': h, 'rgba': data[8:]}, r.stdout.split()

def is_eye(shader):
    return 'eye' in shader.lower()

def bake_texture(mats, meshes, decode, target, log=None):
    """one texture from the materials that use it (they share the albedo, and the mask when layered) and their meshes"""
    m = mats[0]
    shader = m['shader'][0][0] if m['shader'] else ''
    params = dict(sum((list(p.items()) for _, p in m['shader']), []))
    maps = m['maps']
    alb = decode(maps.get('BaseColorMap'))
    msk = decode(maps.get('LayerMaskMap'))
    nrm = decode(maps.get('NormalMap'))
    ao = decode(maps.get('AOMap') or maps.get('OcclusionMap'))
    if ao and os.environ.get('SKIN_BLACK_AO') != 'keep' and max(ao['rgba'][0::4]) < 8:
        # (an all-black occlusion map is a placeholder, not occlusion: Z-A's eyes take 'black_msk' there, and Mega
        # Delphox's red eyes baked to solid black slits through it)
        ao = None
    emt = decode(maps.get('EmissionColorMap')) if params.get('EnableEmissionColorMap') == 'True' else None
    if shader == 'FresnelEffect' and alb and not msk and m['vec4'].get('BaseColorLayer1'):
        # (Z-A's crystal shader colours its plain white albedo by BaseColorLayer1, with no layer mask: Mega Diancie's
        # diamonds, pink in its picture, came out white. Times that colour, in linear light; materials sharing the
        # texture take the first one's)
        c = m['vec4']['BaseColorLayer1']
        px = bytearray(alb['rgba'])
        lut = [[trinity.to_srgb(trinity.TO_LIN[v] * c[q]) for v in range(256)] for q in range(3)]
        for i in range(0, len(px), 4):
            px[i], px[i + 1], px[i + 2] = lut[0][px[i]], lut[1][px[i + 1]], lut[2][px[i + 2]]
        alb = dict(alb, rgba=bytes(px))
    eye = is_eye(shader)
    layered = bool(msk) and (eye or int(params.get('NumMaterialLayer', '1') or 1) > 1 or shader == 'IkCharacter')
    toon = shader == 'IkCharacter' and not eye
    colours = [m['vec4'].get('BaseColorLayer%d' % k) for k in range(1, 5)]
    if eye and os.environ.get('SKIN_EYE_SRGB') == '1':   # (experiment: an eye's layer colours read as sRGB values, not linear)
        lin = lambda x: x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4
        colours = [tuple(lin(x) for x in c[:3]) + tuple(c[3:]) if c else None for c in colours]
    shadows = None
    if shader == 'IkCharacter':
        shadows = [m['vec4'].get('ShadowingColor')] + [m['vec4'].get('ShadowingColorLayer%d' % k) for k in range(1, 5)]
        for k in range(4):   # (a slot left black in its colour and its shadow is unused: painted, it came out black)
            col, sh = colours[k], shadows[1 + k]
            if col and tuple(col[:3]) == (0.0, 0.0, 0.0) and (not sh or tuple(sh[:3]) == (0.0, 0.0, 0.0)):
                colours[k] = None; shadows[1 + k] = None
    flags = 16 if layered else 0
    if toon:
        flags |= 64
        # (Z-A's toon light draws a lit layer brighter than its value: measured on its own icons (Mega Dragonite's
        # orange, Mega Tyranitar's green: about 1.3x in linear light), so the lit colours get that gain)
        colours = [tuple(min(1.0, x * IK_GAIN) for x in c[:3]) + (1.0,) if c else None for c in colours]
        # (a metallic layer: Z-A lights it mostly by its reflection probe, which this bake has not, so its diffuse is
        # dimmed by SKIN_METAL x its MetallicLayerN (0.3 x 0.65 on Mega Skarmory's gold) to leave the shading room:
        # at full value its gold sat at the top of the range and came out one flat, unshaded yellow in the game)
        # (since 2026-12-11 the metal is shaded by its reflection instead (flag 256, SKIN_METAL_ENV): the dim alone
        # left Skarmory's gold one flat yellow in the game, because XD's light only scales it; SKIN_METAL stays 0)
        mk = float(os.environ.get('SKIN_METAL', '0'))
        metal = [0.0] * 4
        if os.environ.get('SKIN_METAL_ENV', '1') != '0':
            for k in range(4):
                mt = m['floats'].get('MetallicLayer%d' % (k + 1), 0.0) or 0.0
                if colours[k] and mt >= 0.5:   # (its weight: full at Z-A's 0.65 and up, x SKIN_METAL_ENV)
                    metal[k] = min(1.0, float(os.environ.get('SKIN_METAL_ENV', '1')) * mt / 0.65)
            if any(metal): flags |= 256
        if mk > 0:
            for k in range(4):
                mt = m['floats'].get('MetallicLayer%d' % (k + 1), 0.0) or 0.0
                if colours[k] and mt >= 0.5:
                    colours[k] = tuple(x * (1.0 - mk * mt) for x in colours[k][:3]) + (1.0,)
    if not eye:
        flags |= 1
        if ao: flags |= 2
    elif layered and os.environ.get('SKIN_EYE_FILL', '1') != '0':
        flags |= 512   # (no albedo ring where two eye layers meet: skinbake.c)
    if os.environ.get('SKIN_FLIP_G') == '1': flags |= 8
    if os.environ.get('SKIN_DEBUG_SHADE') == '1': flags |= 32
    nuv = m['vec4'].get('UVScaleOffsetNormal')
    uv0 = m['vec4'].get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
    if nuv and nrm and tuple(round(x, 4) for x in nuv[:4]) != tuple(round(x, 4) for x in uv0[:4]):
        nuv = (nuv[0] or 1.0, nuv[1] or 1.0, nuv[2], nuv[3]); flags |= 128
    flags &= ~int(os.environ.get('SKIN_CLEAR', '0'))   # (for experiments: bake flags to leave out)
    f = m['floats']
    emis = [(0.0, 0.0, 0.0, 0.0)] * 5
    if not eye:
        ec = m['vec4'].get('EmissionColor', (1.0, 1.0, 1.0, 1.0))
        ei = f.get('EmissionIntensity', 0.0) or 0.0
        if ei > 0 and (emt or params.get('EnableEmissionColorMap') == 'True'):
            emis[0] = (ec[0], ec[1], ec[2], ei * 0.6)
        for k in range(1, 5):
            li = f.get('EmissionIntensityLayer%d' % k, 0.0) or 0.0
            lc = m['vec4'].get('EmissionColorLayer%d' % k)
            if layered and li > 0 and lc:
                emis[k] = (lc[0], lc[1], lc[2], li * 0.6)
        if any(e[3] for e in emis): flags |= 4
    elif layered:
        # (an eye lit all the time: a coloured emission layer at a strong rest value (Glimmet's and Glimmora's yellow
        # pupils, 9.0); left out with the other eyes' glow, which is a flash off at rest, they were plain black ovals)
        for k in range(1, 5):
            li = f.get('EmissionIntensityLayer%d' % k, 0.0) or 0.0
            lc = m['vec4'].get('EmissionColorLayer%d' % k)
            # (the Paradox irons' 'Eye' shader holds its coloured glow at 1.5 at rest: Iron Jugulis's pink pupils in
            # the dark visor, Iron Valiant's red, Iron Thorns' green; at the old cut of 2 they baked to flat dark)
            cut = 1.5 if shader == 'Eye' and os.environ.get('SKIN_EYE_GLOW15', '1') != '0' else 2
            if li >= cut and lc and tuple(round(x, 2) for x in lc[:3]) != (1.0, 1.0, 1.0):
                emis[k] = (lc[0], lc[1], lc[2], 0.6 * min(li, 3.0))
        if any(e[3] for e in emis): flags |= 4
    srcs = [t for t in (alb, msk, nrm, ao) if t]
    if os.environ.get('SKIN_SIZE') == 'auto':   # (1024 where the colour's source is 1024, 512 elsewhere, never upscaled)
        cs = [max((t.get('source') or (t['width'], t['height']))[:2]) for t in (alb, msk) if t]
        src = max(cs) if cs else 512
        target = 1024 if src >= 1024 else min(512, src)
    work = max([max(t['width'], t['height']) for t in srcs] + [target])
    work = min(WORK_MAX, max(work, target))
    W = H = work
    if alb and alb['width'] != alb['height']:
        W, H = (work, work * alb['height'] // alb['width']) if alb['width'] >= alb['height'] else (work * alb['width'] // alb['height'], work)
    ow, oh = max(1, W * target // work), max(1, H * target // work)
    uv = m['vec4'].get('UVScaleOffset', (1.0, 1.0, 0.0, 0.0))
    L = LIGHT
    job = bytearray(struct.pack('<6I', 0x31424B53, ow, oh, W, H, flags))
    job += struct.pack('<3f6f', *KEY, L['key_strength'], L['fill_strength'], L['ambient'], L['detail'], L['form'], L['ao'])
    job += struct.pack('<4f', uv[0] or 1.0, uv[1] or 1.0, uv[2], uv[3])
    ws, wt = m.get('_wrap', (0, 0))
    job += struct.pack('<2I', {0: 0, 1: 1, 2: 2, 3: 1}.get(ws, 0), {0: 0, 1: 1, 2: 2, 3: 1}.get(wt, 0))
    for k in range(4):
        c = colours[k] if k < len(colours) else None
        job += struct.pack('<4f', *(tuple(c[:3]) + (1.0,))) if c else struct.pack('<4f', 0, 0, 0, 0)
    for e in emis:
        job += struct.pack('<4f', *e)
    if flags & 64:
        for c in shadows:
            job += struct.pack('<4f', *(tuple(c[:3]) + (1.0,))) if c else struct.pack('<4f', 0, 0, 0, 0)
    if flags & 128:
        job += struct.pack('<4f', *nuv)
    if flags & 256:
        job += struct.pack('<4f', *metal)
    for t in (alb, msk, nrm, ao, emt):
        job += _tex_bytes(t)
    job += _tri_bytes(meshes)
    tex, info = run(bytes(job), ow, oh)
    hl = decode(maps.get('HighlightMaskMap')) if eye and params.get('EnableHighlight') == 'True' else None
    if hl and os.environ.get('SKIN_EYE_HIGHLIGHT') != 'off':
        # (the eye's shine, kept in its own mask: Fidough's eyes, all shine in the game, came out flat grey holes)
        px = bytearray(tex['rgba']); hw, hh = hl['width'], hl['height']
        for y in range(oh):
            row = (y * hh // oh) * hw
            for x in range(ow):
                a = hl['rgba'][(row + x * hw // ow) * 4]
                if a:
                    i = (y * ow + x) * 4
                    for q in range(3):
                        px[i + q] += (255 - px[i + q]) * a // 255
        tex['rgba'] = bytes(px)
    tex['source'] = alb['source'] if alb else (msk['source'] if msk else None)
    if log:
        log('  skin %s (%s%s): %dx%d from %dx%d, coverage %s, mean shade %s, flags %d' % (
            m['name'], shader, ', layers' if layered else '', ow, oh, W, H, info[0], info[1], flags))
    return tex

def bake_model(model, read_map, log=None):
    """model: trinity.load's (meshes with tangents); read_map(file) -> raw BNTX bytes. Replaces texture_data and
    shiny_texture_data, key by key, with the baked skins"""
    cache = {}
    def decode(name):
        if not name:
            return None
        if name not in cache:
            d = read_map(name)
            if not d:
                cache[name] = None
            else:
                t = bntx.textures(d)[0]
                w, h, px = bntx.decode(t, WORK_MAX)
                cache[name] = {'width': w, 'height': h, 'rgba': px, 'source': (t['width'], t['height'], t['format'])}
        return cache[name]
    target = size()
    by_mat = {}
    for mesh in model['meshes']:
        if not mesh.get('skip'):   # (a hidden prop's triangles add no shade: trinity.hidden_shapes)
            by_mat.setdefault(mesh['material'], []).append(mesh)
    for raw_key, tex_key, data_key in (('materials_raw', 'material_textures', 'texture_data'),
                                      ('rare_materials_raw', 'shiny_material_textures', 'shiny_texture_data')):
        groups = {}
        for name, key in model[tex_key].items():
            groups.setdefault(key, []).append(name)
        for key, names in groups.items():
            mats = [model[raw_key][n] for n in names if n in model[raw_key]]
            if not mats or key not in model[data_key]:
                continue
            meshes = [x for n in names for x in by_mat.get(n, [])]
            old = model[data_key][key]
            new = bake_texture(mats, meshes, decode, target, log)
            model[data_key][key] = dict(old, width=new['width'], height=new['height'], rgba=new['rgba'])
    return model

# ---- hooks ----
_installed = False

def install(log=print):
    """trinity.load bakes the skins; the converter keeps the colours (no 3DS chroma boost) and writes SKIN_SIZE"""
    global _installed
    if _installed:
        return
    _installed = True
    trinity.read_meshes = read_meshes_t
    trinity.apply_eyes = apply_eyes_moving
    orig_load = trinity.load
    orig_bake = trinity.bake
    def keep_colours(alb, mask, colours):
        # (trinity's own layer bake: only its colours are wanted now, for the IkCharacter shade mix; the skin is
        # baked again by skinbake at full size, so this one runs at the decode size trinity.load is given)
        return orig_bake(alb, mask, colours)
    def load(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, vec4_override=None, colour_variant=None):
        model = orig_load(fs, folder, model_id, 32, motion_names, layout, vec4_override, colour_variant)
        bent = bend_listed_chains(model, model_id)
        if bent and log: log('  chains hung: %s' % bent)
        def read_map(n):
            return fs.read(folder + ((layout['mdl'] + n) if layout else n))
        glow = _animated_glow(read_map, model_id)
        for mset in (model['materials_raw'], model['rare_materials_raw']):
            for m in mset.values():
                _ik_colours(m)
                _lit_glow(m, glow, log)
        bake_model(model, read_map, log)
        return model
    trinity.load = load
    trinity.bake = keep_colours
    import switch2pkx
    import convert
    convert.colour.vivid = lambda px, chroma=None, of=None: bytearray(px)
    orig_pair = switch2pkx.convert_pair
    def convert_pair(model, shiny_textures, name, out_dir, max_texture=256, log=print):
        return orig_pair(model, shiny_textures, name, out_dir, max(max_texture, size()), log)
    switch2pkx.convert_pair = convert_pair
    install_sword(log)

GLOW = float(os.environ.get('SKIN_GLOW', '0.8'))

def _animated_glow(read_map, model_id):
    """The names in the battle idle's material animation (.tracm): which materials and which emission parameters it
    drives. Its curves aren't read (the file's layout isn't the one fb.py's schema-less reader expects), only the
    names, so a glow the game pulses (Coalossal's coal) gets a fixed middle value instead of its rest value of 0"""
    import re
    for p in ('00', '20'):
        for n in ('001_battlewait01_loop', '000_defaultwait01_loop'):
            try:
                d = read_map('%s_%s%s.tracm' % (model_id, p, n))
            except Exception:
                d = None
            if d:
                return set(x.decode() for x in re.findall(rb'[A-Za-z_][A-Za-z0-9_]{2,}', d))
    return set()

def _lit_glow(m, names, log=None):
    if not names or m['name'] not in names or 'eye' in m['name'].lower():   # (an eye's glow is a flash, off at rest)
        return
    for k in range(1, 6):
        key = 'EmissionIntensityLayer%d' % k
        c = m['vec4'].get('EmissionColorLayer%d' % k)
        if key in names and not m['floats'].get(key) and c and tuple(round(x, 2) for x in c[:3]) != (1.0, 1.0, 1.0):
            m['floats'][key] = GLOW
            if log: log('  %s: layer %d glows (animated by the idle; baked at %.1f)' % (m['name'], k, GLOW))
    if 'EmissionIntensity' in names and not m['floats'].get('EmissionIntensity'):
        c = m['vec4'].get('EmissionColor')
        if c and tuple(round(x, 2) for x in c[:3]) != (1.0, 1.0, 1.0):
            m['floats']['EmissionIntensity'] = GLOW

def _ik_colours(m):
    """Z-A's toon shader's layer colours as trinity bakes them (a third of the way to their shadow colour; unused black
    slots left out), for skinbake's layers"""
    shader = m['shader'][0][0] if m['shader'] else ''
    colours = [m['vec4'].get('BaseColorLayer%d' % k) for k in range(1, 5)]
    if shader == 'IkCharacter':
        shadows = [m['vec4'].get('ShadowingColorLayer%d' % k) for k in range(1, 5)]
        for k, (col, sh) in enumerate(zip(colours, shadows)):
            if col and tuple(col[:3]) == (0.0, 0.0, 0.0) and (not sh or tuple(sh[:3]) == (0.0, 0.0, 0.0)):
                colours[k] = None
            elif col and sh:
                colours[k] = tuple(col[i] + (sh[i] - col[i]) * trinity.IK_SHADE for i in range(3)) + (1.0,)
    m['_layer_colours'] = colours

# ---- Sword / Shield (sword.py): the fallback ----
# Its maps are not read the same way: NormalMapTex is not a plain tangent-space map (all hues across it), AmbientTex's
# channels are not an occlusion map (mostly 0 in red), the eyes are an atlas the materials' animations move (Layer1,
# LyCol0Tex). So a Sword model gets the form shading from its mesh normals (no relief, no AO, no glow), its albedo
# otherwise as before, without the 3DS chroma boost.
def bake_sword(model, log=None):
    target = size()
    by_mat = {}
    for mesh in model['meshes']:
        by_mat.setdefault(mesh['material'], []).append(mesh)
    groups = {}
    for name, m in model['materials'].items():
        alb = m['maps'].get('Col0Tex')
        if alb in model['texture_data']:
            groups.setdefault(alb, []).append(name)
    for key, names in groups.items():
        t = model['texture_data'][key]
        m0 = model['materials'][names[0]]
        if model.get('_sword_eyes') and all(n in model['_sword_eyes'] for n in names):
            continue   # (an eye sheet its motions move: kept as it is, so its cells stay where the animation looks)
        if _glow_shell(model, m0, key, log):
            continue
        v = m0['values']
        mat = {'name': names[0], 'shader': [(m0['shader'], {})], 'maps': {}, 'vec4': {
            'UVScaleOffset': (v.get('ColorUVScaleU', 1.0) or 1.0, v.get('ColorUVScaleV', 1.0) or 1.0,
                              v.get('ColorUVTranslateU', 0.0) or 0.0, v.get('ColorUVTranslateV', 0.0) or 0.0)},
            'floats': {}, '_wrap': m0['wraps'].get('Col0Tex', (0, 0))}
        meshes = [x for n in names for x in by_mat.get(n, [])]
        if not any(model['materials'][n].get('_blend') for n in names):
            _sword_layer(model, names, key, log); t = model['texture_data'][key]
        dec = {'width': t['width'], 'height': t['height'], 'rgba': t['rgba'], 'source': t.get('source')}
        new = _bake_with([mat], meshes, dec, target, log)
        model['texture_data'][key] = dict(t, width=new['width'], height=new['height'], rgba=new['rgba'])
        _opaque_if_mask(model, names, key, log)
    return model

def _glow_shell(model, m, key, log=None):
    """A Sword material whose colour texture is black and is lit only by its sphere map (Galarian Rapidash's mane shell,
    PokeDefaultShaderNone with SphereMapEnable): we don't render sphere maps, so it showed as a black slab. It takes the
    sphere map's centre colour at a third of its alpha (a faint glow, or nothing where the port alpha-tests it)"""
    t = model['texture_data'][key]
    px = t['rgba']
    if not m.get('switches', {}).get('SphereMapEnable') or max(max(px[0::4]), max(px[1::4]), max(px[2::4])) > 8:
        return False
    sph = model['texture_data'].get(m['maps'].get('SphereMapTex'))
    if not sph:
        return False
    w, h = sph['width'], sph['height']
    c = [0, 0, 0]; n = 0
    for y in range(h * 3 // 8, h * 5 // 8):
        for x in range(w * 3 // 8, w * 5 // 8):
            i = (y * w + x) * 4
            for q in range(3): c[q] += sph['rgba'][i + q]
            n += 1
    c = [min(255, int(v / n)) for v in c]
    out = bytearray(px)
    for i in range(0, len(out), 4):
        out[i], out[i + 1], out[i + 2] = c
        out[i + 3] = out[i + 3] // 3 if os.environ.get('SKIN_SHELL') == 'glow' else 0   # (shown as a grey disc: hidden)
    model['texture_data'][key] = dict(t, rgba=bytes(out))
    if log: log('  %s: a glow shell (black colour, sphere-mapped): its sphere colour %s at a third of its alpha' % (m['name'], c))
    return True

def _bake_with(mats, meshes, alb, target, log):
    m = dict(mats[0]); m['maps'] = {'BaseColorMap': '__alb'}
    return bake_texture([m], meshes, lambda n: alb if n == '__alb' else None, target, log)

def install_sword(log=print):
    import sword
    if getattr(sword, '_skins', False):
        return
    sword._skins = True
    orig = sword.load
    def load(pak_path, model_id, max_texture=256, shiny=False):
        model = orig(pak_path, model_id, WORK_MAX, shiny)
        _sword_eye_iris(model, log)   # (on the raw UVs: before flip_v and the open-eye shift)
        flip_v(model['meshes'])
        _sword_blend(model, pak_path, model_id, shiny)
        _sword_eye_tracks(model, pak_path, model_id)
        shifted = open_sword_eyes(model)
        _sword_eye_pivot(model)
        if shifted and log:
            log('  eyes: %d eye meshes moved to the open-eye cell (a fixed shift: the material animation is not read)' % shifted)
        cell = os.environ.get('SKIN_EYE_CELL')   # (portraits only: 'half' or 'shut', the sheet cell each eye shows)
        if cell in ('half', 'shut') and model.get('_sword_eyes'):
            for mesh in model['meshes']:
                st = model['_eye_states'].get(mesh.get('material'))
                if st and mesh.get('uv0'):
                    cu, cv = st[cell]; mat = model['materials'][mesh['material']]['values']
                    sc = mat.get('ColorUVScaleU', 1.0) or 1.0   # (the mesh's U is before its scale)
                    mesh['uv0'] = [(u + cu / sc, v + cv) + tuple(r) for u, v, *r in mesh['uv0']]
        return bake_sword(model, log)
    sword.load = load
    _install_sword_eyes()


# ---- Sword / Shield eyes: the eye sheet's material animation ----
# A Sword Pokemon's eyes are a sheet of 2 x 4 cells (Galarian Rapidash's, Mr. Mime's, Zigzagoon's: row 0 open, row 1
# half shut, row 2 shut, row 3 another look) that its motions move by the eye material's ColorUVTranslateU/V. The
# motions' own keys are used (the faint's dazed and then shut eyes); an idle that holds the eyes still gets one blink in
# its middle (open, half, shut, half, open), as the 3DS models' do; every other motion names the eyes too (the game
# keeps a texture animation on until another names that texture); and the three eye animations the game plays by
# themselves (falling asleep, waking, a blink when idle: convert.EYE_ACTIONS) are added, as the 3DS converter does.
# The pack's texture translation is subtracted from the coordinates (convert._puff_tracks), and the converter's V runs
# the sheet's way (1 - v of the flipped mesh), so a sheet offset (u, v) is the translation (-u, -v) times EYE_SIGN.
EYE_SIGN = float(os.environ.get('SKIN_EYE_SIGN', '1'))   # (checked in game 2026-12-11: +0.25 half shut, +0.5 shut)
EYE_HALF, EYE_SHUT = 0.25, 0.5
# The motions' U keys (the sheet's other column) are left out unless SKIN_EYE_U=1: in the game a Galarian Mr. Mime
# with them showed the sheet's solid red (unused) cell in one eye now and then; the rows alone (open, half, shut and the
# fourth) are what a blink and a faint need, and every eye stays in the column it rests in.
EYE_USE_U = os.environ.get('SKIN_EYE_U', '0') == '1'
_eye_ctx = {}

def _gfbanm_tracks(d, want):
    """{(material, param): [(frame at 30 fps, value)]} of a gfbanm's keyed (not fixed) float material parameters"""
    import struct
    from fb import T
    r = T.root(d)
    info = r.table(0); step = (info.sc(2, 'I') or 30) / 30.0
    out = {}
    if not r.has(2):
        return out
    for m in r.table(2).vtables(0):
        if not want(m.str(0)):
            continue
        for v in m.vtables(2):
            typ = v.sc(1, 'B'); name = v.str(0)
            if typ == 1 or not name.startswith('ColorUVTranslate') or not v.has(2):
                continue
            t = v.table(2)
            if typ == 2:
                n, pp = t.vec(0); vals = struct.unpack_from('<%df' % n, d, pp); keys = list(enumerate(vals))
            elif typ in (3, 4):
                n, pp = t.vec(0); n2, pp2 = t.vec(1)
                fr = struct.unpack_from('<%dH' % n, d, pp) if typ == 3 else tuple(d[pp:pp + n])
                keys = list(zip(fr, struct.unpack_from('<%df' % n2, d, pp2)))
            else:
                continue
            out[(m.str(0), name)] = [(f / step, val) for f, val in keys]
    return out

def _sword_eye_tracks(model, pak_path, model_id):
    """marks a Sword model whose eye01 moves its eye sheet: model['_sword_eyes'] = {eye material: its meshes' ids as
    switch2pkx names them}; model['_eye_states'] = {material: {'half': (u, v), 'shut': (u, v)}}, the sheet offsets eye01
    shows when its V first reaches a half (0.25) and a shut (0.5) cell (each eye its own U: Mr. Mime's right eye is in
    the other column); and each motion's own keys, mot['_eye'] = {material: {'u': keys, 'v': keys}}"""
    import gfpak
    p = gfpak.GFPak(pak_path)
    is_eye = lambda n: 'eye' in n.lower()
    def read(n):
        return p.read('bin/pokemon/%s/anm/%s_%s.gfbanm' % (model_id, model_id, n))
    def per_material(tr):
        out = {}
        for (m, k), keys in tr.items():
            out.setdefault(m, {'u': [(0.0, 0.0)], 'v': [(0.0, 0.0)]})[k[-1].lower()] = keys
        return out
    try:
        e = read('eye01')
        eye = per_material(_gfbanm_tracks(e, is_eye)) if e else {}
    except Exception:
        eye = {}
    if not any(len(set(v for _f, v in t['v'])) > 1 for t in eye.values()):
        return
    def at(keys, f):
        val = keys[0][1]
        for kf, kv in keys:
            if kf <= f: val = kv
        return val
    states = {}
    for mat, t in eye.items():
        st = {}
        for name, want in (('half', 0.25), ('shut', 0.5)):
            f = next((kf for kf, kv in t['v'] if abs(kv - want) < 1e-3), None)
            st[name] = ((at(t['u'], f) if EYE_USE_U else 0.0), want)
        states[mat] = st
    meshes = {}
    for mi, mesh in enumerate(model['meshes']):
        mat = mesh.get('material') or ''
        if is_eye(mat):
            meshes.setdefault(mat, []).append('%s_%d' % (mesh['name'], mi))
    model['_sword_eyes'] = meshes
    model['_eye_states'] = {m: dict(states.get(m, {'half': (0.0, 0.25), 'shut': (0.0, 0.5)})) for m in meshes}
    madd = float(os.environ.get('SKIN_EYE_MIRROR', '0'))   # (0: checked in game 2026-12-11; with 1 a Mr. Mime's eyes rested in the sheet's other column)
    for m, st in model['_eye_states'].items():
        ws, wt = (model['materials'][m].get('wraps') or {}).get('Col0Tex') or (0, 0)
        st['mirror'] = (madd if ws == 2 else 0.0, madd if wt == 2 else 0.0)
    for kind, lst in model['motions'].items():
        for name, mot in lst:
            try:
                d = read(name)
                tr = per_material(_gfbanm_tracks(d, is_eye)) if d else {}
            except Exception:
                tr = {}
            if tr:
                mot['_eye'] = tr

def _eye_keys(pairs, last, add=0.0):
    import switch2pkx
    C = switch2pkx.C
    out, seen = [], {}
    for f, val in pairs:
        seen[int(round(f))] = val * EYE_SIGN + add
    for f in sorted(seen):
        if not out or out[-1][1] != seen[f]:
            out.append((f, seen[f]))
    if not out or out[-1][0] < last:
        out.append((last, out[-1][1] if out else add))
    return C._uv_keys(out)

def _eye_track(meshes, u, v, last, loop, mirror=(0.0, 0.0)):
    """`mirror`: added to the U and V keys of a layer wrapped MIRROR that way: HSD adds a mirrored layer's scale over
    its repeat to its translation (MakeTextureMtx), which the exporter puts in the layer's own translation but not in
    an animation's keys (convert._faces_of, Morelull's eyes); Sword's eye sheets mirror across (U)"""
    import switch2pkx
    C = switch2pkx.C
    return [C.IRMaterialTrack(material_mesh_name=mid, loop=loop, texture_uv_tracks=[C.IRTextureUVTrack(
        texture_index=0, translation_u=_eye_keys(u, last, mirror[0]), translation_v=_eye_keys(v, last, mirror[1]))])
        for mid in meshes]

def _install_sword_eyes():
    import switch2pkx
    C = switch2pkx.C
    if getattr(switch2pkx, '_sword_eyes', False):
        return
    switch2pkx._sword_eyes = True
    orig_build, orig_motions, orig_set = switch2pkx.build, switch2pkx._motions, switch2pkx.IRBoneAnimationSet
    orig_model, orig_package = switch2pkx.IRModel, switch2pkx.package_output
    def build(model, name, textures, max_texture=256, log=print, portraits=None, reuse=None):
        _eye_ctx.clear()
        if model.get('_sword_eyes'):
            _eye_ctx['meshes'] = model['_sword_eyes']; _eye_ctx['states'] = model['_eye_states']
            if reuse:
                _eye_ctx['parsed'] = reuse['motions'][0]
        try:
            return orig_build(model, name, textures, max_texture, log, portraits, reuse)
        finally:
            _eye_ctx.clear()
    def motions(model):
        out = orig_motions(model)
        if 'meshes' in _eye_ctx:
            _eye_ctx['parsed'] = out[0]
        return out
    def anim_set(name, tracks, loop, material_tracks, **kw):
        if 'meshes' in _eye_ctx and _eye_ctx.get('parsed') is not None and name[-3:-2] == 'm':
            idx = int(name[-2:]); mot = _eye_ctx['parsed'].get(idx) or {}
            last = int(mot.get('frames') or 1)
            extra = []
            for mat, ids in _eye_ctx['meshes'].items():
                st = _eye_ctx['states'][mat]; hu, hv = st['half']; su_, sv_ = st['shut']
                own = (mot.get('_eye') or {}).get(mat)
                if os.environ.get('SKIN_EYE_TEST'):   # (a test pack: every motion holds this V offset)
                    u, v = [(0, float(os.environ.get('SKIN_EYE_TEST_U', '0')))], [(0, float(os.environ['SKIN_EYE_TEST']))]
                elif own:
                    u, v = (own['u'] if EYE_USE_U else [(0, 0.0)]), own['v']
                elif idx in C.IDLE_SLOTS and last >= 12:
                    mid = last // 2
                    u = [(0, 0.0), (mid - 2, hu), (mid, su_), (mid + 3, hu), (mid + 5, 0.0)]
                    v = [(0, 0.0), (mid - 2, hv), (mid, sv_), (mid + 3, hv), (mid + 5, 0.0)]
                elif idx in switch2pkx.KIND_INDEX['faint']:
                    sh = int(last * 0.35)
                    u, v = [(0, 0.0), (sh, hu), (sh + 2, su_)], [(0, 0.0), (sh, hv), (sh + 2, sv_)]
                else:
                    u, v = [(0, 0.0)], [(0, 0.0)]
                extra += _eye_track(ids, u, v, last, loop, st.get('mirror', (0.0, 0.0)))
            material_tracks = list(material_tracks) + extra
        return orig_set(name=name, tracks=tracks, loop=loop, material_tracks=material_tracks, **kw)
    def ir_model(name, bones, meshes, bone_animations, **kw):
        if 'meshes' in _eye_ctx and bones:
            b0 = bones[0]; refs = []
            cell = lambda mat, at: (_eye_ctx['states'][mat]['half'] if at == C.HALF_SHUT else
                                    _eye_ctx['states'][mat]['shut'] if at == C.SHUT else (0.0, 0.0))
            for k, action in enumerate(C.EYE_ACTIONS):
                last = action[-1][0]
                hold = lambda rest: [[C.IRKeyframe(frame=float(f), value=float(x), interpolation=C.Interpolation.LINEAR)
                                      for f in (0, last)] for x in rest]
                still = C.IRBoneTrack(bone_name=b0.name, bone_index=0, rotation=hold(b0.rotation), location=hold(b0.position),
                                      scale=hold(b0.scale), rest_local_matrix=b0.local_matrix, rest_rotation=b0.rotation,
                                      rest_position=b0.position, rest_scale=b0.scale, end_frame=float(last))
                refs.append(len(bone_animations))
                bone_animations = list(bone_animations) + [orig_set(
                    name='%s_%s' % (name, ('sleep', 'wake', 'blink')[k]), tracks=[still], loop=False,
                    material_tracks=[t for mat, ids in _eye_ctx['meshes'].items() for t in _eye_track(
                        ids, [(f, cell(mat, at)[0]) for f, at in action], [(f, cell(mat, at)[1]) for f, at in action], last, False,
                        _eye_ctx['states'][mat].get('mirror', (0.0, 0.0)))])]
            _eye_ctx['refs'] = refs
        return orig_model(name=name, bones=bones, meshes=meshes, bone_animations=bone_animations, **kw)
    def package(dat, fname, a, log_, shiny_params=None, pkx_header=None):
        if _eye_ctx.get('refs') and pkx_header is not None:
            pkx_header.colo_part_anim_refs = list(_eye_ctx['refs'])
        return orig_package(dat, fname, a, log_, shiny_params=shiny_params, pkx_header=pkx_header)
    switch2pkx.build, switch2pkx._motions, switch2pkx.IRBoneAnimationSet = build, motions, anim_set
    switch2pkx.IRModel, switch2pkx.package_output = ir_model, package

def _sword_eye_pivot(model):
    """A Sword eye sheet's ColorUVScaleU (2: the sheet is two columns) scales about the texture's middle, not its edge:
    u' = su * (u - 0.5) + 0.5, and the sheet's mirrored wrap folds both eyes into its first column (the right eye
    mirrored). The converter writes u * su + tu, so tu gets 0.5 * (1 - su). Scaled from the edge, every one of the 41
    Sword eye meshes reached across both columns (one eye in the open-eye column, the other in the sheet's spare one:
    a Galarian Mr. Mime fainted with a solid red eye in the game); about the middle, all 41 stay in the first column."""
    for name, m in model['materials'].items():
        if 'eye' not in (m['maps'].get('Col0Tex') or '').lower():
            continue
        v = m['values']; su = v.get('ColorUVScaleU', 1.0) or 1.0
        if su != 1.0 and not m.get('_pivoted'):
            v['ColorUVTranslateU'] = (v.get('ColorUVTranslateU') or 0.0) + 0.5 * (1.0 - su)
            m['_pivoted'] = True

def _wrap01(x, mode):
    if mode == 2:   # mirror
        x = x % 2.0
        return 2.0 - x if x > 1.0 else x
    if mode == 1:
        return min(max(x, 0.0), 1.0 - 1e-6)
    return x % 1.0

def _sword_eye_iris(model, log=None):
    """Twelve Sword models (Mr. Rime, Galarian Mr. Mime, Zigzagoon, Linoone, Farfetch'd, Obstagoon, Sirfetch'd, Nickit,
    Thievul, Sizzlipede, Centiskorch, Grapploct) draw the open eye as a see-through hole in the eye sheet's open cell
    and the iris and pupil in a second layer (Layer1, LyCol0Tex '*_Iris_lyc', Layer1UVScale 4) that shows through it
    (the half-shut and shut cells are opaque and draw their own iris). The converter draws one texture, so without this
    the open eye was empty (Mr. Rime: bare face; Mr. Mime: black). Here each eye mesh is rasterized into its resting cell
    (the open-eye row, column 0) sampling the layer at the mesh's own UV (Layer1UVScale/Translate from the edge, not the
    middle: checked against every sheet's drawn half-shut iris), and that is laid under the colour by the colour's alpha
    in the four cells of column 0. Only '*_Iris_lyc' layers: Alcremie's eye layer is its cream colours, not an iris.
    SKIN_EYE_IRIS=0 leaves the sheets as they are. Raw (unflipped) mesh UVs."""
    import math
    if os.environ.get('SKIN_EYE_IRIS', '1') == '0':
        return
    td = model['texture_data']
    sheets = {}
    for mesh in model['meshes']:
        mt = model['materials'].get(mesh.get('material'))
        if not mt or not mesh.get('uv0'):
            continue
        col = mt['maps'].get('Col0Tex') or ''; ly = mt['maps'].get('LyCol0Tex') or ''
        if 'eye' in col.lower() and 'iris' in ly.lower() and mt['switches'].get('Layer1Enable') and col in td and ly in td:
            sheets.setdefault(col, []).append((mesh, mt, ly))
    for col, lst in sheets.items():
        t = td[col]; W, H = t['width'], t['height']; CW, CH = W // 2, H // 4
        cell = [None] * (CW * CH)
        for mesh, mt, ly in lst:
            L = td[ly]; lw, lh = L['width'], L['height']; lr = L['rgba']
            v = mt['values']
            su = v.get('ColorUVScaleU', 1.0) or 1.0; sv = v.get('ColorUVScaleV', 1.0) or 1.0
            tu = v.get('ColorUVTranslateU') or 0.0; tv = v.get('ColorUVTranslateV') or 0.0
            lsu = v.get('Layer1UVScaleU', 1.0) or 1.0; lsv = v.get('Layer1UVScaleV', 1.0) or 1.0
            ltu = v.get('Layer1UVTranslateU') or 0.0; ltv = v.get('Layer1UVTranslateV') or 0.0
            wr = mt.get('wraps') or {}
            cws = wr.get('Col0Tex', (0, 0))[0]; lws, lwt = wr.get('LyCol0Tex', (0, 0))
            uv = mesh['uv0']
            S = [su * (u - 0.5) + 0.5 + tu for u, _v in uv]
            Y = [1.0 - (sv * (q - 0.5) + 0.5 + tv) for _u, q in uv]
            ym = sum(Y) / len(Y); Y = [y - math.floor(ym) for y in Y]
            ym = sum(Y) / len(Y); rs = math.floor(ym * 4) / 4; Y = [y - rs for y in Y]
            LU = [lsu * u + ltu for u, _v in uv]; LV = [1.0 - (lsv * q + ltv) for _u, q in uv]
            for tri in mesh['triangles']:
                k = math.floor(sum(S[i] for i in tri) / 3)
                xs = [(S[i] - k) if (cws != 2 or k % 2 == 0) else (k + 1 - S[i]) for i in tri]
                px = [x * W for x in xs]; py = [Y[i] * H for i in tri]
                lu = [LU[i] for i in tri]; lv = [LV[i] for i in tri]
                d = (py[1] - py[2]) * (px[0] - px[2]) + (px[2] - px[1]) * (py[0] - py[2])
                if abs(d) < 1e-9:
                    continue
                for yy in range(max(0, int(math.floor(min(py)))), min(CH - 1, int(math.ceil(max(py)))) + 1):
                    cy = yy + 0.5
                    for xx in range(max(0, int(math.floor(min(px)))), min(CW - 1, int(math.ceil(max(px)))) + 1):
                        cx = xx + 0.5
                        a = ((py[1] - py[2]) * (cx - px[2]) + (px[2] - px[1]) * (cy - py[2])) / d
                        b = ((py[2] - py[0]) * (cx - px[2]) + (px[0] - px[2]) * (cy - py[2])) / d
                        c = 1 - a - b
                        if a < -0.02 or b < -0.02 or c < -0.02:
                            continue
                        u_ = _wrap01(a * lu[0] + b * lu[1] + c * lu[2], lws)
                        v_ = _wrap01(a * lv[0] + b * lv[1] + c * lv[2], lwt)
                        j = (min(lh - 1, int(v_ * lh)) * lw + min(lw - 1, int(u_ * lw))) * 4
                        cell[yy * CW + xx] = lr[j:j + 3]
        out = bytearray(t['rgba']); n = 0
        for row in range(4):
            for yy in range(CH):
                for xx in range(CW):
                    c = cell[yy * CW + xx]
                    i = ((row * CH + yy) * W + xx) * 4
                    if c is None or out[i + 3] == 255:
                        continue
                    a = out[i + 3] / 255.0
                    for q in range(3):
                        out[i + q] = int(c[q] * (1 - a) + out[i + q] * a + 0.5)
                    out[i + 3] = 255; n += 1
        td[col] = dict(t, rgba=bytes(out))
        if log: log('  %s: iris layer %s laid under the open eye (%d texels)' % (col, lst[0][2], n))

def _sword_blend(model, pak_path, model_id, shiny):
    """each Sword material's field 6 (sword.read_model doesn't read it): 5 on the see-through ones (Rapidash's mane
    shell, ghosts' auras), absent on the rest. A material without it whose colour texture has a graded alpha uses that
    alpha as a mask (Galarian Ponyta's and Rapidash's manes, Galarian Mr. Mime's eyes), not as opacity"""
    import struct, gfpak
    from fb import T
    try:
        d = gfpak.GFPak(pak_path).read('bin/pokemon/%s/mdl/%s%s.gfbmdl' % (model_id, model_id, '_rare' if shiny else ''))
        r = T.root(d)
        for m in r.vtables(6):
            f6 = struct.unpack_from('<I', d, m.pos + m.off(6))[0] if m.has(6) else 0
            if m.str(0) in model['materials']:
                model['materials'][m.str(0)]['_blend'] = f6
    except Exception:
        pass

def _sword_layer(model, names, key, log=None):
    """Layer1 (LyCol0Tex at Layer1UVScale) laid over the colour where the colour texture's graded alpha says; SKIN_LAYER
    picks the mask: 'a' the colour's alpha, 'ia' one minus it, 'off' none"""
    mode = os.environ.get('SKIN_LAYER', 'a')
    m0 = model['materials'][names[0]]
    ly = m0['maps'].get('LyCol0Tex')
    if mode == 'off' or not m0['switches'].get('Layer1Enable') or ly not in model['texture_data'] or \
            any('eye' in n.lower() for n in names):   # (an eye's layer 1 is the atlas its animation moves)
        return
    t = model['texture_data'][key]; L = model['texture_data'][ly]
    a = t['rgba'][3::4]
    if sum(1 for x in a if 5 < x < 250) < len(a) * 0.05:
        return
    v = m0['values']; su = v.get('Layer1UVScaleU', 1.0) or 1.0; sv = v.get('Layer1UVScaleV', 1.0) or 1.0
    w, h = t['width'], t['height']; lw, lh = L['width'], L['height']
    out = bytearray(t['rgba'])
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 4
            k = out[i + 3] / 255.0
            if mode == 'ia': k = 1 - k
            lx = int(((x + 0.5) / w * su) % 1.0 * lw); lyy = int(((y + 0.5) / h * sv) % 1.0 * lh)
            j = (lyy * lw + lx) * 4
            for q in range(3):
                out[i + q] = int(out[i + q] * (1 - k) + L['rgba'][j + q] * k + 0.5)
    model['texture_data'][key] = dict(t, rgba=bytes(out))
    if log: log('  %s: layer 1 %s laid over (mask %s, U x%g)' % (key, ly, mode, su))

def _opaque_if_mask(model, names, key, log=None):
    t = model['texture_data'][key]
    if any(model['materials'][n].get('_blend') for n in names) or any('eye' in n.lower() for n in names):
        return
    a = t['rgba'][3::4]
    graded = sum(1 for x in a if 5 < x < 250)
    if graded >= len(a) * 0.05:
        out = bytearray(t['rgba']); out[3::4] = b'\xff' * (len(out) // 4)
        model['texture_data'][key] = dict(t, rgba=bytes(out))
        if log: log('  %s: its alpha is a mask, not opacity: made opaque' % key)

def open_sword_eyes(model):
    """Sword's eye textures are a 2 x 4 sheet of expressions, and the models' own eye UVs point at its bottom row (the
    X, closed or fainted cells); the game moves them to the open eye (row 0, column 0) by a material animation, which
    sword.read_motion doesn't read. A fixed shift instead: each eye vertex's V by -floor((v mod 1) * 4) / 4. Only for
    materials whose colour texture is the eye sheet (its name says Eye); returns the meshes moved"""
    import math
    n = 0
    eyes = {name for name, m in model['materials'].items() if 'eye' in (m['maps'].get('Col0Tex') or '').lower()}
    for mesh in model['meshes']:
        if mesh['material'] not in eyes or not mesh['uv0']:
            continue
        # (by the mesh's mean V, so an eye whose corner sits on a row's edge moves whole)
        mv = sum(v for _u, v in mesh['uv0']) / len(mesh['uv0'])
        shift = math.floor((mv % 1.0) * 4) / 4
        mesh['uv0'] = [(u, v - shift) for u, v in mesh['uv0']]
        n += 1
    return n
