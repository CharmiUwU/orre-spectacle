"""hands.bin: the fingers of the source games' trainers in every dance and in the Dynamax throw, one file for all converted trainers.

'MDHN', version, clips (51 of the Z-Moves, then the throw), ticks of all of them; first tick and ticks of each clip; for every tick two hands
of fifteen joints as quaternions x y z w (1/32767) in the axes of hand.py; for the 450 ticks of the throw the radius of the ball and its middle
in the right hand (centimetres of the source), and how far off its path is once it is thrown.

The motion is the source's but for three things: a joint that jumps away and back within four ticks, a slip of its keys, stays where it is;
no joint of the four fingers goes further than a finger can; and a hand that opens or closes within one picture of the source takes about ten
ticks for it."""
import struct

import numpy as np

MAGIC, VERSION = b'MDHN', 1
# How far each joint of a finger goes, from its root, in degrees: back, closed, to either side, about itself.
LIMITS = np.radians([[-25, 95, 25, 20], [-8, 108, 8, 12], [-8, 95, 8, 12]])
WIDTH = 2.5                                # ticks: how wide the bell is over which the turns are averaged


def about(axis, angle):
    c, s, o, i = np.cos(angle), np.sin(angle), np.zeros_like(angle), np.ones_like(angle)
    rows = {'x': [i, o, o, o, c, -s, o, s, c], 'y': [c, o, s, o, i, o, -s, o, c], 'z': [c, -s, o, s, c, o, o, o, i]}[axis]
    return np.stack(rows, -1).reshape(*angle.shape, 3, 3)


def within_limits(turns):
    """the four fingers bent about z, then to the side, then about their own length, each no further than a finger goes"""
    turns = turns.copy()
    own = turns[:, :, 3:].reshape(*turns.shape[:2], 4, 3, 3, 3)
    along = own[..., :, 0]
    bend, side = np.arctan2(-along[..., 1], along[..., 0]), np.arcsin(np.clip(along[..., 2], -1, 1))
    swing = about('z', -bend) @ about('y', -side)
    rest = np.swapaxes(swing, -1, -2) @ own
    twist = np.arctan2(rest[..., 2, 1], rest[..., 1, 1])
    back, closed, aside, about_itself = LIMITS.T
    bend, side, twist = np.clip(bend, back, closed), np.clip(side, -aside, aside), np.clip(twist, -about_itself, about_itself)
    turns[:, :, 3:] = (about('z', -bend) @ about('y', -side) @ about('x', twist)).reshape(*turns.shape[:2], 12, 3, 3)
    return turns


def quaternions(m):
    """x y z w of turns [..., 3, 3], w not negative"""
    xx, yy, zz = m[..., 0, 0], m[..., 1, 1], m[..., 2, 2]
    squares = np.stack([1 + xx - yy - zz, 1 - xx + yy - zz, 1 - xx - yy + zz, 1 + xx + yy + zz], -1)
    largest, q = squares.argmax(-1), np.empty(squares.shape)
    a, c, d, e, f, g = m[..., 2, 1], m[..., 0, 2], m[..., 1, 0], m[..., 1, 2], m[..., 2, 0], m[..., 0, 1]
    rows = [[squares[..., 0], g + d, c + f, a - e], [g + d, squares[..., 1], e + a, c - f],
            [c + f, e + a, squares[..., 2], d - g], [a - e, c - f, d - g, squares[..., 3]]]
    for i, row in enumerate(rows):
        q[largest == i] = np.stack(row, -1)[largest == i]
    q /= np.linalg.norm(q, axis=-1, keepdims=True)
    return q * np.where(q[..., 3:] < 0, -1, 1)


def degrees(a, b):
    return 2 * np.degrees(np.arccos(np.clip(abs((a * b).sum(-1)), 0, 1)))


def smooth(q):
    """quaternions [tick, ...] without the slips, averaged over some ticks"""
    q, ticks = q.copy(), len(q)
    for t in range(1, ticks):
        q[t] *= np.where((q[t] * q[t - 1]).sum(-1, keepdims=True) < 0, -1, 1)
    for t in range(2, ticks - 2):
        a, b = q[t - 2], q[t + 2]
        slip = (degrees(a, b) < 12) & (degrees(q[t], a) > 15) & (degrees(q[t], b) > 15)
        for k in range(3):
            share = (k + 1) / 4
            way = a * (1 - share) + b * share
            q[t - 1 + k][slip] = (way / np.linalg.norm(way, axis=-1, keepdims=True))[slip]
    reach = int(np.ceil(3 * WIDTH))
    bell = np.exp(-.5 * (np.arange(-reach, reach + 1) / WIDTH) ** 2)
    bell /= bell.sum()
    wide = np.concatenate([np.repeat(q[:1], reach, 0), q, np.repeat(q[-1:], reach, 0)])
    out = sum(bell[k] * wide[k:k + ticks] for k in range(2 * reach + 1))
    out /= np.linalg.norm(out, axis=-1, keepdims=True)
    return out * np.where(out[..., 3:] < 0, -1, 1)


def write(path, clips, ball, off):
    """clips: [tick, hand, 15, 3, 3] each; ball: [450, 4]; off: the way from the thrown ball to where it should fly"""
    clips = [np.round(smooth(quaternions(within_limits(clip.astype(float)))) * 32767).astype('<i2') for clip in clips]
    first = np.cumsum([0] + [len(clip) for clip in clips])
    with open(path, 'wb') as out:
        out.write(MAGIC + struct.pack('<3i', VERSION, len(clips), int(first[-1])))
        for start, clip in zip(first, clips):
            out.write(struct.pack('<2i', int(start), len(clip)))
        for clip in clips:
            out.write(clip.tobytes())
        out.write(ball.astype('<f4').tobytes() + off.astype('<f4').tobytes())
