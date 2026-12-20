"""Decode the effect textures (BNTX inside each VFXB's GRTF) to RGBA PNGs with the texture's channel swizzle applied
(what the GPU's sampler returns), first mip, full size.

Format word (BRTI +0x1C): high byte = nn::gfx ImageFormat type, low byte = 01 UNORM / 06 SRGB.
Types seen in the 372 packs: 0x02 R8, 0x07 R5G6B5, 0x09 R8G8, 0x1a BC1, 0x1c BC3, 0x1d BC4, 0x1e BC5, 0x20 BC7.
Channel selector (BRTI +0x58, 4 bytes for R,G,B,A): 0 zero, 1 one, 2 R, 3 G, 4 B, 5 A  (seen: RRRR, RGGG, RRRG,
RGBA, RGB1).
Library use: get(tid) -> dict(name, w, h, srgb, rgba ndarray uint8 HxWx4), cached in work/tex/."""
import os, sys, struct, json, glob, subprocess, tempfile
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vfxb

HERE = os.environ['ORRE_FX']
TEXDEC = os.environ['TEXDEC']
TYPES = {0x02: 'r8', 0x07: 'r5g6b5', 0x09: 'rg8', 0x1a: 'bc1', 0x1b: 'bc2', 0x1c: 'bc3', 0x1d: 'bc4', 0x1e: 'bc5', 0x20: 'bc7', 0x0b: 'rgba8'}   # (MOVES: 0x0b R8G8B8A8 appears in move packs)
OUT = os.path.join(HERE, 'work', 'tex')


def brtis(b):
    at = 0
    while True:
        at = b.find(b'BRTI', at)
        if at < 0:
            return
        s = at
        mips, = struct.unpack_from('<H', b, s + 0x16)
        fmt, = struct.unpack_from('<I', b, s + 0x1C)
        w, h = struct.unpack_from('<ii', b, s + 0x24)
        layout, = struct.unpack_from('<i', b, s + 0x34)
        size, = struct.unpack_from('<I', b, s + 0x50)
        cs = tuple(b[s + 0x58:s + 0x5C])
        name_ptr, = struct.unpack_from('<Q', b, s + 0x60)
        ptrs, = struct.unpack_from('<Q', b, s + 0x70)
        n, = struct.unpack_from('<H', b, name_ptr)
        name = b[name_ptr + 2:name_ptr + 2 + n].decode('ascii', 'replace')
        offs = struct.unpack_from('<%dQ' % max(1, mips), b, ptrs)
        end = offs[1] if mips > 1 else offs[0] + size
        yield {'name': name, 'type': fmt >> 8, 'srgb': (fmt & 0xFF) == 6, 'w': w, 'h': h, 'bhl': layout & 7,
               'mips': mips, 'swizzle': cs, 'mip0': b[offs[0]:end]}
        at += 4


def decode(t):
    kind = TYPES[t['type']]
    dk = {'r5g6b5': 'rg8'}.get(kind, kind)
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, 'i'), os.path.join(d, 'o')
        open(src, 'wb').write(t['mip0'])
        subprocess.run([TEXDEC, dk, str(t['w']), str(t['h']), str(t['bhl']), src, dst], check=True)
        raw = np.frombuffer(open(dst, 'rb').read(), np.uint8)
    # texdec writes only the actual rows and columns, trimming BC blocks.
    W,H=t['w'],t['h']
    px=raw.reshape(H,W,4).astype(np.float32)/255.0
    # native channels (R, G, B, A) as the GPU sees them before the selector
    nat = np.zeros_like(px)
    nat[..., 3] = 1.0
    if kind in ('bc4', 'r8'):
        nat[..., 0] = px[..., 0]
    elif kind == 'bc5':
        nat[..., 0] = px[..., 0]; nat[..., 1] = px[..., 1]
    elif kind == 'rg8':
        nat[..., 0] = px[..., 0]; nat[..., 1] = px[..., 3]
    elif kind == 'r5g6b5':
        v = (px[..., 0] * 255 + 0.5).astype(np.uint32) | ((px[..., 3] * 255 + 0.5).astype(np.uint32) << 8)
        nat[..., 0] = (v & 31) / 31.0; nat[..., 1] = ((v >> 5) & 63) / 63.0; nat[..., 2] = (v >> 11) / 31.0
    else:
        nat = px
    out = np.zeros_like(px)
    for c, sel in enumerate(t['swizzle']):
        out[..., c] = 0.0 if sel == 0 else 1.0 if sel == 1 else nat[..., sel - 2]
    return (out * 255 + 0.5).astype(np.uint8)


_index = None


def index():
    """texture id -> (pack, name): local packs first, then the all-packs index"""
    global _index
    if _index is None:
        _index = {}
        ti = json.load(open(os.path.join(HERE, 'work', 'texindex.json')))
        for k, v in ti.items():
            _index[int(k, 16)] = v
    return _index


def _vfxb_bytes(pack):
    p = os.path.join(HERE, 'work', 'vfxb', pack + '.vfxb')
    if os.path.exists(p):
        return open(p, 'rb').read()
    sys.path.insert(0, os.environ['ORRE_MODELS'])
    import gfpak
    R = os.environ['ORRE_SWORD']+'/bin/archive/'
    if pack.startswith('g_effect#'):
        return gfpak.GFPak(R + 'g_effect/g_effect.gfpak').read_index(int(pack.split('#')[1]))
    return gfpak.GFPak(R + 'battle/effect/%s.gfpak' % pack).read_index(0)


_cache = {}


def get(tid, prefer_pack=None):
    """decoded texture for a sampler's texture id (None if no pack holds it)"""
    if tid in _cache:
        return _cache[tid]
    os.makedirs(OUT, exist_ok=True)
    meta_p = os.path.join(OUT, '%08x.json' % tid)
    if os.path.exists(meta_p):
        m = json.load(open(meta_p))
        m['rgba'] = np.asarray(Image.open(os.path.join(OUT, '%08x.png' % tid)).convert('RGBA'))
        _cache[tid] = m
        return m
    cands = index().get(tid, [])
    if prefer_pack:
        cands = sorted(cands, key=lambda c: c[0] != prefer_pack)
    if not cands:
        _cache[tid] = None
        return None
    pack, name = cands[0]
    v = vfxb.load(_vfxb_bytes(pack))
    t = next((x for x in brtis(v['bntx']) if x['name'] == name), None)
    if t is None:
        _cache[tid] = None
        return None
    rgba = decode(t)
    Image.fromarray(rgba, 'RGBA').save(os.path.join(OUT, '%08x.png' % tid))
    m = {'id': '%08x' % tid, 'name': name, 'pack': pack, 'w': t['w'], 'h': t['h'], 'srgb': t['srgb'],
         'type': TYPES[t['type']], 'swizzle': list(t['swizzle']), 'mips': t['mips'], 'holders': len(cands)}
    json.dump(m, open(meta_p, 'w'))
    m['rgba'] = rgba
    _cache[tid] = m
    return m
