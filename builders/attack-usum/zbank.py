"""The bank of Ultra Sun's scenes (ZFX1; read by host/xd_zfx.inc), big-endian.

  head    'ZFX1', version 1, rows, 32, bytes of the file, three words
  row     sixteen words: number (20000 + the move's row), script, ticks, tick of the blow, then offset and size or count of its block, of the
          camera (32 bytes a tick), the two Pokemon's ways (32 a tick), the actions (16 each), the two Pokemon's sizes (64 a tick), two free
  block   'MGFX' version 5: models, pictures and particles, and where and when they are; its offsets count from its own start
What rows share is stored once. Every piece begins at a multiple of 32."""
import struct

HEAD, ROW = struct.Struct('>4s7I'), struct.Struct('>16I')
PIECES = ((4, 5, 1), (6, 7, 32), (8, 9, 32), (10, 11, 16), (12, 13, 64))        # words of a row: offset, size or count, bytes of one


def u16(b, o):
    return struct.unpack_from('>H', b, o)[0]


def u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def pad(b):
    b += bytes(-len(b) % 32)
    return b


def rows(b):
    magic, version, count, at, size, *_ = HEAD.unpack_from(b)
    if magic != b'ZFX1' or version != 1 or at != 32 or size != len(b):
        raise ValueError('this is no bank of scenes')
    return [list(ROW.unpack_from(b, 32 + 64 * i)) for i in range(count)]


def write(table, scenes):
    """table: {number: key of its scene}, scenes: {key: (script, ticks, tick of the blow, its pieces in the order of PIECES)} -> the bank"""
    b, places = pad(bytearray(32 + 64 * len(table))), {}
    for i, (number, key) in enumerate(sorted(table.items())):
        script, ticks, blow, pieces = scenes[key]
        if key not in places:
            places[key] = [0] * len(PIECES)
            for k in (0, 1, 3, 2, 4):
                if pieces[k]:
                    places[key][k] = len(b)
                    b += pieces[k]
                    pad(b)
        words = [n for at, piece, (_, _, size) in zip(places[key], pieces, PIECES) for n in (at, len(piece) // size)]
        ROW.pack_into(b, 32 + 64 * i, number, script, ticks, blow, *words, 0, 0)
    HEAD.pack_into(b, 0, b'ZFX1', 1, len(table), 32, len(b), 0, 0, 0)
    return bytes(b)


def replaced(b, new):
    """the bank with other blocks: {offset: block}"""
    table = rows(b)
    pieces = sorted({(r[o], r[n] * size) for r in table for o, n, size in PIECES if r[o]})
    out, last, at = bytearray(b[:32 + 64 * len(table)]), 32 + 64 * len(table), {}
    for place, size in pieces:
        if place < last or any(b[last:place]):
            raise ValueError('something lies between the pieces of the bank')
        at[place] = len(pad(out))
        out += new.get(place, memoryview(b)[place:place + size])
        last = place + size
    if any(b[last:]):
        raise ValueError('something lies behind the pieces of the bank')
    pad(out)
    for i, r in enumerate(table):
        if r[4] in new:
            r[5] = len(new[r[4]])
        for o, _, _ in PIECES:
            r[o] = at[r[o]] if r[o] else 0
        ROW.pack_into(out, 32 + 64 * i, *r)
    struct.pack_into('>I', out, 16, len(out))
    return bytes(out)


def script_offsets(b):
    """the offsets inside a block's script: [(where one stands, the offset)] of its timelines, their models and events, and the models' keys"""
    found = []
    for i in range(u32(b, 0x18)):
        p = u32(b, 0x1C) + 16 * i + 12
        t = u32(b, p)
        if t:
            models = u32(b, t + 4)
            found += [(p, t), (t + 4, models), (t + 8, u32(b, t + 8))]
            found += [(models + 32 * k + 24, u32(b, models + 32 * k + 24)) for k in range(u16(b, t)) if u16(b, models + 32 * k + 28)]
    return found


def pieces_of(b):
    """a block's parts and pictures, where the first of them lies, and all borders from there on: parts, pictures, particles, and what else may lie
    behind them, the script's lists and the two tables of a block that has grown"""
    parts, table, pictures, picture_table = struct.unpack_from('>4I', b, 8)
    p = [u32(b, table + 4 * i) for i in range(parts)]
    t = [u32(b, picture_table + 16 * i + 12) for i in range(pictures)]
    size, particles = u32(b, 0x30), u32(b, 0x34)
    first = min(p + t + [size])
    lists = [o for _, o in script_offsets(b) if o >= first]
    ends = sorted({*p, *t, size, *([particles] if particles else []), *([min(lists)] if lists else []),
                   *(o for o in (table, picture_table) if o >= first)})
    if lists and max(lists) >= ends[ends.index(min(lists)) + 1]:
        raise ValueError('the lists of a script lie in more than one place')
    return p, t, first, ends


def parts(b):
    p, _, _, ends = pieces_of(b)
    return [b[o:ends[ends.index(o) + 1]] for o in p]


def with_parts(b, change):
    """a block with other bytes for some of its parts: {number: bytes}"""
    count, table, pictures, picture_table = struct.unpack_from('>4I', b, 8)
    p, t, first, ends = pieces_of(b)
    if b[:4] != b'MGFX' or u32(b, 4) != 5 or u32(b, 0x30) != len(b):
        raise ValueError('this is no block of a bank')
    if not p:
        return b
    out, at = bytearray(b[:first]), {}
    for o, end in zip(ends, ends[1:]):
        at[o] = len(pad(out))
        out += change.get(p.index(o), b[o:end]) if o in p else b[o:end]
    pad(out)

    def now(o):
        if o < first:
            return o
        border = max(e for e in ends if e <= o)
        return at[border] + o - border
    for i, o in enumerate(p):
        struct.pack_into('>I', out, now(table) + 4 * i, at[o])
    for i, o in enumerate(t):
        struct.pack_into('>I', out, now(picture_table) + 16 * i + 12, at[o])
    for where, o in script_offsets(b):
        struct.pack_into('>I', out, now(where), now(o))
    struct.pack_into('>4I', out, 8, count, now(table), pictures, now(picture_table))
    struct.pack_into('>I', out, 0x30, len(out))
    if u32(b, 0x34):
        struct.pack_into('>I', out, 0x34, at[u32(b, 0x34)])
    return bytes(out)
