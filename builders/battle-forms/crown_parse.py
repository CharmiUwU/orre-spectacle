"""crown_parse.py PTCL OUTDIR: the Stellar Tera crown's primitives (the G3PR section's BFRES, Switch 0.9) and textures
(the GRTF section's BNTX) out of Scarlet's effect/battle_ej/ej_99/ej_crown99.ptcl: one OBJ + JSON per model (positions in
metres, as stored; normals; uv0; colour0), every texture as PNG. Read-only on the source."""
import sys, os, struct, json
import bntx
from PIL import Image

def parse_bfres(d):
    def q(o): return struct.unpack_from('<Q', d, o)[0]
    def s(o):
        n = struct.unpack_from('<H', d, o)[0]; return d[o + 2:o + 2 + n].decode()
    pool = 0x3000   # (memory pool start: the RLT's buffer sections and the header's pool info agree)
    pool = struct.unpack_from('<I', d, 0x3c0 + 8)[0] or pool
    nmod = struct.unpack_from('<H', d, 0xdc)[0]
    out = []
    for k in range(nmod):
        m = q(0x28) + k * 0x78
        name = s(q(m + 8))
        vtx, shp, mat = q(m + 0x20), q(m + 0x28), q(m + 0x38)
        # vertex buffer
        attr_off = q(vtx + 8)
        size_off, stride_off = q(vtx + 0x30), q(vtx + 0x38)
        boff = struct.unpack_from('<I', d, vtx + 0x48)[0]
        nattr, nbuf = d[vtx + 0x4c], d[vtx + 0x4d]
        nv = struct.unpack_from('<I', d, vtx + 0x50)[0]
        strides = [struct.unpack_from('<I', d, stride_off + 0x10 * b)[0] for b in range(nbuf)]
        sizes = [struct.unpack_from('<I', d, size_off + 0x10 * b)[0] for b in range(nbuf)]
        bstart = [pool + boff]
        for b in range(1, nbuf):
            bstart.append(bstart[-1] + ((sizes[b - 1] + 7) // 8) * 8)
        cols = {}
        for a in range(nattr):
            o = attr_off + a * 0x10
            an = s(q(o)); fmt = struct.unpack_from('>H', d, o + 8)[0]; off, bi = struct.unpack_from('<HH', d, o + 0xc)
            vals = []
            for v in range(nv):
                p = bstart[bi] + v * strides[bi] + off
                if fmt == 0x0518: vals.append(struct.unpack_from('<3f', d, p))
                elif fmt == 0x0515: vals.append(struct.unpack_from('<4e', d, p))
                elif fmt == 0x0112: vals.append(tuple(x / 65535 for x in struct.unpack_from('<2H', d, p)))
                elif fmt == 0x0512: vals.append(struct.unpack_from('<2e', d, p))
                elif fmt == 0x020e:
                    w = struct.unpack_from('<I', d, p)[0]
                    def sn(x, bits=10):
                        x &= (1 << bits) - 1
                        if x >= 1 << (bits - 1): x -= 1 << bits
                        return max(-1.0, x / ((1 << (bits - 1)) - 1))
                    vals.append((sn(w), sn(w >> 10), sn(w >> 20)))
                elif fmt in (0x0b0b, 0x010b): vals.append(tuple(x / 255 for x in d[p:p + 4]))
                elif fmt == 0x0109: vals.append(tuple(x / 255 for x in d[p:p + 2]))
                elif fmt == 0x0209: vals.append(tuple(max(-1, (x - 256 if x > 127 else x) / 127) for x in d[p:p + 2]))
                elif fmt == 0x020b: vals.append(tuple(max(-1, (x - 256 if x > 127 else x) / 127) for x in d[p:p + 4]))
                else:
                    vals = None; print('  unknown format %04x for %s' % (fmt, an)); break
            if vals is not None:
                cols[an] = vals
        # shape -> mesh -> indices
        mesh = q(shp + 0x18)
        sub = q(mesh)
        ptype, ifmt, icount = struct.unpack_from('<3I', d, mesh + 0x24)
        foff = struct.unpack_from('<I', d, mesh + 0x20)[0]
        sz = 2 if ifmt == 1 else 4 if ifmt == 2 else 1
        idx = struct.unpack_from('<%d%s' % (icount, 'H' if sz == 2 else 'I' if sz == 4 else 'B'), d, pool + foff)
        # material textures (names)
        tex_names = []
        tarr = q(mat + 0x28)   # texture name array (FMAT +0x28 in 0.9: pointer to array of name pointers)
        ntex = d[mat + 0xa6] if mat + 0xa6 < len(d) else 0
        out.append({'name': name, 'nv': nv, 'attrs': {k2: len(v) for k2, v in cols.items()}, 'cols': cols,
                    'tris': [idx[i:i + 3] for i in range(0, len(idx) - 2, 3)], 'ptype': ptype, 'mat_name': s(q(mat + 8))})
    return out

