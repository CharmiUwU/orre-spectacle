"""A flinch that leaves the floor comes down again before it lingers.

install() wraps the converter's sampler, outside the steps module, and only moves the hurt motion's height. The converter
draws the hurt motion out to 84 frames: up to its strongest pose at its own speed, then it lingers there for one to two
seconds, then the rest at half speed (convert._hit_timeline). Where the game's flinch is a hop, that pose is in the air, and
the Pokemon hangs there. Here everything stays as it is up to the strongest pose. From there on the body falls (9.81 m/s2)
until its lowest drawn point is on the floor (as low as in the idle, where that is higher), and stays down while it lingers
and rocks in that pose. Of the rest only what goes higher than where the lingering ended still leaves the floor. The last
frame is the clip's own, so the idle follows as before. Only the height of the joints on the root changes, no joint turns
otherwise: the flinch is as strong as it was.

Only for looks that stand: lowest point less than NEAR body heights over the floor in STAND of the idle's frames, or named in
HOPS; and only if the hurt motion hangs more than SEE body heights over it in the middle of the lingering, or for LONG frames
of it. Every other look comes out byte for byte as without this module.
"""
from dataclasses import replace

import numpy as np

import steps
import steps_src as Q

NEAR, STAND, SEE, LONG = .03, .75, .02, 10
FALL = 9.81 / 30 ** 2  # (metres a frame, each frame: 30 frames a second)
# (in the air for most of the idle, but no flyers)
HOPS = {'pm0298_00_00': 'Azurill bounces on its tail', 'pm0325_00_00': 'Spoink bounces on its spring'}
LEAVE = {'pm0725_51_00': 'Mega Greninja hangs from its spinning star, only the tongue reaches the floor',
         'pm0491_51_00': 'Mega Darkrai drifts, a wisp of it touches the floor'}


def values(rig, tracks, frames):
    """scales, turns, places (joints, frames, 3) of a sampled motion at its whole frames, as they are written"""
    t = np.arange(frames, dtype=float)
    V = [np.repeat(r[:, None], frames, 1) for r in rig.stand]
    for tr in tracks:
        for g, kind in enumerate(steps.KINDS):
            for c, keys in enumerate(getattr(tr, kind)):
                if keys:
                    V[g][tr.bone_index, :, c] = np.interp(t, [k.frame for k in keys], [k.value for k in keys])
    return V


def lowest(rig, V, shown, some=slice(None)):
    """height of the lowest drawn point in the frames `some`, and the body's height in the first of them"""
    P = rig.place(Q.world(V[0][:, some], Q.turn(Q.quat(V[1][:, some])), V[2][:, some], rig.parent))[:, :, 1]
    v = shown[some]
    v = np.where(v.any(1)[:, None], v, True)
    return np.where(v, P, np.inf).min(1), float(np.where(v, P, -np.inf)[0].max() - np.where(v, P, np.inf)[0].min())


def stretch(C, line):
    """the frames of the strongest pose and of the end of the lingering, from the converter's own numbers
    (_hit_timeline)"""
    n = len(line)
    peak = next((i for i, f in enumerate(line) if f != int(f)), n) - 1
    rest = line[-1] - peak
    after = n - 1 - peak
    linger = min(C.HIT_LINGER, rest / 4)
    return peak, peak + after - min(round((rest - linger) / C.HIT_RECOVER_SPEED + C.HIT_RAMP / 2), after * 2 // 3)


def drop(lift, peak, end, near):
    """how much lower the body has to be, frame by frame; lift: its height over the floor, peak: the strongest pose,
    end: of the lingering"""
    n = len(lift)
    k = np.arange(n, dtype=float) - peak
    to = np.maximum(0.0, max(0.0, lift[peak]) - FALL * k * k / 2)
    # (a hop that goes on after the lingering starts from the floor)
    to[end:] = np.maximum(to[end:], np.maximum(0.0, lift[end:] - max(0.0, lift[end])))
    if abs(lift[-1]) < near:
        x = np.clip((np.arange(n) - end) / max(1, n - 1 - end), 0, 1)
        to = to + lift[-1] * x * x * (3 - 2 * x)
    out = np.maximum(0.0, lift - to)
    out[:peak + 1] = 0
    return out


def lower(C, keys, stand, d):
    """a joint's height less d at every frame, held and bent gaps kept as they are"""
    I = C.Interpolation
    by = {int(k.frame): k for k in keys if k.frame == int(k.frame)}
    if len(by) != len({k.frame for k in keys}): raise ValueError('keys between the frames')
    if not keys:
        return [C.IRKeyframe(frame=float(f), value=float(stand - d[f]), interpolation=I.LINEAR)
                for f in range(len(d))]
    fr, va = [k.frame for k in keys], [k.value for k in keys]
    out = []
    hold = None
    double = {}
    for k in keys: double.setdefault(int(k.frame), []).append(k)
    for f in range(len(d)):
        if f in double:
            for k in double[f]: out.append(replace(k, value=k.value - float(d[f])))
            hold = double[f][-1] if double[f][-1].interpolation == I.CONSTANT else None
        else:
            out.append(C.IRKeyframe(frame=float(f),
                                    value=float((hold.value if hold else np.interp(f, fr, va)) - d[f]),
                                    interpolation=I.LINEAR))
    return out


def highest(rig, tracks, names):
    """the first joints from the root down that have a track: the joints on the root, or what hangs on still ones
    there (Fomantis' lod_group)"""
    out, waiting = [], [j for j, p in enumerate(rig.parent) if p == 0]
    hang = {j for j, _ix, _H in rig.binds}
    while waiting:
        j = waiting.pop()
        if j in tracks:
            out.append(j)
            continue
        if j in hang:
            raise ValueError('a still joint on the root carries a part of the body: %s' % names[j])
        if rig.below[j] and (np.abs(rig.stand[1][j]).max() > 1e-6 or np.abs(rig.stand[0][j] - 1).max() > 1e-6):
            raise ValueError('a still joint on the root is turned or scaled: %s' % names[j])
        waiting += rig.below[j]
    return out


def settle(C, skel, order, fields, names, used, geometry, out, hurt, line, name):
    if hurt is None or hurt not in used or not line: return
    sampled, mats, lengths, _lines = out
    idle = next((i for i in used if i in C.IDLE_SLOTS), used[0])
    rig = steps.Rig(skel, order, fields, names, geometry, C.UNIT)
    n = lengths[hurt]
    if not rig.points or len(line) != n: return
    peak, end = stretch(C, line)
    I, tall = lowest(rig, values(rig, sampled.get(idle, []), lengths[idle]),
                     steps.visible(rig, mats.get(idle), lengths[idle]), slice(0, None, 2))
    H = values(rig, sampled.get(hurt, []), n)
    L, _t = lowest(rig, H, steps.visible(rig, mats.get(hurt), n))
    floor = max(0.0, float(np.quantile(I, .1)))
    down = float((I < NEAR * tall).mean())
    lift = L - floor
    if down < STAND and name not in HOPS or name in LEAVE: return
    hang = lift[peak:end + 1] > SEE * tall
    if np.median(lift[peak:end + 1]) <= SEE * tall and hang.sum() < LONG: return
    d = drop(lift, peak, end, NEAR * tall)
    tracks = {t.bone_index: t for t in sampled[hurt]}
    if np.abs(rig.stand[1][0]).max() > 1e-6 or np.abs(rig.stand[0][0] - 1).max() > 1e-6:
        raise ValueError('the root is turned or scaled')
    if 0 in tracks and any(len({k.value for k in keys}) > 1 for kind in steps.KINDS
                           for keys in getattr(tracks[0], kind)):
        raise ValueError('the root moves')
    for j in highest(rig, tracks, names):
        ch = list(tracks[j].location)
        ch[1] = lower(C, ch[1], float(rig.stand[2][j, 1]), d)
        tracks[j].location = ch


def install():
    import switch2pkx as S, legs_fix
    C = S.C
    sample = C._sample_animations
    now = {}

    def sampled(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable, hit_motion=None):
        legs_fix.LAST.pop('timeline', None)
        out = sample(gf_skel, order, bone_fields, unique_names, parsed, used, geometry, hideable,
                     hit_motion=hit_motion)
        settle(C, gf_skel, order, bone_fields, unique_names, used, geometry, out, hit_motion,
               legs_fix.LAST.get('timeline'), now.get('name'))
        return out
    C._sample_animations = sampled
    pair = S.convert_pair

    def convert_pair(model, shiny_textures, name, *a, **k):
        now['name'] = name
        return pair(model, shiny_textures, name, *a, **k)
    S.convert_pair = convert_pair
