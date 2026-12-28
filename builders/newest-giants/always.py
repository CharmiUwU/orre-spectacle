"""The clip that Sword plays on some giants all the time: flames that run up wings, notes that go round a shell.

The game here starts all of a model's picture tracks again with every motion and blink, so the clip cannot lie in the motions: it
lies behind the model's data, where nothing else reads, and the port runs it on a clock of its own."""
import struct

import numpy as np

import sword_clips
import swordfix
from ground_light import ground
from left_out import hung, lights, through
from running import fire, layer, own, pulse, shade, under
from source import UNIT

MARK = b'GLP1'
KINDS = dict(own=own, under=under, layer=layer, pulse=pulse, shade=shade, fire=fire, hung=hung, lights=lights, through=through, ground=ground)
ROW = 16                               # (bytes of a row in the clip's list)
STEP = 4                               # (ticks between two keys of a motion's own pace)


def _joints(giant, wanted):
    """[(joint, ticks of a round, ticks from key to key, [(turn, place and perhaps size)])] of the joints that the clip moves.
    wanted: {the first letters of joints' names: {round, every: ticks}}"""
    clip, _frames, rate = sword_clips.joints(giant.source.name, sword_clips.ALWAYS)
    number, out = {j.name: k for k, j in enumerate(giant.model.joints)}, []
    for name in sorted(clip):
        how = next((v for start, v in wanted.items() if name.startswith(start)), None)
        if how is None or name not in number:
            continue
        sizes, turns, places = clip[name]
        if max(float(np.ptp(x, axis=0).max()) for x in (turns, places)) < 1e-4:
            continue                                     # (the clip holds it still: the other motions move it)
        sized, keys = np.abs(sizes - 1).max() > 1e-3, []
        for frame in np.round(np.arange(0, how['round'], how['every']) / (60 / rate)).astype(int):
            size, turn, place = (x[min(frame, len(x) - 1)] for x in (sizes, turns, places))
            keys.append((turn / np.linalg.norm(turn), np.concatenate([place * UNIT, size]) if sized else place * UNIT))
        out.append((number[name], how['round'], how['every'], keys))
    return out


def _by_picture(giant, clip, material, track, whole):
    """the clip's tick at every tick of a motion that runs the same picture faster itself. whole: the ticks of the clip in which the
    picture goes on by one"""
    keys, out = swordfix.tracks(sword_clips.content(giant.source.name, clip))[0][material, track], [0.0]
    for (_frame, a), (_next, b) in zip(keys, keys[1:]):  # (its places, joined where they start again)
        out.append(out[-1] + (b - a + (np.ceil(a - b) if b < a else 0)) * whole)
    return out


def _by_joints(giant, clip, ticks, start):
    """the clip's tick at every tick of a motion whose own clip moves the same joints faster: where all of them together stand
    nearest to the motion's (between two ticks by the parabola through the three nearest), evened over a few ticks"""
    (always, frames, _rate), (motion, _frames, _rate) = (sword_clips.joints(giant.source.name, c) for c in (sword_clips.ALWAYS, clip))
    n = frames - 1

    def turns(joints, name, count):
        q = joints[name][1]
        return (q / np.linalg.norm(q, axis=1, keepdims=True))[:count]
    names = [b for b in sorted(always) if b.startswith(start) and b in motion and len(always[b][1]) >= n and len(motion[b][1]) >= ticks]
    far = sum(np.arccos(np.clip(np.abs(turns(motion, b, ticks + 1) @ turns(always, b, n).T), 0, 1)) ** 2 for b in names)
    at, out = 0.0, []
    for row in far:
        near = np.arange(int(at) - 8, int(at) + 30)
        k = near[int(np.argmin(row[near % n]))]
        a, b, c = (row[(k + x) % n] for x in (-1, 0, 1))
        at = k + (0 if a - 2 * b + c <= 0 else float(np.clip((a - c) / (2 * (a - 2 * b + c)), -.5, .5)))
        out.append(at)
    out, x = np.maximum.accumulate(np.array(out) - out[0]), np.arange(ticks + 1.)
    even = out.copy()
    for k in range(1, ticks):
        w = min(5, k, ticks - k)
        near = slice(k - w, k + w + 1)
        even[k] = np.polyval(np.polyfit(x[near] - k, out[near], 2 if w > 1 else 1), 0)
    return np.maximum.accumulate(even)


def _pace(giant, clip, ticks, joints=None, picture=None, own_joints=False):
    """([(frame of a motion, tick of the clip)], whether the motion's own joints stay its own)"""
    at = _by_joints(giant, clip, ticks, joints) if joints else _by_picture(giant, clip, *picture)
    return [(k / 2, float(at[k])) for k in sorted({*range(0, ticks + 1, STEP), ticks})], own_joints


def _write(giant, runs, joints, paces):
    """the mark and the clip's lists, right behind a new list of the model's motions, by which the port finds them"""
    model = giant.u32(giant.start.public['scene_data'])
    before, motions = giant.u32(model), giant.add(bytes(16), 32)
    for k in range(4):
        giant.point(motions + 4 * k, giant.u32(before + 4 * k))
    start, rows, keys = motions + 16, [], b''
    first = ROW * (1 + len(runs) + len(joints) + len(paces))

    def away(at):
        """how far a place lies from the mark (behind it or before it)"""
        return at - start & 0xFFFFFFFF
    for run in runs:                                     # (a picture object is known by its picture's entry)
        rows.append(struct.pack('>IIHHBBH', away(giant.u32(run.texture + 0x4C)), first + len(keys), len(run.keys), run.ticks, run.what, run.even, 0))
        keys += b''.join(struct.pack('>2f', *k) for k in run.keys)
    for joint, ticks, every, moves in joints:
        many = len(moves[0][1])
        rows.append(struct.pack('>IIHHHH', away(giant.joint_at[joint]), first + len(keys), len(moves), ticks, every, 8 + 4 * many))
        keys += b''.join(struct.pack('>4h%df' % many, *(int(round(x * 32767)) for x in turn), *others) for turn, others in moves)
    for motion, (pace, own_joints) in sorted(paces.items()):
        rows.append(struct.pack('>IIHHHH', motion, first + len(keys), len(pace), own_joints, 0, 0))
        keys += b''.join(struct.pack('>2f', *k) for k in pace)
    head = MARK + struct.pack('>I4H', first + len(keys), len(runs), len(joints), len(paces), 0)
    giant.add(head + b''.join(rows) + keys)
    giant.point(model, motions)


def add(giant, pictures=None, joints=None, paces=None):
    """the clip put behind a giant's data. pictures: {material: what runs, and how}; joints: those that the clip moves; paces:
    {motion: how it drives the clip faster}"""
    runs, seen = [], set()
    for n, how in (pictures or {}).items():
        kind = KINDS[how['kind']]
        for run in kind(giant, n, **{k: v for k, v in how.items() if k != 'kind'}):
            key = giant.u32(run.texture + 0x4C), run.what
            if key not in seen:                          # (parts that share a picture run alike)
                seen.add(key)
                runs.append(run)
    _write(giant, runs, _joints(giant, joints) if joints else [], {int(q): _pace(giant, **how) for q, how in (paces or {}).items()})
