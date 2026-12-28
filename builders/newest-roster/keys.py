"""Tracks as the game keeps them: an order (what kind of keys, how many), then each key's value and its way to the next."""
import struct

import numpy as np

LINE, CURVE, SLOPE = 2, 4, 5
CLOSE = .004                            # how far a track may be from the values it is made from


def order(kind, count):
    out, rest = bytearray(), count - 1
    byte = kind | (rest & 7) << 4
    rest >>= 3
    while rest:
        out.append(byte | 0x80)
        byte = rest & 0x7F
        rest >>= 7
    out.append(byte)
    return out


def wait(frames):
    out = bytearray()
    while frames > 0x7F:
        out.append(frames & 0x7F | 0x80)
        frames >>= 7
    out.append(frames)
    return out


def number(value, form):
    return struct.pack('<h', int(round(value * (1 << (form & 31))))) if form else struct.pack('<f', value)


def finest(values):
    """the finest form of 16 bits that holds these values; a real number where that would be coarse"""
    most, bits = max(1e-9, max(abs(v) for v in values)), 14
    while bits >= 0 and most * (1 << bits) > 32767:
        bits -= 1
    return 0x20 | bits if bits >= 4 else 0


def straight(keys, form, last=0):
    """keys (frame, value) with straight lines between them"""
    out = order(LINE, len(keys))
    for (frame, value), after in zip(keys, [f for f, _ in keys[1:]] + [keys[-1][0] + last]):
        out += number(value, form) + wait(after - frame)
    return bytes(out)


def thinned(values, near):
    """as many of a curve's frames as straight lines need to stay this near to it"""
    keep, todo = [0, len(values) - 1], [(0, len(values) - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        x = np.arange(a, b + 1)
        off = np.abs(values[a:b + 1] - (values[a] + (values[b] - values[a]) * (x - a) / (b - a)))
        i = int(off.argmax())
        if off[i] > near:
            keep.append(a + i)
            todo += [(a, a + i), (a + i, b)]
    return [(int(i), float(values[i])) for i in sorted(keep)]


def through(values, weight):
    """a track through a value at every half frame: straight where that is near enough, else a curve from frame to frame
    that goes through the half way one. weight: how much an error counts. -> (keys, form of the values, of the slopes)"""
    n, parts, i = (len(values) - 1) // 2, [], 0
    while i < n:
        best = None
        for j in range(i + 1, n + 1):
            u = np.arange(2 * i, 2 * j + 1)
            line = values[2 * i] + (values[2 * j] - values[2 * i]) * (u - 2 * i) / (2 * (j - i))
            if not (np.abs(line - values[u]) * weight <= CLOSE).all():
                break
            best = j
        if best is None:
            parts.append((i, i + 1, float(values[2 * i + 1] - (values[2 * i] + values[2 * i + 2]) / 2)))
            i += 1
        else:
            parts.append((i, best, 0.0))
            i = best
    at = [float(values[2 * a]) for a, _, _ in parts] + [float(values[-1])]
    form = finest(at)
    if not any(off for _, _, off in parts):
        return straight(list(zip([a for a, _, _ in parts] + [n], at)), form, 1), form, 0
    slopes = []
    for a, b, off in parts:
        mean = float(values[2 * b] - values[2 * a]) / (b - a)
        slopes.append((mean + 4 * off / (b - a), mean - 4 * off / (b - a)))
    slope = finest([x for pair in slopes for x in pair])
    ways = [b - a for a, b, _ in parts] + [1]
    out = order(LINE, 1) + number(at[0], form) + wait(ways[0])
    for (leave, reach), value, way in zip(slopes, at[1:], ways[1:]):
        out += order(SLOPE, 1) + number(leave, slope) + order(CURVE, 1) + number(value, form) + number(reach, slope) + wait(way)
    return bytes(out), form, slope
