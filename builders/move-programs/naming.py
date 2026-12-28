"""Names for the numbers a vertex program hands to its pixel program.

A program does not say what its outputs are. It is run on random particles (rig.py) and every output is compared with everything the
effect system can work out (formulas.py); what fits in several runs, and in other emitters with the same pixel program, is its name."""
import collections

import numpy as np

import formulas as law
import ribbons
import rig


def tones(t):
    """colour and alpha of both colours; children take their parent's as a factor"""
    e, B, p, d = t.e, t.B, t.p, t.d
    if 'tones' in p:                                        # a ribbon: the game works its colours out
        return [p['tones'][i][:, part] * d['c%d' % i][part] for i in (0, 1) for part in (slice(3), 3)]
    out, r0 = [], p['rnd'][:, 0]
    for i, w in ((0, 0), (1, 2)):
        if e['color']['color%d_type' % i] == 3:             # one of the keys by chance
            c = B.f(law.KEYS[w], 32).reshape(8, 4)[np.clip((r0 * B.i(96 + 4 * w)).astype(int), 0, 7), :3]
        else:
            c = law.curve(B, w, p['age'], p['life'], r0)
        out += [c * d['c%d' % i][:3] * B.f(944), law.curve(B, w + 1, p['age'], p['life'], r0)[:, 0] * d['c%d' % i][3]]
    inherit = e['inherit']
    if 'sysColor0Attr' in t.inputs:
        out[0] = out[0] * p['c0'][:, :3] if inherit['color0'] else out[0]
        out[1] = out[1] * p['c0'][:, 3] if inherit['alpha0'] else out[1]
    if 'sysColor1Attr' in t.inputs and inherit['color1']:   # one switch for the colour and its alpha
        out[2], out[3] = out[2] * p['c1'][:, :3], out[3] * p['c1'][:, 3]
    return out


def coordinates(t, normal):
    """the picture coordinates of the three slots"""
    e, B, p, out = t.e, t.B, t.p, []
    for s in range(3):
        anim = e['tex_anim'][s]
        if 'strip' in p:
            out.append(ribbons.uv(B, s, p, anim))
            continue
        if e['samplers'][s]['sphere_map']:
            base = law.sphere(t.v['view'], t.W, normal)
        else:
            base = p['uv'][:, 2 * (anim['uv_channel'] == 1):][:, :2] if t.mesh else p['corner']
        base = law.tiled(B, e, s, base, p, t.d)
        out.append(law.uv(B, s, base, t.mesh, p['age'], p['life'], p['rnd'], anim))
    return out


def lit(N, L):
    """the light on a surface, never under 0.3"""
    return np.clip(np.maximum(-(N @ (L / np.linalg.norm(L))), 0.3), 0, 1)


def quantities(t):
    """({name: its value for each particle}, in the order in which a name is preferred; the particles that count)"""
    e, B, p, d, v, n = t.e, t.B, t.p, t.d, t.v, t.n
    Q = {'1': np.ones(n), '0': np.zeros(n)}

    def three(name, a):
        for i in range(3):
            Q[name + '.' + 'xyz'[i]] = a[:, i]

    def direction(a):
        return law.direction(B, e, p, d, v, t.C, a)
    N = p['nor'] if 'strip' in p else direction(p['nor'].astype(np.float64))
    where = coordinates(t, N)
    for s in range(3):
        used = e['samplers'][s]['texture_id'] != 2 ** 64 - 1
        Q['uv%d.x' % s], Q['uv%d.y' % s] = where[s].T if used else np.zeros((2, n))
    C0, A0, C1, A1 = tones(t)
    three('C0', C0)
    three('C1', C1)
    Q['A0'], Q['A1'] = A0, A1
    three('param', law.curve(B, 5, p['age'], p['life'], p['rnd'][:, 0]))
    clip = t.out['result_position'].astype(float)
    centre = np.c_[t.C, np.ones(n)] @ v['screen'].T
    z = centre[:, 2] / centre[:, 3]
    away = law.distance(z * 0.5 + 0.5 if t.older else z, v['near'], v['far'])
    fade = np.full(n, d['fade'])
    if 'strip' in p:
        fade = fade * p['along']
    elif e['fluc']['alpha']:
        fade = fade * law.wave(B, 0, p['age'], p['rnd'][:, 0])
    fade = law.fades(B, e, fade, away)
    Q['fade'], Q['fade '] = fade, law.fresnel(B, N, law.unit(v['eye'] - t.W)) * fade      # some programs have the fresnel in it
    three('N', N)
    P = p['col'] if 'sysVertexColor0Attr' in t.inputs else np.ones((n, 4))
    Q['P.w'] = P[:, 3]
    three('P', P)
    up = 1 if t.older else -1                               # Sword's programs follow the other clip space: y up, depth -1 .. 1
    Q['scr.x'], Q['scr.y'], Q['scr.w'] = (clip[:, 0] + clip[:, 3]) / 2, (up * clip[:, 1] + clip[:, 3]) / 2, clip[:, 3]
    Q['scr.z'] = (clip[:, 2] + clip[:, 3]) / 2 if t.older else clip[:, 2]
    three('worldPos', t.W)
    Q['lit(light)'], Q['lit(sun)'] = lit(N, t.K[:3]), lit(N, rig.SUN)
    Q['back(sun)'] = np.clip(N @ law.unit(rig.SUN), 0, 1)
    own = [direction(np.tile(np.eye(3)[i], (n, 1))) for i in range(3)]
    three('axisX', own[0])
    three('axisY', own[1])
    if not t.mesh:                                          # a lit card bulges
        bulge = own[2] + p['corner'][:, :1] * own[0] - p['corner'][:, 1:2] * own[1]
        three('dome', bulge)
        Q['dlit(light)'] = lit(law.unit(bulge), t.K[:3])
    Q['t'], Q['age'] = p['age'] / p['life'], p['age']
    for i in range(4):
        Q['r.' + 'xyzw'[i]] = p['rnd'][:, i]
    return Q, (clip[:, 3] > 0.6) & (away > 0.6) & (clip[:, 2] < 1.01 * clip[:, 3])      # in front of the camera, and not thrown away


def fitting(emitter, seed):
    """{(number of an output, part): {name: difference}} of every quantity that fits, in one run"""
    t = (ribbons.Trial if emitter.ribbon else rig.Trial)(emitter, seed)
    Q, good = quantities(t)
    out = {}
    for k, x in t.out.items():
        if not k.startswith('result_attrib_'):
            continue
        for c in range(4):
            y, fits = x[:, c].astype(float), {}
            for name, z in Q.items():
                off = np.abs(y - z)[good] / (1 + np.abs(z)[good])
                off = np.sort(off[~np.isnan(off)])
                worst = max(1e-6, float(off[-3]) if len(off) > 8 else 9.)      # one or two particles may stand behind the camera
                if worst < 1e-3:
                    fits[name.strip()] = min(worst, fits.get(name.strip(), 9))
            out[k.split('_')[2], 'xyzw'[c]] = fits
    return out


def names(first, others):
    """{(output, part): name} of a pixel program, from three runs of one emitter and one of each other"""
    seed = int(first.vertex_id, 16) % (1 << 32)
    runs = [fitting(first, (seed + 7919 * i) % (1 << 32)) for i in range(3)]
    runs += [fitting(other, (seed + 17) % (1 << 32)) for other in others]
    fits = {}
    for k in runs[0]:
        common = [n for n in runs[0][k] if all(n in x.get(k, ()) for x in runs[1:])]
        if not common:                                      # one emitter knows it otherwise: what fits most of them
            count = collections.Counter(n for x in runs for n in x.get(k, ()))
            common = [n for n, c in count.items() if c >= 0.7 * len(runs)]
        off = {n: max(x[k].get(n, 0) for x in runs if k in x) for n in common}
        fits[k] = [n for n in common if off[n] <= 3 * min(off.values())]
    out = {k: found[0] for k, found in fits.items() if found}
    for slot, at in {(k[0], i) for k in fits for i in (0, 1)}:      # an axis stays whole, even if a part of it is always 0 or 1
        parts = [(slot, c) for c in 'xyzw'[at:at + 3]]
        for axis in ('axisX', 'axisY'):
            if all(axis + '.' + c in fits.get(k, ()) for k, c in zip(parts, 'xyz')):
                out.update({k: axis + '.' + c for k, c in zip(parts, 'xyz')})
    return out
