"""Motion tracks: values at frames written as the game's packed keys, and tracks that end as they should."""
import struct

import numpy as np

import hsd_read
import measure

HELD, LINE, CURVE, SLOPE = 1, 2, 4, 5   # (how a stretch goes on: the value held; a line; to a value with a slope; the slope it leaves with)
SIZE = {0x00: 4, 0x20: 2, 0x40: 2, 0x60: 1, 0x80: 1}
LETTER = {0x20: 'h', 0x40: 'H', 0x60: 'b', 0x80: 'B'}


def wait(frames):
    out = bytearray()
    while frames > 0x7F:
        out.append(frames & 0x7F | 0x80)
        frames >>= 7
    out.append(frames)
    return out


def start(kind, count):
    """the head of a run of `count` keys of one kind"""
    out, left = bytearray(), count - 1
    byte, left = kind | (left & 7) << 4, left >> 3
    while left:
        out.append(byte | 0x80)
        byte, left = left & 0x7F, left >> 7
    out.append(byte)
    return out


def number(value, form):
    """a value in a track's number format: a float (0), or whole numbers of a size with `form & 31` bits behind the point"""
    if not form & 0xE0:
        return struct.pack('<f', value)
    return struct.pack('<' + LETTER[form & 0xE0], int(round(value * (1 << (form & 31)))))


def finest(values):
    """the finest 16 bit format that holds the values"""
    most, bits = max(1e-9, max(abs(v) for v in values)), 14
    while bits >= 0 and most * (1 << bits) > 32767:
        bits -= 1
    return 0x20 | bits if bits >= 4 else 0


def holds(values, form, tolerance):
    """whether a format holds the values within half the tolerance"""
    lo, hi = {0x20: (-32768, 32767), 0x40: (0, 65535), 0x60: (-128, 127), 0x80: (0, 255)}[form & 0xE0]
    one = float(1 << (form & 31))
    return min(values) * one >= lo - .4 and max(values) * one <= hi + .4 and .5 / one <= tolerance / 2


def thin(values, tolerance):
    """the frames to keep so that straight lines between them stay within the tolerance"""
    keep, i, n = [0], 0, len(values)
    while i < n - 1:
        j = n - 1
        while j > i + 1:
            u = np.arange(i + 1, j)
            line = values[i] + (values[j] - values[i]) * (u - i) / (j - i)
            if (np.abs(line - values[i + 1:j]) <= tolerance).all():
                break
            j -= 1
        keep.append(j)
        i = j
    return keep


def lines(values, form, tolerance):
    """a track of straight lines through a value for every frame: (its bytes, its format)"""
    keep = thin(values, tolerance)
    kept = [float(values[k]) for k in keep]
    form = form if holds(kept, form, tolerance) else 0
    out = start(LINE, len(keep))
    for k, value in enumerate(kept):
        out += number(value, form) + wait(keep[k + 1] - keep[k] if k + 1 < len(keep) else 1)
    return bytes(out), form


def held(values, unit=64, letter='b'):
    """values held from frame to frame, in steps of 1/unit"""
    n = len(values) - 1
    at = [0] + [f for f in range(1, n + 1) if values[f] != values[f - 1]]
    keys = [(values[f], b - f) for f, b in zip(at, at[1:] + [n])] + [(values[n], 0)]
    keys = [(v, w) for k, (v, w) in enumerate(keys) if w or k == len(keys) - 1]
    out = start(HELD, len(keys))
    for v, w in keys:
        out += struct.pack(letter, int(round(v * unit))) + wait(w)
    return bytes(out)


def curve(values, weight, tolerance):
    """a track through a value for every half frame: a line where that is within the tolerance (an error counts by its
    weight), else a curve through the true value half way. (its bytes, the values' format, the slopes' format)"""
    n, parts, i = (len(values) - 1) // 2, [], 0
    while i < n:
        j, best = i + 1, None
        while j <= n:
            u = np.arange(2 * i, 2 * j + 1)
            line = values[2 * i] + (values[2 * j] - values[2 * i]) * (u - 2 * i) / (2 * (j - i))
            if not (np.abs(line - values[u]) * weight[u] <= tolerance).all():
                break
            best, j = j, j + 1
        if best is None:
            parts.append((i, i + 1, float(values[2 * i + 1] - (values[2 * i] + values[2 * i + 2]) / 2)))
            i += 1
        else:
            parts.append((i, best, 0.0))
            i = best
    form = finest([float(values[2 * a]) for a, _, _ in parts] + [float(values[-1])])
    if not any(off for _, _, off in parts):
        out = start(LINE, len(parts) + 1)
        for a, b, _ in parts:
            out += number(float(values[2 * a]), form) + wait(b - a)
        return bytes(out + number(float(values[-1]), form) + wait(1)), form, 0
    slopes = []
    for a, b, off in parts:
        mean = float(values[2 * b] - values[2 * a]) / (b - a)
        slopes.append((mean + 4 * off / (b - a), mean - 4 * off / (b - a)))
    steep = finest([x for pair in slopes for x in pair])
    out = start(LINE, 1) + number(float(values[0]), form) + wait(parts[0][1] - parts[0][0])
    for k, ((a, b, _), (leaves, meets)) in enumerate(zip(parts, slopes)):
        out += start(SLOPE, 1) + number(leaves, steep)
        out += start(CURVE, 1) + number(float(values[2 * b]), form) + number(meets, steep)
        out += wait(parts[k + 1][1] - parts[k + 1][0] if k + 1 < len(parts) else 1)
    return bytes(out), form, steep


# ---- the end of a track ----

def _last_wait(track, form, steep):
    """where the wait of a track's last key stands, its bytes and its value; None where the track ends with a slope"""
    pos, found = 0, None

    def packed(pos, shift, value):
        while True:
            byte = track[pos]
            value += (byte & 0x7F) << shift
            pos, shift = pos + 1, shift + 7
            if not byte & 0x80:
                return pos, value
    while pos < len(track):
        head = track[pos]
        kind, count, pos = head & 15, (head >> 4 & 7) + 1, pos + 1
        if head & 0x80:
            pos, count = packed(pos, 3, count)
        for _ in range(count):
            pos += (SIZE[form & 0xE0] if kind != SLOPE else 0) + (SIZE[steep & 0xE0] if kind in (CURVE, SLOPE) else 0)
            if kind == SLOPE:
                found = None
                continue
            at = pos
            pos, value = packed(pos, 0, 0)
            found = at, pos - at, value
    return found


class _Tracks(hsd_read.Reader):
    """the reader, which also notes where the tracks stand"""

    def aobj(self, o):
        f = self.u32(o + 8) if o else 0
        while f:
            self.seen[self.u32(f + 16)] = self.u32(f + 4), self.d[f + 13], self.d[f + 14]
            f = self.u32(f)
        return super().aobj(o)


def settled(blob):
    """a model whose tracks end with their last key. A wait behind it, up to the motion's end, makes the game's reader go on
    with the last stretch as if it were that long: a curve of six frames is read at its sixth as if it were one frame long,
    and what it moves jumps far away on the motion's last picture. Without the wait the last key is held."""
    archive = measure.split(blob)[0]
    reader = _Tracks(archive)
    reader.seen = {}
    reader.read(False)
    base, out = blob.find(archive) + 0x20, bytearray(blob)
    for at, (length, form, steep) in reader.seen.items():
        last = _last_wait(reader.d[at:at + length], form, steep)
        if last and last[2]:
            out[base + at + last[0]:base + at + last[0] + last[1]] = bytes([0x80] * (last[1] - 1) + [0])
    return bytes(out)
