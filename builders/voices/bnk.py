"""Wwise sound banks (.bnk) and packages (.pck): sections, HIRC objects, DIDX/DATA media, and AKPK file tables."""
import struct

def fnv1_32(s):
    h = 0x811C9DC5
    for c in s.lower().encode():
        h = (h * 0x01000193) & 0xFFFFFFFF
        h ^= c
    return h

def sections(d):
    p, out = 0, {}
    while p + 8 <= len(d):
        t, n = d[p:p + 4], struct.unpack_from('<I', d, p + 4)[0]
        out[t.decode('latin1')] = (p + 8, n); p += 8 + n
    return out

def hirc(d):
    s, n = sections(d)['HIRC']
    count = struct.unpack_from('<I', d, s)[0]
    p, objs = s + 4, {}
    for _ in range(count):
        kind, size, oid = struct.unpack_from('<BII', d, p)
        objs[oid] = (kind, d[p + 9:p + 5 + size])
        p += 5 + size
    return objs

def media(d):
    """{wem id: bytes} embedded in the bank"""
    sec = sections(d)
    if 'DIDX' not in sec: return {}
    s, n = sec['DIDX']; ds = sec['DATA'][0]
    out = {}
    for k in range(n // 12):
        wid, off, size = struct.unpack_from('<III', d, s + 12 * k)
        out[wid] = (ds + off, size)
    return out

def pck(path):
    """{file id: (offset, size)} of an AKPK package's streamed files (and its banks)"""
    f = open(path, 'rb'); h = f.read(28)
    assert h[:4] == b'AKPK'
    hsize, ver, langs, banks, stms = struct.unpack_from('<IIIII', h, 4)
    ext = 0
    if hsize > 20 + langs + banks + stms:
        ext = struct.unpack_from('<I', h, 24)[0]
        base = 28
    else:
        base = 24
    f.seek(base); body = f.read(langs + banks + stms + ext)
    out = {}
    def table(off, size, wide):
        if size < 4: return
        n = struct.unpack_from('<I', body, off)[0]
        es = 24 if wide else 20
        for k in range(n):
            if wide:
                fid, block, sz, offb, lang = struct.unpack_from('<QIIII', body, off + 4 + es * k)
            else:
                fid, block, sz, offb, lang = struct.unpack_from('<IIIII', body, off + 4 + es * k)
            out[fid] = (offb * block, sz)
    table(langs, banks, False)
    table(langs + banks, stms, False)
    if ext: table(langs + banks + stms, ext, True)
    return out
