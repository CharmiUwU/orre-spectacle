"""Primitive meshes of a VFXB: the PRMA/PRIM raw meshes and the BFRES (FRES v0.9) inside G3PR.
mesh = {'id', 'name', 'pos' (N,3), 'nrm' (N,3) or None, 'col' (N,4) or None, 'uv' (N,2), 'uv1' (N,2) or None,
        'idx' (M,) uint32 triangle list}
PRIM layout (checked on all 54): u64 id; 6 x (u32 count, u32 components) for pos, normal, tangent, colour, uv0, uv1;
u32 index count; u32 offsets (from the PRIM body = section + bin offset) of pos, normal, tangent, colour, uv, index; vectors are
stored as 4 floats (uv0 = xy, uv1 = zw); indices u32.
BFRES: field offsets as BfresLibrary's Switch layout (read on the web, view-only), checked here by the meshes
coming out closed and centred (tools/prims.py --check prints bounds per mesh)."""
import struct
import numpy as np
import vfxb

NONE64 = 2 ** 64 - 1


def prim_raw(d, s):
    a = s.off + s.bin
    pid, = struct.unpack_from('<Q', d, a)
    cnt = struct.unpack_from('<12I', d, a + 8)
    nidx, = struct.unpack_from('<I', d, a + 56)
    offs = struct.unpack_from('<6I', d, a + 60)
    n = cnt[0]

    def v4(o, k):
        return np.frombuffer(d, np.float32, n * 4, a + o).reshape(n, 4)[:, :k].copy() if o else None
    pos = v4(offs[0], 3)
    nrm = v4(offs[1], 3)
    col = v4(offs[3], 4)
    uvq = v4(offs[4], 4)
    idx = np.frombuffer(d, np.uint32, nidx, a + offs[5]).copy()
    return {'id': pid, 'name': 'prim_%08x' % pid, 'pos': pos, 'nrm': nrm, 'col': col,
            'uv': uvq[:, :2].copy() if uvq is not None else np.zeros((n, 2), np.float32),
            'uv1': uvq[:, 2:4].copy() if (uvq is not None and cnt[10]) else None, 'idx': idx, 'src': 'PRIM'}


ATTR_FMT = {
    # nn::gfx AttributeFormat (type << 8 | kind): kind 1 unorm, 2 snorm, 5 float
    0x0B05: ('f4', 4, 1.0, False), 0x0B01: ('u1', 4, 255.0, True),
    0x0C05: ('f4', 4, 1.0, False),
}


def _attr_decode(buf, fmt, off, stride, n):
    t = fmt >> 8
    k = fmt & 0xFF
    # component layout by type (nn::gfx ChannelFormat): 0x02 R8, 0x09 R8G8, 0x0B R8G8B8A8, 0x0E R10G10B10A2,
    # 0x12 R16G16, 0x15 R16G16B16A16, 0x16 R32, 0x17 R32G32, 0x18 R32G32B32, 0x19 R32G32B32A32
    layouts = {0x02: ('u1', 1), 0x09: ('u1', 2), 0x0B: ('u1', 4), 0x12: ('u2', 2), 0x15: ('u2', 4), 0x16: ('f4', 1),
               0x17: ('f4', 2), 0x18: ('f4', 3), 0x19: ('f4', 4), 0x0E: ('u4', 1)}
    if t not in layouts:
        raise ValueError('attribute format %x' % fmt)
    base, nc = layouts[t]
    if t == 0x0E:
        dt = '<u4'
    elif k == 5:  # float
        dt = {'u2': '<f2', 'f4': '<f4'}[base]
    elif k == 2:
        dt = {'u1': 'i1', 'u2': '<i2'}[base]
    else:
        dt = {'u1': 'u1', 'u2': '<u2', 'u4': '<u4'}[base]
    dt = np.dtype(dt)
    out = np.zeros((n, nc), np.float32)
    raw = np.frombuffer(buf, np.uint8)
    for i in range(nc):
        cols = np.lib.stride_tricks.as_strided(raw[off + i * dt.itemsize:], shape=(n, dt.itemsize),
                                               strides=(stride, 1))
        out[:, i] = np.frombuffer(np.ascontiguousarray(cols).tobytes(), dt).astype(np.float32)
    if t == 0x0E:  # 10.10.10.2 snorm (normals)
        v = out[:, 0].astype(np.uint32)
        comps = []
        for sh in (0, 10, 20):
            x = ((v >> sh) & 1023).astype(np.int32)
            x = np.where(x >= 512, x - 1024, x)
            comps.append(np.maximum(x / 511.0, -1.0))
        return np.stack(comps, 1).astype(np.float32)
    if k == 1:
        out /= 255.0 if base == 'u1' else 65535.0
    elif k == 2:
        out = np.maximum(out / (127.0 if base == 'u1' else 32767.0), -1.0)
    return out


def bfres(b):
    """meshes of a Switch BFRES (each FSHP's first LOD mesh) -> list of dicts, keyed by model name"""
    q = lambda o: struct.unpack_from('<Q', b, o)[0]
    I = lambda o: struct.unpack_from('<I', b, o)[0]
    H = lambda o: struct.unpack_from('<H', b, o)[0]

    def name(o):
        n = H(o)
        return b[o + 2:o + 2 + n].decode('latin1')
    assert b[:4] == b'FRES'
    model_arr = q(0x28)
    nmodels = H(0xE8) if False else None
    # buffer data: header +0xB0 -> BufferInfo { u32 pad, u32 size, u64 data offset }
    binfo = q(0xB0)
    data_off = q(binfo + 8) if binfo else 0
    out = []
    # model count: walk FMDL records (0x78 bytes each) while magic matches
    m = model_arr
    while m + 4 <= len(b) and b[m:m + 4] == b'FMDL':
        mname = name(q(m + 8))
        vbufs, shapes = q(m + 0x20), q(m + 0x28)
        nv, ns = H(m + 0x68), H(m + 0x6A)
        fvtx = []
        for k in range(nv):
            v = vbufs + k * 0x58
            assert b[v:v + 4] == b'FVTX', hex(v)
            attrs = q(v + 0x08)
            sizes, strides = q(v + 0x30), q(v + 0x38)
            boff = I(v + 0x48)
            nattr, nbuf = b[v + 0x4C], b[v + 0x4D]
            nvert = I(v + 0x50)
            # buffer i starts at data_off + boff + sum of earlier sizes (each aligned to 8)
            starts, at = [], data_off + boff
            for i in range(nbuf):
                starts.append(at)
                sz = I(sizes + i * 0x10)
                at += (sz + 7) & ~7
            a = {}
            for i in range(nattr):
                r = attrs + i * 0x10
                an = name(q(r))
                fmt = struct.unpack_from('>I', b, r + 8)[0] if False else I(r + 8)
                aoff, abuf = H(r + 0x0C), b[r + 0x0E]
                stride = I(strides + abuf * 0x10)
                a[an] = (fmt, starts[abuf] + aoff, stride)
            fvtx.append((nvert, a))
        for k in range(ns):
            s = shapes + k * 0x60
            assert b[s:s + 4] == b'FSHP', hex(s)
            sname = name(q(s + 8))
            meshes = q(s + 0x18)
            # Switch FSHP points to its own FVTX at +0x10. Some Scarlet
            # meshes have several shapes with distinct buffers, even though
            # the field at +0x5c is 0 on every shape.
            vbi = (q(s + 0x10) - vbufs) // 0x58
            assert 0 <= vbi < nv and q(s + 0x10) == vbufs + vbi * 0x58
            nvert, a = fvtx[vbi]
            me = meshes
            ioff, ptype, ifmt, icount = I(me + 0x20), I(me + 0x24), I(me + 0x28), I(me + 0x2C)
            first = I(me + 0x30)
            dt = {0: np.uint8, 1: np.uint16, 2: np.uint32}[ifmt]
            idx = np.frombuffer(b, dt, icount, data_off + ioff).astype(np.uint32) + first
            mesh = {'name': mname, 'shape': sname, 'nvert': nvert, 'prim_type': ptype, 'attrs': {}}
            for an, (fmt, off, stride) in a.items():
                mesh['attrs'][an] = (hex(fmt), off, stride)
            g = lambda an: _attr_decode(b, a[an][0], a[an][1], a[an][2], nvert) if an in a else None
            mesh['pos'] = g('_p0')[:, :3]
            nn = g('_n0')
            mesh['nrm'] = nn[:, :3] if nn is not None else None
            mesh['col'] = g('_c0')
            uv = g('_u0')
            mesh['uv'] = uv[:, :2] if uv is not None else np.zeros((nvert, 2), np.float32)
            uv1 = g('_u1')
            mesh['uv1'] = uv1[:, :2] if uv1 is not None else None
            mesh['idx'] = idx
            out.append(mesh)
        m += 0x78
    return out


def load_all(d):
    """{primitive id: mesh} for one VFXB file. BFRES meshes are matched to ids through G3NT (one id per model,
    in model order) — see notes in SPEC."""
    ver, tops = vfxb.top_sections(d)
    out = {}
    for s in tops:
        if s.magic == 'PRMA':
            for ch in s.children():
                if ch.magic == 'PRIM':
                    m = prim_raw(d, ch)
                    out[m['id']] = m
        elif s.magic == 'G3PR':
            ids = []
            for ch in s.children():
                if ch.magic == 'G3NT':
                    p = ch.off + 0x20
                    while True:
                        pid, nxt, n = struct.unpack_from('<QII', d, p)
                        ids.append(pid)
                        if not nxt:
                            break
                        p += nxt
            if s.bin == vfxb.NONE or s.off + s.bin + 0x20 > len(d):
                continue
            a = s.off + s.bin
            b = d[a:a + struct.unpack_from('<I', d, a + 0x1C)[0]]  # the BFRES's own file size
            if b[:4] != b'FRES':
                continue  # G3PR without a BFRES (no mesh in this pack)
            ms = bfres(b)
            models = []
            for m in ms:
                if m['name'] not in models:
                    models.append(m['name'])
            for m in ms:
                k = models.index(m['name'])
                m['src'] = 'BFRES'
                m['id'] = ids[k] if k < len(ids) else None
                if m['id'] is not None:
                    if m['id'] in out:
                        # several shapes in one model: merge
                        o = out[m['id']]
                        base = len(o['pos'])
                        # One FSHP may omit a stream supplied by its neighbours.
                        # Fill that range with its own defaults before merging.
                        # Always keep all colour/UV streams aligned to positions.
                        for key in ('uv1', 'nrm', 'col', 'uv', 'pos'):
                            if o.get(key) is None and m.get(key) is None:continue
                            for sub in (o,m):
                                if sub.get(key) is None:
                                    sub[key] = (sub['uv'].copy() if key=='uv1' else
                                                np.ones((len(sub['pos']),4),np.float32) if key=='col' else
                                                np.zeros((len(sub['pos']),3),np.float32))
                            o[key] = np.concatenate([o[key], m[key]])
                        o['idx'] = np.concatenate([o['idx'], m['idx'] + base])
                    else:
                        out[m['id']] = m
    return out
