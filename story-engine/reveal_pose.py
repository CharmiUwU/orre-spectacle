"""Keep the fins and tails above the battlefield during Mega cries."""
import math
import re

DRAGALGE = 'pm0710_51_00'
MEOWSTIC = 'pm0734_51_00'


def install():
    # Called once in each isolated export process, before the skin baker.
    import trinity, skinbake, run_trinity
    load, glow = trinity.load, skinbake._animated_glow
    see_through = run_trinity.see_through

    # The two stages share a model in this single-model export worker.
    current = None

    def named(fs, folder, model_id, max_texture=256, motion_names=None, *args, **kwargs):
        nonlocal current
        current = model_id
        # Dragalge uses the swimming set. Without it the generic fallback
        # assigns the ranged attack to physical and the contact attack to special.
        if model_id == DRAGALGE and motion_names is None:
            motion_names = {}
            for kind, names in trinity.BATTLE.items():
                extras = ['+'.join('10' + part[2:] for part in n.split('+'))
                          for n in names if n.startswith('00')]
                motion_names[kind] = list(names) + [x for x in extras if x not in names]
        return load(fs, folder, model_id, max_texture, motion_names, *args, **kwargs)

    def animated(read, mid):
        names = glow(read, mid)
        if mid != DRAGALGE or names:
            return names
        data = read(mid + '_10001_battlewait01_loop.tracm')
        return set(x.decode() for x in re.findall(rb'[A-Za-z_][A-Za-z0-9_]{2,}', data or b''))

    def prepare(model, fs, folder, layout=None):
        mid = current
        if mid == DRAGALGE:
            _lift(model, 160.0)
        elif mid == MEOWSTIC:
            _lift(model, 47.0)
            _ramp(model, {'faint': [(14, 0), (28, 12), (36, 8), (44, 0), (52, 0), (68, 19.5)]})
        result = see_through(model, fs, folder, layout)
        if mid == DRAGALGE:
            result.extend(_solid_orbs(model, dict(shell='body_b_02', core='body_b_03',
                                                 d=30, alpha=0.45, core_alpha=0.95, flat=True)))
        return result

    trinity.load = named
    skinbake._animated_glow = animated
    run_trinity.see_through = prepare


def _children(model):
    skeleton = model['skeleton']
    names = {b['name'] for b in skeleton}
    roots = {b['name'] for b in skeleton
             if b['parent'] not in names or b['parent'] == b['name']}
    return {b['name'] for b in skeleton if b['parent'] in roots} - roots or roots


def _shift(animations, bones, delta):
    for _, motion in animations:
        for name, bone in motion['bones'].items():
            if name in bones and bone['tracks'][7]:
                bone['tracks'][7] = [(f, v + delta(f), slope)
                                     for f, v, slope in bone['tracks'][7]]


def _lift(model, lift):
    # Bind pose, mesh positions and animation translations must move together.
    bones = _children(model)
    for b in model['skeleton']:
        if b['name'] in bones:
            x, y, z = b['translation']
            b['translation'] = (x, y + lift, z)
    for mesh in model['meshes']:
        mesh['positions'] = [(x, y + lift, z) for x, y, z in mesh['positions']]
    for animations in model['motions'].values():
        _shift(animations, bones, lambda f: lift)


def _ramp(model, ramp):
    # During Meowstic's faint, both tails drop further than in its idle pose.
    bones = _children(model)
    for kind, points in ramp.items():
        def extra(f):
            if f < points[0][0]:
                return 0.0
            for (f0, v0), (f1, v1) in zip(points, points[1:]):
                if f <= f1:
                    return v0 + (v1-v0) * (f-f0) / (f1-f0)
            return points[-1][1]
        _shift(model['motions'].get(kind, []), bones, extra)


def _ray_tri(p, d, A, B, C):
    e1 = [B[i] - A[i] for i in range(3)]; e2 = [C[i] - A[i] for i in range(3)]
    h = [d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]]
    a = sum(e1[i] * h[i] for i in range(3))
    if abs(a) < 1e-12: return None
    f = 1.0 / a; s = [p[i] - A[i] for i in range(3)]
    u = f * sum(s[i] * h[i] for i in range(3))
    if u < 0 or u > 1: return None
    q = [s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]]
    v = f * sum(d[i] * q[i] for i in range(3))
    if v < 0 or u + v > 1: return None
    t = f * sum(e2[i] * q[i] for i in range(3))
    return (t, u, v) if t > 0 else None


def _solid_orbs(model, opt):
    """Bake the coloured core into the shell so both renderers keep it opaque.

    Rasterize each shell triangle in UV space and project a horizontal ray
    through each texel into the core. Preserve the rare texture independently.
    """
    shell, core = opt['shell'], opt['core']; d = float(opt.get('d', 30)); a_sh = opt.get('alpha')
    core_alpha = float(opt.get('core_alpha', 0.95))
    smat = model['materials'].get(shell)
    if smat is None: return ['solid orbs: no %s' % shell]
    out = []
    # the core's triangles (positions, uvs) and its textures (normal, shiny)
    ctris = []
    for me in model['meshes']:
        if me['material'] == core:
            P, UV = me['positions'], me['uv0']
            for t in me['triangles']:
                ctris.append(([P[i] for i in t], [UV[i] for i in t], me))
    sets = [(model['texture_data'], model['material_textures']), (model.get('shiny_texture_data') or {}, model.get('shiny_material_textures') or {})]
    for which, (td, mt) in zip(('n', 's'), sets):
        skey, ckey = mt.get(shell), mt.get(core)
        if not skey or skey not in td: continue
        st, ct = td[skey], td.get(ckey)
        W, H = st['width'], st['height']
        src = bytes(st['rgba']); px = bytearray(src)
        def sample(t, u, v):
            w, h = t['width'], t['height']; x = min(w - 1, int((u % 1.0) * w)); y = min(h - 1, int((v % 1.0) * h)); i = (y * w + x) * 4
            return t['rgba'][i:i + 4]
        nhit = nsh = 0
        cover = bytearray(W * H)
        for me in model['meshes']:
            if me['material'] != shell: continue
            P, N, UV = me['positions'], me['normals'], me['uv0']
            for tri in me['triangles']:
                pts = [(UV[i][0] % 1.0 * W, UV[i][1] % 1.0 * H) for i in tri]
                xs = [q[0] for q in pts]; ys = [q[1] for q in pts]
                (x0, y0), (x1, y1), (x2, y2) = pts
                den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
                if abs(den) < 1e-12 or max(xs) - min(xs) > W / 2: continue
                for y in range(max(0, int(min(ys)) - 1), min(H, int(max(ys)) + 2)):
                    for x in range(max(0, int(min(xs)) - 1), min(W, int(max(xs)) + 2)):
                        cx, cy = x + 0.5, y + 0.5
                        l0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den
                        l1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den
                        l2 = 1 - l0 - l1
                        if min(l0, l1, l2) < -0.05: continue
                        j = y * W + x
                        inside = min(l0, l1, l2) >= 0
                        if cover[j] == 2 or (cover[j] == 1 and not inside): continue
                        cover[j] = 2 if inside else 1
                        p = [l0 * P[tri[0]][k] + l1 * P[tri[1]][k] + l2 * P[tri[2]][k] for k in range(3)]
                        n = [l0 * N[tri[0]][k] + l1 * N[tri[1]][k] + l2 * N[tri[2]][k] for k in range(3)]
                        if opt.get('flat'):   # (seen from the side, as the battle cameras see it: the ray runs level)
                            n = [n[0], 0.0, n[2]]
                        ln = math.sqrt(sum(q * q for q in n)) or 1.0; m = [-q / ln for q in n]
                        best = None
                        for (A, B, C), cuv, _me in ctris:
                            r = _ray_tri(p, m, A, B, C)
                            if r and r[0] <= d and (best is None or r[0] < best[0]): best = (r[0], r[1], r[2], cuv)
                        i = j * 4
                        sc = src[i:i + 3]; sa = (a_sh if a_sh is not None else src[i + 3] / 255.0)
                        if best and ct:
                            _t, u, v, cuv = best
                            cu = (1 - u - v) * cuv[0][0] + u * cuv[1][0] + v * cuv[2][0]
                            cv = (1 - u - v) * cuv[0][1] + u * cuv[1][1] + v * cuv[2][1]
                            cc = sample(ct, cu, cv)
                            col = [sc[k] * sa + cc[k] * core_alpha * (1 - sa) + sc[k] * (1 - core_alpha) * (1 - sa) for k in range(3)]
                            nhit += 1
                        else:
                            col = list(sc); nsh += 1
                        for k in range(3): px[i + k] = max(0, min(255, int(col[k] + 0.5)))
        px[3::4] = b'\xff' * (W * H)
        td[skey] = dict(st, rgba=bytes(px))
        out.append('solid orbs %s (%s): %d texels over the core, %d shell only, alpha 255' % (shell, which, nhit, nsh))
    smat['translucent'] = False; smat.pop('alpha', None)
    dropped = []
    for me in model['meshes']:
        if me['material'] == core:
            me['skip'] = True; dropped.append(me.get('shape') or me['name'])
    out.append('solid orbs: %s opaque, core meshes left out: %s' % (shell, dropped))
    return out
