"""Sword/Shield GFLXPACK (.gfpak) reader: files by FNV-1a 64 hash of their path."""
import struct

def oodle(src, size):
    """an Oodle Kraken block stream, through tools/ooz-build/ooz_dec (built here from ooz's source)"""
    import os, subprocess, tempfile
    ooz = os.environ["OOZ_DEC"]
    with tempfile.TemporaryDirectory() as d:
        open(d + '/i', 'wb').write(src)
        subprocess.run([ooz, d + '/i', d + '/o', str(size)], check=True, stderr=subprocess.DEVNULL)
        return open(d + '/o', 'rb').read()

def fnv1a64(s):
    h = 0xCBF29CE484222645
    for b in s.encode():
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h

def lz4_block(src, size):
    """LZ4 block decompression (raw block, no frame)."""
    out = bytearray(); i = 0; n = len(src)
    while i < n:
        tok = src[i]; i += 1
        lit = tok >> 4
        if lit == 15:
            while True:
                b = src[i]; i += 1; lit += b
                if b != 255: break
        out += src[i:i + lit]; i += lit
        if i >= n: break
        off = src[i] | (src[i + 1] << 8); i += 2
        ml = tok & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1; ml += b
                if b != 255: break
        ml += 4
        start = len(out) - off
        if off >= ml:
            out += out[start:start + ml]
        else:
            for k in range(ml): out.append(out[start + k])
    return bytes(out[:size])

class GFPak:
    def __init__(self, path):
        d = self.data = open(path, 'rb').read()
        assert d[:8] == b'GFLXPACK', path
        ver, rel, nfiles, nfolders, ftab, habs, hfold = struct.unpack_from('<IIIIQQQ', d, 8)
        self.hashes = list(struct.unpack_from('<%dQ' % nfiles, d, habs))
        self.entries = []
        for k in range(nfiles):
            lvl, comp, dsize, csize, pad, off = struct.unpack_from('<HHIIIQ', d, ftab + k * 24)
            self.entries.append((comp, dsize, csize, off))
        self.index = {h: k for k, h in enumerate(self.hashes)}

    def read_index(self, k):
        comp, dsize, csize, off = self.entries[k]
        raw = self.data[off:off + csize]
        if comp == 0: return raw
        if comp == 1:
            import zlib; return zlib.decompress(raw)
        if comp == 2: return lz4_block(raw, dsize)
        if comp == 3: return oodle(raw, dsize)
        raise NotImplementedError('compression %d' % comp)

    def read(self, path):
        k = self.index.get(fnv1a64(path))
        return None if k is None else self.read_index(k)
