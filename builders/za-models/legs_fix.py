"""legs_fix.py: the fix for the hit reaction of the Switch-converted looks (Scarlet, Legends: Arceus, Legends: Z-A through
trinity.py; Sword through sword.py). install() puts it into convert._sample_animations; LEGS_FIX=off leaves it out.

The fault: the converter draws a Pokemon's hit reaction (motion 16, the damage slot and the first half of damage-then-
faint) out to 84 frames (convert._hit_timeline). Past its strongest pose the drawn-out reaction plays the motion at
fractional frames (5.09, 5.27, ... creeping and rocking), and gfmotion.evaluate_timeline gets them by linear
interpolation of the motion's Euler keys. The 3DS motions it was made for have smooth Euler curves. The Switch readers
(sword.read_motion, which trinity uses too) turn each frame's quaternion into Euler angles on its own, wrapped to
(-180, 180] and on the asin branch (Y within +-90): where a joint's angle passes 180 degrees between two frames
(Ogerpon's hips sit at Z = 180: 179.2 at frame 9, -179.5 at frame 10), or its Y passes 90 degrees, consecutive keys
jump by about 360 (or flip X and Z by 180), and every fractional frame in between is a pose far from both: Ogerpon's
hips turn a whole circle, legs and all, in seven frames of its hit reaction. At whole frames (every other motion, and
the first part of the hit) the converter's sampler takes the nearest equivalent angles, so only the drawn-out part of
the hit reaction is wrong.

The fix: before the hit reaction is sampled, its rotation keys are made continuous (each frame's Euler angles chosen,
of the equivalent ones, nearest the frame before: +-360 on any angle, or the other branch (X+180, 180-Y, Z+180)); the
timeline is worked out from those (the strongest pose was found by summed angle distances, which the jumps had
inflated); and the motion is then sampled at the timeline's fractional frames with quaternion slerp between its two
whole frames (translation and scale linearly, as before), giving a motion keyed at every frame of the drawn-out
reaction, which the sampler then takes frame for frame (no timeline of its own). Nothing else changes: the other
motions, the meshes, textures and pictures are made as before."""
import os, math, sys


TWO_PI = 2 * math.pi


def _q_from_euler(r):
    # Rz Ry Rx (HSD's and the readers' Euler XYZ)
    cx, sx = math.cos(r[0] / 2), math.sin(r[0] / 2)
    cy, sy = math.cos(r[1] / 2), math.sin(r[1] / 2)
    cz, sz = math.cos(r[2] / 2), math.sin(r[2] / 2)
    return (sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz, cx * cy * cz + sx * sy * sz)


def _euler_from_q(q):
    import sword
    return sword.quat_to_euler(q)


def _slerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0:
        b = tuple(-x for x in b); d = -d
    if d > 0.9995:
        v = [x + (y - x) * t for x, y in zip(a, b)]
    else:
        th = math.acos(min(1.0, d)); s = math.sin(th)
        v = [(math.sin((1 - t) * th) * x + math.sin(t * th) * y) / s for x, y in zip(a, b)]
    n = math.sqrt(sum(x * x for x in v)) or 1.0
    return tuple(x / n for x in v)


def nearest(e, prev):
    """of the Euler triples equal to e as a rotation (+-2pi on each angle, or the other branch), the one nearest prev"""
    a = (e[0], e[1], e[2])
    b = (e[0] + math.pi, math.pi - e[1], e[2] + math.pi)
    best, bd = None, None
    for c in (a, b):
        c = tuple(x + TWO_PI * round((p - x) / TWO_PI) for x, p in zip(c, prev))
        d = sum((x - p) ** 2 for x, p in zip(c, prev))
        if bd is None or d < bd:
            best, bd = c, d
    return best


def _value(keys, f, rest):
    import gfmotion
    return gfmotion.evaluate_track(keys, f, rest)


def continuous(mot, skel):
    """a copy of the motion whose rotation keys are continuous (only bones with all three rotation channels keyed at
    the same frames; others are left as they are)"""
    rest = {b['name']: b for b in skel}
    out = dict(mot, bones={})
    for name, mb in mot['bones'].items():
        tr = mb['tracks']
        rot = tr[3:6]
        if mb.get('is_axis_angle') or not all(rot) or len({tuple(k[0] for k in ch) for ch in rot}) != 1:
            out['bones'][name] = mb
            continue
        new = [[], [], []]
        prev = None
        for (f, x, _s0), (_f1, y, _s1), (_f2, z, _s2) in zip(*rot):
            e = (x, y, z) if prev is None else nearest((x, y, z), prev)
            for k in range(3):
                new[k].append((f, e[k], 0.0))
            prev = e
        out['bones'][name] = dict(mb, tracks=list(tr[:3]) + new + list(tr[6:]))
    return out


def resampled(mot, skel, timeline):
    """the motion sampled at the timeline's (fractional) frames, keyed at 0, 1, ... len(timeline) - 1: rotations by slerp
    between the whole frames either side, translation and scale linearly"""
    rest = {b['name']: b for b in skel}
    out = {'frames': len(timeline) - 1, 'loop': mot.get('loop', False), 'bones': {}, 'visibility': {},
           'constants': mot.get('constants', {}), 'uv': mot.get('uv', {})}
    last = int(mot['frames'])
    for name, mb in mot['bones'].items():
        b = rest.get(name)
        r0 = tuple(b['rotation']) if b else (0.0, 0.0, 0.0)
        t0 = tuple(b['translation']) if b else (0.0, 0.0, 0.0)
        s0 = tuple(b['scale']) if b else (1.0, 1.0, 1.0)
        tr = mb['tracks']
        new = [[] for _ in range(9)]
        has_rot = bool(tr[3] or tr[4] or tr[5]) and not mb.get('is_axis_angle')
        prev = None
        for i, f in enumerate(timeline):
            for c in (0, 1, 2, 6, 7, 8):
                if tr[c]:
                    new[c].append((i, _value(tr[c], f, s0[c] if c < 3 else t0[c - 6]), 0.0))
            if has_rot:
                f0 = int(math.floor(f)); f1 = min(f0 + 1, last); t = f - f0
                ea = [_value(tr[3 + k], f0, r0[k]) for k in range(3)]
                if t > 1e-9 and f1 != f0:
                    eb = [_value(tr[3 + k], f1, r0[k]) for k in range(3)]
                    e = _euler_from_q(_slerp(_q_from_euler(ea), _q_from_euler(eb), t))
                else:
                    e = tuple(ea)
                e = e if prev is None else nearest(e, prev)
                prev = e
                for k in range(3):
                    new[3 + k].append((i, e[k], 0.0))
        if mb.get('is_axis_angle'):
            new[3:6] = [[(i, _value(tr[3 + k], f, 0.0), 0.0) for i, f in enumerate(timeline)] if tr[3 + k] else [] for k in range(3)]
        out['bones'][name] = {'is_axis_angle': mb.get('is_axis_angle', False), 'tracks': new}
    return out


STATS = []
LAST = {}   # (the last hit timeline made: probe.py compares against it)


def install():
    if os.environ.get('LEGS_FIX') == 'off':
        return
    import switch2pkx
    C = switch2pkx.C
    if getattr(C, '_legs_fix', False):
        return
    C._legs_fix = True
    orig = C._sample_animations

    def sample(gf_skel, order, bone_fields, unique_names, parsed_motions, used_indices, geometry, hideable, hit_motion=None):
        if hit_motion is not None and hit_motion in parsed_motions:
            mot = continuous(parsed_motions[hit_motion], gf_skel)
            tl = C._hit_timeline(mot)
            if tl is not None:
                parsed_motions = dict(parsed_motions)
                parsed_motions[hit_motion] = resampled(mot, gf_skel, tl)
                STATS.append({'frames': len(tl), 'peak_from': next((i for i, f in enumerate(tl) if f != int(f)), None)})
                LAST['timeline'] = list(tl)
                hit_motion = None
        return orig(gf_skel, order, bone_fields, unique_names, parsed_motions, used_indices, geometry, hideable, hit_motion=hit_motion)
    C._sample_animations = sample
