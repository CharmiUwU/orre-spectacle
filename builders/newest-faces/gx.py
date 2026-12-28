"""The pictures' formats. A face or a whole picture: a header of 0x80 bytes, then 4 x 4 tiles of alpha-red and green-blue pairs. A box icon: how many
colours, the colours, then a byte a pixel. A sharp picture is found by its name, which holds a hash of the small one's texels."""
import struct

import numpy as np

MASK = (1 << 64) - 1
P1, P2, P3, P4, P5 = 0x9E3779B185EBCA87, 0xC2B2AE3D27D4EB4F, 0x165667B19E3779F9, 0x85EBCA77C2B2AE63, 0x27D4EB2F165667C5


def be32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def tiles(w, h):
    """for every texel of the stored tiles, in order: its y and its x; how many tiles there are across and down"""
    across, down = (w + 3) // 4, (h + 3) // 4
    t = np.arange(across * down)
    y = (t // across * 4)[:, None] + np.repeat(np.arange(4), 4)[None]
    x = (t % across * 4)[:, None] + np.tile(np.arange(4), 4)[None]
    return y, x, across, down


def encode(im):
    """RGBA picture -> the file of a face or a whole picture"""
    h, w = im.shape[:2]
    y, x, across, down = tiles(w, h)
    inside = (y < h) & (x < w)
    px = np.where(inside[:, :, None], im[np.minimum(y, h - 1), np.minimum(x, w - 1)], 0).astype(np.uint8)
    out = np.zeros((across * down, 64), np.uint8)
    out[:, 0:32:2], out[:, 1:32:2] = px[:, :, 3], px[:, :, 0]
    out[:, 32:64:2], out[:, 33:64:2] = px[:, :, 1], px[:, :, 2]
    head = bytearray(0x80)
    struct.pack_into('>HHBB', head, 0, w, h, 32, 1)
    struct.pack_into('>I', head, 8, 0x45)
    struct.pack_into('>I', head, 0x28, 0x80)
    return bytes(head) + out.tobytes()


def decode(b):
    w, h = struct.unpack_from('>HH', b, 0)
    y, x, across, down = tiles(w, h)
    if be32(b, 8) != 0x45 or be32(b, 0x28) != 0x80 or len(b) != 0x80 + across * down * 64:
        raise ValueError('Not a picture of RGBA8 tiles')
    t = np.frombuffer(b, np.uint8, offset=0x80).reshape(across * down, 64)
    im = np.zeros((down * 4, across * 4, 4), np.uint8)
    im[y, x] = np.stack([t[:, 1:32:2], t[:, 32:64:2], t[:, 33:64:2], t[:, 0:32:2]], 2)
    return im[:h, :w]


def rgb5a3(px):
    p = px.astype(np.uint32)
    r, g, b, a = p[..., 0], p[..., 1], p[..., 2], p[..., 3]
    return np.where(a >= 0xE0, 0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3,
                    (a >> 5) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4).astype(np.uint16)


def from_rgb5a3(v):
    v = np.asarray(v, np.uint32)
    out = np.zeros(v.shape + (4,), np.uint8)
    solid = v & 0x8000 != 0
    for i, (five, four) in enumerate(((10, 8), (5, 4), (0, 0))):
        c = v >> five & 31
        out[..., i] = np.where(solid, c << 3 | c >> 2, (v >> four & 15) * 17)
    a = v >> 12 & 7
    out[..., 3] = np.where(solid, 255, a << 5 | a << 2 | a >> 1)
    return out


def colours(im):
    """RGBA picture -> a box icon's file: colour 0 is clear, then the most used ones first, at most 256; the rest take the nearest"""
    v = np.where(im[:, :, 3] >> 5, rgb5a3(im), 0).astype(np.uint16)
    used, count = np.unique(v[v != 0], return_counts=True)
    used = used[np.lexsort((used, -count))]
    pal = used[:255]
    table = np.zeros(65536, np.uint8)
    table[pal] = np.arange(1, len(pal) + 1)
    if len(used) > 255:
        near = from_rgb5a3(pal).astype(np.int32)
        for c in used[255:]:
            one = from_rgb5a3(np.array([c], np.uint16)).astype(np.int32)
            table[c] = 1 + int(((near - one) ** 2).sum(1).argmin())
    b = struct.pack('>HH', len(pal) + 1, 0) + np.concatenate([[0], pal]).astype('>u2').tobytes()
    b += bytes(-len(b) % 4) + table[v].tobytes()
    return b + bytes(-len(b) % 4)


def split_colours(b, w, h):
    """a box icon's file -> its colours as stored (filled up to 256) and its pixels"""
    n = struct.unpack_from('>H', b, 0)[0]
    return b[4:4 + n * 2] + bytes(512 - n * 2), np.frombuffer(b, np.uint8, w * h, (4 + n * 2 + 3) & ~3).reshape(h, w)


def xxh64(b):
    def rot(x, r):
        return ((x << r) | (x >> (64 - r))) & MASK

    def step(a, i):
        return rot((a + i * P2) & MASK, 31) * P1 & MASK
    n, at = len(b), 0
    if n >= 32:
        words = struct.unpack('<%dQ' % (n // 32 * 4), b[:n // 32 * 32])
        v = [(P1 + P2) & MASK, P2, 0, -P1 & MASK]
        for k in range(4):
            a = v[k]
            for i in words[k::4]:
                a = rot((a + i * P2) & MASK, 31) * P1 & MASK
            v[k] = a
        h = (rot(v[0], 1) + rot(v[1], 7) + rot(v[2], 12) + rot(v[3], 18)) & MASK
        for a in v:
            h = ((h ^ step(0, a)) * P1 + P4) & MASK
        at = n // 32 * 32
    else:
        h = P5
    h = (h + n) & MASK
    while n - at >= 8:
        h ^= step(0, struct.unpack_from('<Q', b, at)[0])
        h = (rot(h, 27) * P1 + P4) & MASK
        at += 8
    if n - at >= 4:
        h ^= struct.unpack_from('<I', b, at)[0] * P1 & MASK
        h = (rot(h, 23) * P2 + P3) & MASK
        at += 4
    while at < n:
        h ^= b[at] * P5 & MASK
        h = rot(h, 11) * P1 & MASK
        at += 1
    h ^= h >> 33
    h = h * P2 & MASK
    h ^= h >> 29
    h = h * P3 & MASK
    return h ^ h >> 32


def indexed_name(w, h, texels, pal):
    """the name of a 256-colour texture's sharp picture: its texels and the part of the palette they use"""
    lo, hi = min(texels), max(texels)
    return 'tex1_%dx%d_%016x_%016x_9.png' % (w, h, xxh64(texels), xxh64(pal[2 * lo:2 * (hi + 1)]))


def face_name(b):
    """the name of a face's sharp picture: XD keeps a face as RGB5A3 tiles that are clear outside each square's circle"""
    im = decode(b)
    h, w = im.shape[:2]
    y, x, _, _ = tiles(w, h)
    inside = (y < h) & (x < w)
    v = rgb5a3(np.where(inside[:, :, None], im[np.minimum(y, h - 1), np.minimum(x, w - 1)], 0))
    dx, dy = x * 2 - 41, (y % 42) * 2 - 41
    v = np.where(dx * dx + dy * dy > 45 * 45, 0, v).astype(np.uint16)
    return 'tex1_%dx%d_%016x_5.png' % (w, h, xxh64(v.astype('>u2').tobytes()))
