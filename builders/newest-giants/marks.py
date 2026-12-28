"""When a giant's blows land: the marks in the table of its actions."""
import struct

ATTACK = 4                             # (a kind of action)
TICKS = 2                              # (1/60 s for one frame of 1/30 s)


def set_marks(blob, hits):
    """hits: {motion: {windup, hit: frames of the motion; sections: the actions that play it}}"""
    def padded(n):
        return n + 31 & ~31
    size, table, count = struct.unpack_from('>3I', blob, 0)
    first, out = 0x40 + padded(size) + padded(table), bytearray(blob)
    for section in range(count):
        at = first + section * 0xD0
        kind, motions = struct.unpack_from('>2I', out, at)
        hit = hits.get(str(struct.unpack_from('>I', out, at + 0x90)[0])) if kind == ATTACK and motions else None
        if hit and section in hit['sections']:
            windup, lands = (TICKS * max(1, hit[k]) for k in ('windup', 'hit'))
            struct.pack_into('>2I', out, at + 0x10, min(windup, lands - 1), lands)
    return bytes(out)
