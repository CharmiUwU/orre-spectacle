import os
"""gcfg.py MODEL_ID...: decode Sword's per-model Dynamax file (bin/archive/gpokemon/<id>.gfpak, the one non-shader
file: a flatbuffer naming the bone the red Dynamax cloud hangs from, with numbers): prints each field."""
import sys, struct
import gfpak
A = os.path.join(os.environ['SWORD_BIN'],'archive/gpokemon/')


def table(d, pos):
    vt = pos - struct.unpack_from('<i', d, pos)[0]
    vlen, tlen = struct.unpack_from('<HH', d, vt)
    offs = [struct.unpack_from('<H', d, vt + 4 + 2 * i)[0] for i in range((vlen - 4) // 2)]
    return [(i, o) for i, o in enumerate(offs)], vt


def cfg(mid):
    p = gfpak.GFPak(A + mid + '.gfpak')
    for i in range(len(p.hashes)):
        d = p.read_index(i)
        if d[:4] != b'BNSH':
            return d


def decode(d):
    root = struct.unpack_from('<I', d, 0)[0]
    fields, vt = table(d, root)
    out = {}
    for i, o in fields:
        if not o:
            continue
        p = root + o
        u = struct.unpack_from('<I', d, p)[0]; f = struct.unpack_from('<f', d, p)[0]
        tgt = p + u
        val = None
        if tgt < len(d) - 4:
            try:   # a sub-table or vector or string?
                n = struct.unpack_from('<I', d, tgt)[0]
                if 0 < n < 64 and tgt + 4 + n <= len(d) and all(32 <= c < 127 for c in d[tgt + 4:tgt + 4 + n]):
                    val = ('str', d[tgt + 4:tgt + 4 + n].decode())
                elif 0 < n < 32:
                    val = ('vec%d' % n, [round(struct.unpack_from('<f', d, tgt + 4 + 4 * k)[0], 3) for k in range(n)])
            except struct.error:
                pass
        out[i] = {'u32': u, 'f32': round(f, 4), 'ref': val}
    return out


if __name__ == '__main__':
    for mid in sys.argv[1:]:
        d = cfg(mid)
        print(mid, len(d))
        for k, v in decode(d).items():
            print('  field', k, v)
