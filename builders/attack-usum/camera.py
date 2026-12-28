"""The scripts' cameras as keys for the player's 4:3 view, one for each tick.

A shot is kept as: whom it looks at (0 user .. 1 target), from which side (a direction), distance, view angle, and how far beside its subject it
aims. The player fits it to the size of the two that are there and to the arena's walls. The script's commands:
  21 [eye, aim]                                          pushed by so much
  22 [who, part, eye, aim, view, share, ...]             eye and aim about a Pokemon, in its own frame
  23 [who, eye, aim, view, ...]                          the same about its place on the field
  24                                                     back to the battle's own camera
  27 [who, ...]                                          one of the battle's own on it
  28 [from, to, speed]                                   shaken"""
import math
import struct

import numpy as np

from ways import APART, MIDDLE, share, smooth, vector

#        whom  direction         distance view  aim beside it
WIDE = (.50, 1., .32, -.66, 520., 47., 0., -8., 5.)
FRONT = (0., .7, .23, .85, 368., 40., 0., 0., 0.)          # the user alone
USER = (0., .89, .20, .79, 371., 41., 0., 0., 9.)
TARGET = (1., .89, .20, -.79, 371., 41., 0., 0., -9.)
# row: [(tick, tick, shot)], shots of our own where a script leaves the battle's standing camera for half a second and more while there is
# something to see at one of the two only. The 3DS's stands behind the user and shows both large; in the wide shot here they are specks. The
# shot is on the one it happens to, and goes along with what flies from the one to the other.
SHOTS = {row: [(0, 0, TARGET)] for row in (3, 20003, 30003, 40003, 50003, 4, 13, 131, 146)}
SHOTS.update({
    41: [(34, 50, TARGET)],
    49: [(0, 0, USER), (16, 38, TARGET)],
    82: [(0, 0, USER), (32, 68, TARGET)],
    99: [(0, 0, USER), (92, 106, TARGET)],
    # Bone Club: the script's own shot, over the bone's end of the lane at the target, but from 300 cm instead of 445. The bone hangs between lens
    # and target, two metres before it in the source and one here, and would be a third of its size in the picture
    125: [(16, 16, (1., .39, .39, -.83, 300., 41., 0., 0., -46.))],
    140: [(0, 0, USER), (12, 46, TARGET)],
    145: [(0, 0, USER), (24, 76, TARGET)],
    148: [(0, 0, USER), (44, 44, TARGET)],                 # (while the picture is white)
    216: [(0, 0, USER)],
    318: [(64, 80, TARGET)],
    324: [(0, 0, USER)]})
LEFT_OUT = {(125, 8)}                                      # (row, first frame) of a camera of the script that is not used


def unit(x):
    length = np.linalg.norm(x)
    return x / length if length > 1e-5 else np.array([1., 0., 0.])


def about(scene, r):
    """a shot of the script (22, 23), and how much of it is taken over"""
    at = 2 if r.command == 0x22 else 1
    side = int(r.i(0) == 1 and not scene.alone)
    aim = vector(r, at + 3)
    way = vector(r, at) - aim
    if side:
        way[2] *= -1.
    if abs(way[0]) < 45:                                   # (never right along the lane, where one hides the other)
        way[0] = 45 if way[0] >= 0 else -45
    distance = np.clip(np.linalg.norm(way) * 1.16, 282., 592.)
    direction = unit(way)
    direction[1] = np.clip(direction[1], -.2, .63)
    angle = float(r.f(at + 6)) if abs(r.i(at + 6)) > 4096 else 0.
    shot = np.r_[side, direction, distance, np.clip(angle or 41., 35., 52.), np.clip(aim[0], -36., 36.), np.clip(aim[1] * .22, -16., 20.),
                 np.clip(aim[2] * (-1. if side else 1.), -46., 46.)]
    return shot, 1. if r.command == 0x23 else share(r, at + 7)


def shots(scene, ticks):
    """the shot of every tick, and the ticks at which it changes at once"""
    wide = np.array(FRONT if scene.alone else WIDE)
    cam, cuts = np.tile(wide, (ticks, 1)), {0}

    def go(start, end, target):
        target, end = np.asarray(target, dtype=float), min(end, ticks - 1)
        if end <= start:
            cuts.add(start)
            cam[start:] = target
            return
        u = smooth(np.linspace(0., 1., end - start + 1))[:, None]
        cam[start:end + 1] = cam[start] * (1 - u) + target * u
        cam[end:] = target

    steps = [(2 * r.first, 1, r) for r in scene.records] + [(start, 0, (end, shot)) for start, end, shot in SHOTS.get(scene.row, ())]
    for start, own, r in sorted(steps, key=lambda q: q[:2]):
        if not own:
            go(start, *r)
            continue
        end = 2 * r.last
        if start >= ticks or (scene.row, r.first) in LEFT_OUT:
            continue
        if r.command == 0x24:
            if r.first > 0 and start < ticks - 8:
                go(start, end, wide)
        elif r.command == 0x27:
            go(start, end, TARGET if r.i(0) == 1 and not scene.alone else USER)
        elif r.command == 0x21:
            pushed = cam[start].copy()
            pushed[6:9] += vector(r, 0)
            go(start, end, pushed)
        elif r.command in (0x22, 0x23):
            shot, part = about(scene, r)
            go(start, end, cam[start] * (1. - part) + shot * part)
    return cam, cuts


def timeline(scene, curve):
    """32 bytes a tick: tick, whether the shot is cut there, eye, aim (cm), view angle"""
    ticks = 2 * scene.length
    middles = np.array([[[0., MIDDLE, 0.], [0., MIDDLE, 0. if scene.alone else APART]]] * ticks)
    way = curve[:, :, :3].copy()
    way[:, :, 1] = np.clip(way[:, :, 1] * .33, -20., 60.)   # (of a Pokemon's way up its shot goes along with a third)
    middles += way
    cam, cuts = shots(scene, ticks)
    out = []
    for t, (whom, x, y, z, distance, angle, dx, dy, dz) in enumerate(cam):
        aim = (1 - whom) * middles[t, 0] + whom * middles[t, 1] + [dx, dy, dz]
        if not scene.alone and .17 < whom < .83:
            distance = max(distance, 450.)
        eye = aim + unit(np.array([x, y, z])) * distance
        eye[1] = max(27., eye[1])
        if np.linalg.norm((eye - aim)[[0, 2]]) < 50:
            eye[0] += 82
        for middle in middles[t]:                          # (never inside a body)
            away = eye - middle
            if np.linalg.norm(away) < 130:
                eye = middle + unit(away) * 130
        out.append(np.r_[eye, aim, angle])
    for r in scene.records:
        if r.command != 0x28 or 2 * r.first >= ticks:
            continue
        start, end = 2 * r.first, min(ticks - 1, 2 * r.last)
        for t in range(start, end + 1):
            u = (t - start) / max(1, end - start)
            amount = min((1 - u) * r.f(0) + u * r.f(1), 12) * .50
            phase = (t - start) * max(.2, min(1.35, r.f(2) * .10))
            out[t][3:5] += np.array([math.sin(phase), math.sin(phase * 1.61)]) * amount
    if not np.isfinite(np.asarray(out)).all():
        raise ValueError('Ultra Sun script %d: no camera' % scene.script)
    return b''.join(struct.pack('>HH7f', t, int(t in cuts), *v) for t, v in enumerate(out))
