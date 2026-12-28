"""What a motion file (.gfbanm) moves besides bones: its materials' switches, values and colours, one sample a frame."""
import struct

import gmm

PARTS = ((1, 'B', 1, 'switches'), (2, 'f', 4, 'values'), (3, '3f', 12, 'vectors'))


def track(table, kind, frames, fmt, size):
    """kind 1 one value, 2 one a frame, 3 keys at 16 bit frames, 4 keys at 8 bit frames (as the bones' tracks); None: not moved"""
    if not kind or table is None:
        return None
    read = lambda at: struct.unpack_from('<' + fmt, table.b, at)
    if kind == 1:
        at = table.struct_at(0)
        return [read(at) if at else (0.,) * (int(fmt[0]) if fmt[0].isdigit() else 1)] * frames
    if kind == 2:
        count, at = table.vec(0)
        rows = [read(at + size * k) for k in range(count)]
        return [rows[min(k, count - 1)] for k in range(frames)]
    ticks = table.vsc(0, 'H' if kind == 3 else 'B')
    count, at = table.vec(1)
    keys = dict(zip(ticks, [read(at + size * k) for k in range(count)]))
    order = sorted(keys)
    out = []
    for f in range(frames):
        lo = max([k for k in order if k <= f] or [order[0]])
        hi = min([k for k in order if k >= f] or [order[-1]])
        if lo == hi:
            out.append(keys[lo])
        else:
            share = (f - lo) / (hi - lo)
            out.append(tuple(x + (y - x) * share for x, y in zip(keys[lo], keys[hi])))
    return out


def materials(name):
    """frames, frames a second, {material: {part: {parameter: (kind, samples)}}}"""
    with open(gmm.ROM + 'anm/' + name + '.gfbanm', 'rb') as f:
        root = gmm.FB.root(f.read())
    head = root.table(0)
    frames, fps = head.sc(1, 'I'), head.sc(2, 'I') or 30
    out = {}
    if root.has(2):
        for material in root.table(2).vtables(0):
            into = out.setdefault(material.str(0), {})
            for field, fmt, size, part in PARTS:
                if not material.has(field):
                    continue
                for row in material.vtables(field):
                    kind = row.sc(1, 'B')
                    into.setdefault(part, {})[row.str(0)] = (kind, track(row.table(2) if row.has(2) else None, kind, frames, fmt, size))
    return frames, fps, out
