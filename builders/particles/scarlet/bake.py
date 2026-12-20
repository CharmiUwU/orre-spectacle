"""Bake Scarlet VFXB sets into one MPTC v2 key using the existing Sword converter.

  bake.py OUT.bin PACK [PACK ...]      (or @list.txt)

Textures are stored once (deduplicated by source texture id and RGBA digest), converted for the GX player's display-space
maths (SPEC 3.7), sized by content (smallest power of two whose bilinear upscale stays within 3/255 RMS of the
source, at most 1024 per side and 1024x1024 texels) and written as GX I8, IA8 or RGBA8 tiles. Meshes are stored
once per source primitive id and shape.
Emitter records are rec.py's SCHEMA, with colour values moved to display space.
"""
import hashlib
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.getcwd()
sys.path.insert(0, HERE)
import rec   # noqa: E402
import play  # noqa: E402

GAMMA = 1 / 2.2
GX_I8, GX_IA8, GX_RGBA8 = 1, 3, 6
MAX_SIZE = 1024
MAX_TEXELS = 1024 * 1024   # was 512 x 512: 16 pictures lost detail (RMS up to 10.6/255); the owner wants none blurry
TOL = 3.0 / 255


def a32(x):
    return (x + 31) & ~31


# ------------------------------------------------------------------------------------------- texture conversion
def to_display(t, use):
    """float RGBA (h, w, 4) in display space for one use. use = 'lin' (texel used as linear light),
    'sq' (sampler squares it: stored with gamma 2), 'alpha' (only alpha / channel masks matter)"""
    a = play.tex_linear(t).copy()  # sRGB formats decoded to linear here
    if use == 'sq':
        a[..., :3] = (a[..., :3] ** 2) ** GAMMA
    elif use == 'lin':
        a[..., :3] = a[..., :3] ** GAMMA
    return a


def grey(a):
    return np.allclose(a[..., 0], a[..., 1], atol=1 / 255) and np.allclose(a[..., 0], a[..., 2], atol=1 / 255)


def choose_size(a):
    """smallest power-of-two size (per axis) whose bilinear upscale is within TOL RMS of the source; at most
    MAX_SIZE per axis and MAX_TEXELS in all (a 1024x128 strip keeps its 1024)"""
    h, w = a.shape[:2]
    p2 = lambda v: 1 << max(3, int(v - 1).bit_length())  # noqa: E731  GX repeat/mirror need powers of two
    W, H = min(p2(w), MAX_SIZE), min(p2(h), MAX_SIZE)
    while W * H > MAX_TEXELS:
        if W >= H:
            W //= 2
        else:
            H //= 2
    best = (W, H)
    src = a if (w, h) == best else resize(a, *best)
    for sh in range(1, 7):
        cw, ch = max(8, W >> sh), max(8, H >> sh)
        back = resize(resize(src, cw, ch), W, H)
        err = math.sqrt(float(((back - src) ** 2).mean()))
        if err <= TOL:
            best = (cw, ch)
        else:
            break
    return best


def resize(a, w, h):
    out = np.zeros((h, w, a.shape[2]), np.float32)
    for c in range(a.shape[2]):
        im = Image.fromarray(a[..., c].astype(np.float32), 'F')
        out[..., c] = np.asarray(im.resize((w, h), Image.BILINEAR if w > a.shape[1] else Image.BOX))
    return out


def gx_tiles(img8, fmt):
    """img8 uint8 (h, w, k) -> GX tiled bytes. I8 8x4 tiles; IA8 4x4 tiles of (A, I); RGBA8 4x4 tiles, 32 bytes AR
    then 32 bytes GB."""
    h, w = img8.shape[:2]
    out = bytearray()
    if fmt == GX_I8:
        for ty in range(0, h, 4):
            for tx in range(0, w, 8):
                out += img8[ty:ty + 4, tx:tx + 8, 0].tobytes()
    elif fmt == GX_IA8:
        for ty in range(0, h, 4):
            for tx in range(0, w, 4):
                blk = img8[ty:ty + 4, tx:tx + 4]
                out += np.stack([blk[..., 1], blk[..., 0]], -1).tobytes()  # A then I
    else:
        for ty in range(0, h, 4):
            for tx in range(0, w, 4):
                blk = img8[ty:ty + 4, tx:tx + 4]
                out += np.stack([blk[..., 3], blk[..., 0]], -1).tobytes()
                out += np.stack([blk[..., 1], blk[..., 2]], -1).tobytes()
    return bytes(out)


class TexTable:
    """one entry per Sword texture id. Stored values are the texture's own (no gamma change); the player applies
    the display-space approximation per emitter slot (record field tex_gamma, SPEC 3.7)."""

    def __init__(self):
        self.items = []
        self.index = {}

    def add(self, t):
        key = (t['id'], hashlib.sha256(t['rgba'].tobytes()).digest())
        if key in self.index:
            return self.index[key]
        a = play.tex_linear(t).copy()
        if t['srgb']:  # keep sRGB pictures' own (display) values
            a[..., :3] = np.where(a[..., :3] <= 0.0031308, a[..., :3] * 12.92,
                                  1.055 * np.clip(a[..., :3], 0, 1) ** (1 / 2.4) - 0.055)
        g = grey(a)
        alpha_is_r = np.allclose(a[..., 3], a[..., 0], atol=1 / 255)
        w, h = choose_size(a)
        small = resize(a, w, h) if (w, h) != (a.shape[1], a.shape[0]) else a
        q = np.clip(small * 255 + 0.5, 0, 255).astype(np.uint8)
        if g and alpha_is_r:
            fmt, img = GX_I8, q[..., :1]                       # I = R = A (GX samples I8 as I,I,I,I)
        elif g:
            fmt, img = GX_IA8, np.stack([q[..., 0], q[..., 3]], -1)
        else:
            fmt, img = GX_RGBA8, q
        data = gx_tiles(img, fmt)
        it = {'key': key, 'name': t['name'], 'id': int(t['id'], 16), 'fmt': fmt, 'w': w, 'h': h, 'data': data,
              'src': (a.shape[1], a.shape[0]), 'srgb': bool(t['srgb'])}
        self.index[key] = len(self.items)
        self.items.append(it)
        return self.index[key]


def tex_gamma(r, s, t):
    """1 = the player bends this slot's colour input towards display space with x*(2-x) (SPEC 3.7)"""
    if r['square_rgb'][s] or t['srgb']:
        return 0
    return 1 if (r['color_proc'] != 0 and r['tex_cin'][s] != 1) else 0


# ------------------------------------------------------------------------------------------- colours to display
def colour_to_display(r):
    r = dict(r)
    g = lambda v: max(0.0, v) ** GAMMA  # noqa: E731
    c = list(r['color'])
    for k in (0, 1, 2, 4, 5, 6):
        c[k] = g(c[k])
    r['color'] = c
    cv = list(r['curves'])
    for curve_i in (0, 2):  # colour 0, colour 1 keys: x y z are rgb
        for k in range(8):
            o = curve_i * 32 + 4 * k
            for j in range(3):
                cv[o + j] = g(cv[o + j])
    r['curves'] = cv
    for key in ('em_color0', 'em_color1'):
        v = list(r[key])
        r[key] = [g(v[0]), g(v[1]), g(v[2]), v[3]]
    an = list(r['anim'])
    for k in range(8):
        tgt = an[36 * k]
        if tgt >= 0 and rec.ANIM_TARGETS[int(tgt)] in ('EAC0', 'EAC1'):
            for kk in range(8):
                o = 36 * k + 4 + 4 * kk
                for j in range(3):
                    an[o + j] = g(an[o + j])
    r['anim'] = an
    r['color_scale'] = g(r['color_scale'])
    return r


# ------------------------------------------------------------------------------------------- meshes
def mesh_bytes(m):
    pos = np.asarray(m['pos'], np.float32)[:, :3]
    n = len(pos)
    nrm = m.get('nrm')
    nrm = np.asarray(nrm, np.float32)[:, :3] if nrm is not None else np.zeros((n, 3), np.float32)
    uv = m.get('uv')
    uv = np.asarray(uv, np.float32)[:, :2] if uv is not None else np.zeros((n, 2), np.float32)
    uv1 = m.get('uv1')
    uv1 = np.asarray(uv1, np.float32)[:, :2] if uv1 is not None else uv
    col = m.get('col')
    col = np.clip(np.asarray(col, np.float32)[:, :4] * 255 + 0.5, 0, 255).astype(np.uint8) if col is not None \
        else np.full((n, 4), 255, np.uint8)
    idx = np.asarray(m['idx'], np.int64).ravel()
    assert n <= 65535 and idx.max() < n and len(col) == n and len(nrm)==len(uv)==len(uv1)==n
    vb = np.concatenate([pos, nrm, uv, uv1], 1).astype('>f4').tobytes()
    return n, len(idx), vb, col.tobytes(), idx.astype('>u2').tobytes()


# ------------------------------------------------------------------------------------------- thinning
THIN_CACHE = json.load(open(os.path.join(HERE, 'reserve_limits.json' if os.environ.get('ORRE_RESERVE') else 'limits.json')))

def thinned_pack(name, thinning):
    P = play.Pack(name)
    for i, v in thinning.get(name, {}).items():
        changes = v
        r = P.records[int(i)]
        for field, value in changes.items():
            if field == 'div_circle':
                r[field] = [value, r[field][1]]
            elif field in ('rate','emit_step'):
                r[field] = value
            else: raise ValueError(field)
    return P


# ------------------------------------------------------------------------------------------- write
def bake(packs, out_path, log=print):
    tex = TexTable()
    meshes, mesh_ix = [], {}
    sets, records = [], []
    thinning = {}
    for name in packs:
        P = thinned_pack(name, THIN_CACHE)
        first = len(records)
        for r in P.records:
            r = dict(r)
            if r['mesh'] >= 0:
                m = P.meshes[r['mesh']]
                # one mesh id can name different shapes in different packs: key on the id AND the content
                key = (m['id'], hashlib.sha1(np.asarray(m['pos'], np.float32)[:, :3].tobytes() +
                                             np.asarray(m['idx'], np.int64).tobytes()).hexdigest())
                if key not in mesh_ix:
                    mesh_ix[key] = len(meshes)
                    meshes.append(m)
                r['mesh'] = mesh_ix[key]
            tx, tg = [], []
            for s, ti in enumerate(r['tex']):
                tx.append(tex.add(P.textures[ti]) if ti >= 0 else -1)
                tg.append(tex_gamma(r, s, P.textures[ti]) if ti >= 0 else 0)
            r['tex'] = tx
            r['tex_gamma'] = tg
            if r['parent'] >= 0:
                r['parent'] += first
            if r['first_child'] >= 0:
                r['first_child'] += first
            records.append(colour_to_display(r))
        sets.append({'name': name, 'first': first, 'count': len(P.records), 'top': len(P.top),
                     'missing': P.missing,
                     'tex': sorted(set(t for r in records[first:] for t in r['tex'] if t >= 0)),
                     'mesh': sorted(set(r['mesh'] for r in records[first:] if r['mesh'] >= 0))})
    # layout
    H = 0x40
    sets_off = H
    rec_off = a32(sets_off + 0x40 * len(sets))
    tex_off = a32(rec_off + rec.REC_SIZE * len(records))
    mesh_off = a32(tex_off + 0x20 * len(tex.items))
    data_off = a32(mesh_off + 0x20 * len(meshes))
    blob = bytearray()
    tex_recs = []
    for it in tex.items:
        o = data_off + len(blob)
        blob += it['data']
        blob += b'\0' * (a32(len(blob)) - len(blob))
        tex_recs.append(struct.pack('>HHBBBBIII12x', it['w'], it['h'], it['fmt'], 0, 0, 0, o, len(it['data']),
                                    it['id']))
    mesh_recs = []
    for m in meshes:
        n, ni, vb, cb, ib = mesh_bytes(m)
        o_v = data_off + len(blob); blob += vb; blob += b'\0' * (a32(len(blob)) - len(blob))
        o_c = data_off + len(blob); blob += cb; blob += b'\0' * (a32(len(blob)) - len(blob))
        o_i = data_off + len(blob); blob += ib; blob += b'\0' * (a32(len(blob)) - len(blob))
        has_col = 1 if m.get('col') is not None else 0
        mesh_recs.append(struct.pack('>IIIIIII4x', n, ni, o_v, o_c, o_i, has_col, m['id'] & 0xFFFFFFFF))
    total = data_off + len(blob)
    out = bytearray(total)
    struct.pack_into('>4sIIIIIIIIIIIII8x', out, 0, b'MPTC', 2, len(sets), sets_off, len(records), rec_off,
                     len(tex.items), tex_off, len(meshes), mesh_off, rec.REC_SIZE, 1, total, data_off)
    for i, s in enumerate(sets):
        nm = s['name'].encode()[:47]
        struct.pack_into('>48sHHHH8x', out, sets_off + 0x40 * i, nm, s['first'], s['count'], s['top'], 0)
    for i, r in enumerate(records):
        out[rec_off + rec.REC_SIZE * i:rec_off + rec.REC_SIZE * (i + 1)] = rec.pack(r)
    for i, b in enumerate(tex_recs):
        out[tex_off + 0x20 * i:tex_off + 0x20 * (i + 1)] = b
    for i, b in enumerate(mesh_recs):
        out[mesh_off + 0x20 * i:mesh_off + 0x20 * (i + 1)] = b
    out[data_off:] = blob
    open(out_path, 'wb').write(out)
    tex_bytes = sum(len(it['data']) for it in tex.items)
    info = {'file': out_path, 'bytes': total, 'sets': len(sets), 'emitters': len(records),
            'textures': len(tex.items), 'texture_bytes': tex_bytes, 'meshes': len(meshes),
            'mesh_bytes': total - data_off - tex_bytes, 'record_bytes': rec.REC_SIZE * len(records),
            'texture_list': [{'name': it['name'], 'fmt': {1: 'I8', 3: 'IA8', 6: 'RGBA8'}[it['fmt']],
                              'size': [it['w'], it['h']], 'source': list(it['src'])} for it in tex.items],
            'missing': {s['name']: s['missing'] for s in sets if s['missing']},
            'thinning': thinning,
            'pack_parts': {s['name']: {'records': s['count'] * rec.REC_SIZE, 'tex': s['tex'], 'mesh': s['mesh']}
                           for s in sets},
            'tex_bytes_each': [len(it['data']) for it in tex.items],
            'mesh_bytes_each': [len(b''.join(mesh_bytes(m)[2:])) for m in meshes],
            'pack_bytes': {s['name']: s['count'] * rec.REC_SIZE + sum(len(tex.items[t]['data']) for t in s['tex'])
                           + sum(len(b''.join(mesh_bytes(meshes[m])[2:])) for m in s['mesh'])
                           for s in sets}}
    log('%s: %d bytes, %d sets, %d emitters, %d textures (%d bytes), %d meshes' % (
        out_path, total, len(sets), len(records), len(tex.items), tex_bytes, len(meshes)))
    return info


# ------------------------------------------------------------------------------------------- reading it back
