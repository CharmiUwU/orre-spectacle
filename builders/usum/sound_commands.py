"""SESD battle sequence: 'SESD', version, 0, command count, then records
[u32 start][u32 end][u32 group][u16 flag][u16 cmd][params: fixed size per cmd]."""
import struct, glob, collections, sys, json, os
def hdr(d, o):
    return struct.unpack_from('<IIIHH', d, o)
def parse(d, sizes):
    if d[-4:] == b'\xff\xff\xff\xff': d = d[:-4]
    n = struct.unpack_from('<I', d, 12)[0]
    o = 0x10; out = []
    while o + 16 <= len(d):
        s, e, g, fl, c = hdr(d, o)
        if c not in sizes: return out, 'unknown cmd %x at %x' % (c, o)
        L = sizes[c]
        out.append((s, e, g, fl, c, d[o + 16:o + 16 + L]))
        o += 16 + L
    return out, None if (o == len(d)) else 'end %x/%x count %d/%d' % (o, len(d), len(out), n)
def load_sizes():
    return {int(k, 16): v for k, v in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sizes.json'))).items()}
