"""The joints' own turns against Sword's: which moment of a clip a motion shows, and turns that go the long way round."""
import math

import numpy as np

import edit
import keys
import rig
import sword_clips
from model import track_value

TOLERANCE = .003                       # (radians)
HURT_FRAMES = 83                       # (the first conversion draws every hurt out to this length)


def quaternion(r):
    """three angles (..., 3) -> w, x, y, z"""
    c, s = np.cos(r / 2), np.sin(r / 2)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = s[..., 0], s[..., 1], s[..., 2]
    return np.stack([cx * cy * cz + sx * sy * sz, sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz,
                     cx * cy * sz - sx * sy * cz], -1)


def apart(a, b):
    """degrees between turns"""
    return np.degrees(2 * np.arccos(np.clip(np.abs((a * b).sum(-1)), 0, 1)))


def between(q, t):
    """turns (frames, 4) at the fractional frames t, the short way"""
    i = np.clip(np.floor(t).astype(int), 0, len(q) - 1)
    j = np.minimum(i + 1, len(q) - 1)
    u = (t - i)[:, None]
    a, b = q[i], q[j]
    d = (a * b).sum(1, keepdims=True)
    b = np.where(d < 0, -b, b)
    wide = np.arccos(np.abs(d).clip(0, 1))
    s = np.sin(wide)
    far = s > 1e-4
    first = np.where(far, np.sin((1 - u) * wide) / np.where(far, s, 1), 1 - u)
    second = np.where(far, np.sin(u * wide) / np.where(far, s, 1), u)
    out = a * first + b * second
    return out / np.linalg.norm(out, axis=1, keepdims=True)


def _halfway(q):
    a, b = q[:, :-1], q[:, 1:]
    side = np.sign((a * b).sum(-1, keepdims=True))
    side[side == 0] = 1
    m = a + b * side
    return m / np.maximum(np.linalg.norm(m, axis=-1, keepdims=True), 1e-9)


def _angles_of(model, anim, joint, frames):
    r = np.tile(np.array(model.joints[joint].rot, float), (len(frames), 1))
    own = anim.joints.get(joint)
    for t in own.tracks if own else ():
        if 1 <= t.kind <= 3 and t.keys:
            r[:, t.kind - 1] = [track_value(t, min(float(f), own.end)) for f in frames]
    return r


def shown(model, anim, clip):
    """the moments of a clip that a motion shows: (the clip's frame for every frame, [(joint, Sword's turns)], degrees each of
    these joints is off at every frame). The moment is the one at which most joints agree"""
    bones, count, _rate = clip
    frames = np.arange(int(round(anim.end())) + 1)
    names = {x.name: i for i, x in enumerate(model.joints)}
    moving = []
    for bone, (_size, turn, _place) in bones.items():
        if turn is not None and bone in names:
            turn = turn[:, [3, 0, 1, 2]]
            if apart(turn[1:], turn[:-1]).max() > .05:
                moving.append((names[bone], turn))
    grid = np.arange(0, count - 1 + 1e-6, .05)
    ours = np.stack([quaternion(_angles_of(model, anim, j, frames)) for j, _ in moving])
    theirs = np.stack([between(q, grid) for _, q in moving])
    cost = np.empty((len(frames), len(grid)))
    for f in range(len(frames)):                         # (a joint that is far off counts as six degrees)
        cost[f] = np.minimum(apart(ours[:, f][:, None], theirs), 6).mean(0)
    time = grid[cost.argmin(1)]
    return time, moving, [apart(own, between(q, time)) for own, (_j, q) in zip(ours, moving)]


def angles(turns, near):
    """turns -> three angles that go on from one frame to the next without a jump"""
    out, last, whole = [], np.array(near, float), 2 * math.pi
    for w, x, y, z in turns:
        m = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                      [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                      [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])
        up, ways = max(-1.0, min(1.0, -m[2, 0])), []
        if abs(up) < .9999995:
            a = np.array([math.atan2(m[2, 1], m[2, 2]), math.asin(up), math.atan2(m[1, 0], m[0, 0])])
            ways += [a, np.array([a[0] + math.pi, math.pi - a[1], a[2] + math.pi])]
        # close to straight up or down the first and third angle turn about nearly the same axis: hold the third
        c, s = math.cos(last[2]), math.sin(last[2])
        m = np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]]) @ m
        a = np.array([math.atan2(-m[1, 2], m[1, 1]), math.atan2(-m[2, 0], m[0, 0]), last[2]])
        if float(apart(quaternion(a), np.array([w, x, y, z]))) < .35:
            ways.append(a)
        ways = [v + whole * np.round((last - v) / whole) for v in ways]
        last = min(ways, key=lambda v: ((v - last) ** 2).sum())
        out.append(last)
    return np.array(out)


def _write(work, track, values):
    """a track's new keys over its old ones where they fit, else behind the data"""
    length, at = work.u32(track + 4), work.u32(track + 16)
    new, form = keys.lines(values, work.data[track + 13], TOLERANCE)
    if len(new) <= length:
        work.data[at:at + length] = new + bytes(length - len(new))
    else:
        work.set(track + 16, work.add(new))
    work.set(track + 4, len(new))
    work.data[track + 13] = form


def tracks_of(work, motion):
    """for every joint of a motion: {kind: place of its track}"""
    out = []
    for node in edit.nodes(work, edit.JOINTS, motion):
        own = work.u32(node + 8)
        out.append({work.data[f + 12]: f for f in work.chain(work.u32(own + 8) if own else 0, 0)})
    return out


def hurt(blob, model_name):
    """a model whose drawn out hurt turns every joint as Sword does. The first conversion shows it between two frames of the
    clip, and mixed the three angles there; where they jump (the same turn written another way) a joint went the long way
    round. Each joint that is off gets Sword's own turns at the very moments that the motion shows."""
    look = rig.Look(blob)
    work, clip = edit.Edit(look), sword_clips.joints(model_name, sword_clips.HURT)
    model = look.model
    for motion, anim in enumerate(model.animations):
        if round(anim.end()) != HURT_FRAMES:
            continue
        (time, moving, off), places = shown(model, anim, clip), tracks_of(work, motion)
        for (joint, turns), far in zip(moving, off):
            if far.max() <= 3:
                continue
            rest = model.joints[joint].rot
            own = {t.kind: t for t in anim.joints[joint].tracks if 1 <= t.kind <= 3 and t.keys}
            new = angles(between(turns, time), [track_value(own[k], 0) if k in own else rest[k - 1] for k in (1, 2, 3)])
            for k, track in places[joint].items():
                if 1 <= k <= 3:
                    _write(work, track, new[:, k - 1])
    return work.build()


def unflipped(blob):
    """a model none of whose joints flies round for the one picture between two frames, because its three angles jump there
    to another way of writing nearly the same turn: the same turns, written without the jump"""
    look = rig.Look(blob)
    work, model = edit.Edit(look), look.model
    for motion, anim in enumerate(model.animations):
        n = int(round(anim.end()))
        r = rig.curves(model, anim, [x / 2 for x in range(2 * n + 1)])[1]
        q = quaternion(r)
        middle = _halfway(q[:, ::2])
        off, places = apart(q[:, 1::2], middle), None
        for joint in np.nonzero(off.max(1) > 30)[0]:
            new = angles(q[joint, ::2], r[joint, 0])
            half = np.empty((2 * n + 1, 3))
            half[::2], half[1::2] = new, (new[1:] + new[:-1]) / 2
            places = places or tracks_of(work, motion)
            if apart(quaternion(half)[1::2], middle[joint]).max() >= off[joint].max() / 2:
                continue
            for k in (1, 2, 3):
                if k in places[joint]:
                    _write(work, places[joint][k], new[:, k - 1])
    return work.build()
