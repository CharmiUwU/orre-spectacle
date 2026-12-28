"""mouths.bin: what mouth and eyes of a trainer do, clip by clip, 60 ticks a second. One file for all trainers; the game reads it beside hands.bin.

    'MTRK', version 1, number of clips, number of rows; for each clip its first row, its ticks and its kind; then the rows, ten signed bytes each

A row: the eight strengths (0 to 100: open, wide, narrow, smile, frown, upper lip raised, pressed, brows up), the eyes, and a zero.
A clip of 0 ticks does not exist."""
import struct

import numpy as np

from strengths import fitted, quiet

# the eyes: the game's own choice with its own blinks, open, half shut, shut, startled, laughing shut
ANY, LIT, HALF, SHUT, STARTLED, GLAD = range(6)
# the kinds: once and at rest in the end, a loop, once and then the next clip, once and the last row is held
ONCE, LOOP, INTO, HELD = range(4)


class Clips(dict):
    """number -> (rows, kind)"""

    def put(self, number, curve, eyes, kind, most=None):
        """most: how far each strength may go at the most"""
        v = quiet(fitted(curve), .06)
        v = v if most is None else np.minimum(v, most)
        rows = np.zeros((len(v), 10), 'i1')
        rows[:, :8] = np.clip(np.round(v * 100), 0, 100)
        rows[:, :8][rows[:, :8] < 3] = 0
        rows[:, 8] = eyes
        self[number] = rows, kind

    def bytes(self):
        head, rows, at = [], [], 0
        for number in range(max(self) + 1):
            these, kind = self.get(number, (np.zeros((0, 10), 'i1'), ONCE))
            head.append(struct.pack('<3i', at, len(these), kind))
            rows.append(these)
            at += len(these)
        return b'MTRK' + struct.pack('<3i', 1, len(head), at) + b''.join(head) + np.concatenate(rows).tobytes()


def read(data):
    """a finished file -> {number: (rows, kind)}"""
    magic, version, count, total = struct.unpack_from('<4s3i', data)
    if magic != b'MTRK' or version != 1 or len(data) != 16 + 12 * count + 10 * total:
        raise ValueError('mouths.bin is not laid out as it should be')
    rows, out = np.frombuffer(data, 'i1', 10 * total, 16 + 12 * count).reshape(total, 10), {}
    for number in range(count):
        at, ticks, kind = struct.unpack_from('<3i', data, 16 + 12 * number)
        if ticks:
            out[number] = rows[at:at + ticks], kind
    return out


def faults(clips, dances):
    """what is wrong with the clips; dances: the ticks that the first ones need to have"""
    out = [f'{number} has not {ticks} ticks' for number, ticks in enumerate(dances) if number not in clips or len(clips[number][0]) != ticks]
    for number, (rows, kind) in clips.items():
        first, last = rows[0, :8].astype(int), rows[-1, :8].astype(int)
        if rows[:, :8].min() < 0 or rows[:, :8].max() > 100 or rows[:, 8].min() < 0 or rows[:, 8].max() > GLAD or rows[:, 9].any():
            out.append(f'{number} is out of range')
        if kind == ONCE and last.any():
            out.append(f'{number} does not end at rest')
        if kind == LOOP and abs(first - last).max() > 12:
            out.append(f'{number} jumps where it begins again')
        if kind == INTO and (number + 1 not in clips or clips[number + 1][1] != LOOP or abs(clips[number + 1][0][0, :8] - last).max() > 12):
            out.append(f'{number} does not go over into the next one')
    return out
