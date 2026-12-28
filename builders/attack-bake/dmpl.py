"""The places in a pack of effects (DMPL): where, when, how large and which way every set of every move plays.

The places of a key are its sets, each with a head (0x50 bytes: name, start, end, stop, conditions, group, first turn), its
places in time (0x1C bytes each), its sizes (0x14) and a list of turns (0x14), swings (0x18) and aims (0x0C)."""
import struct

from dmxk import cstr


def read(p):
    """{key: {'blob': number of the key, 'sets': [{'head': its offsets 0, 'tracks', 'scales', 'list'}]}} in the file's order"""
    if p[:4] != b'DMPL' or struct.unpack_from('>I', p, 4)[0] != 2:
        raise ValueError('no section of places')
    n, ko = struct.unpack_from('>II', p, 8)
    out = {}
    for i in range(n):
        e = ko + 0x30 * i
        ns, so, blob, table = struct.unpack_from('>4I', p, e + 32)
        sets = []
        for j in range(ns):
            s = so + 0x50 * j
            h = bytearray(p[s:s + 0x50])
            to, sco = struct.unpack_from('>II', h, 0x3C)
            struct.pack_into('>II', h, 0x3C, 0, 0)
            more = b''
            a = struct.unpack_from('>I', p, table + 4 * j)[0] if table else 0
            if a:
                t, c, m, zero = struct.unpack_from('>4H', p, a)
                if zero:
                    raise ValueError('a list of turns with an unknown part')
                more = p[a:a + 8 + 0x14 * t + 0x18 * c + 0x0C * m]
            sets.append(dict(head=bytes(h), tracks=p[to:to + 0x1C * h[0x38]], scales=p[sco:sco + 0x14 * h[0x39]], list=more))
        name = cstr(p[e:e + 32])
        if name in out:
            raise ValueError('%s has places twice' % name)
        out[name] = dict(blob=blob, sets=sets)
    return out


def write(keys):
    table, body, at = bytearray(), bytearray(), 16 + 0x30 * len(keys)
    for name, k in keys.items():
        base, sets = at + len(body), k['sets']
        head, rest = bytearray(), bytearray()
        for s in sets:
            h = bytearray(s['head'])
            if (len(s['tracks']), len(s['scales'])) != (0x1C * h[0x38], 0x14 * h[0x39]):
                raise ValueError('%s: the counts of places and sizes are wrong' % name)
            o = base + 0x50 * len(sets) + len(rest)
            struct.pack_into('>II', h, 0x3C, o, o + len(s['tracks']))
            rest += s['tracks'] + s['scales']
            head += h
        lists = 0
        if any(s['list'] for s in sets):
            lists = base + len(head) + len(rest)
            off = lists + 4 * len(sets)
            for s in sets:
                rest += struct.pack('>I', off if s['list'] else 0)
                off += len(s['list'])
            rest += b''.join(s['list'] for s in sets)
        table += struct.pack('>32s4I', name.encode()[:31], len(sets), base, k['blob'], lists)
        body += head + rest
    return struct.pack('>4sIII', b'DMPL', 2, len(keys), 16) + bytes(table) + bytes(body)
