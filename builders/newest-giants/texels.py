"""Pictures as the console keeps them, from and to RGBA rows from the top."""
import os
import struct
import subprocess
import tempfile

import numpy as np

I8, IA4, RGBA8, CMPR = 1, 2, 6, 14


def order(w, h):
    """for every 4x4 block of a CMPR picture as stored: its first texel's column and row"""
    tw, th = (w + 7) // 8, (h + 7) // 8
    k = np.arange(tw * th * 4)
    return k // 4 % tw * 8 + (k & 1) * 4, k // 4 // tw * 8 + (k >> 1 & 1) * 4


def _block():
    return np.tile(np.arange(4), 4), np.repeat(np.arange(4), 4)


def cmpr(im):
    """RGBA rows -> CMPR; texels of an opacity under 128 are clear"""
    h, w = im.shape[:2]
    with tempfile.TemporaryDirectory() as folder:
        given, made = folder + '/in', folder + '/out'
        with open(given, 'wb') as f:
            f.write(struct.pack('<2I', w, h) + im[::-1].tobytes())
        subprocess.run([os.environ['NEWEST_TOOLS'] + '/skin3', 'cmpr', given, made], check=True)
        with open(made, 'rb') as f:
            made = f.read()
    n = struct.unpack_from('<I', made)[0]
    left = np.frombuffer(made, '<u4', n, 4).astype(int)
    out = bytearray(made[4 + 4 * n:])
    x, y = order(w, h)
    gx, gy = _block()
    for k in left:                                       # (blocks with clear texels, and those past the edge)
        out[k * 8:k * 8 + 8] = _holed(im[np.minimum(y[k] + gy, h - 1), np.minimum(x[k] + gx, w - 1)])
    return _mended(im, bytes(out))


def _mended(im, blocks):
    """the same blocks, but where three or more colours meet in one the pair of colours that leaves no texel far off (least
    squares may give one texel up, and that is seen as a dot)"""
    h, w = im.shape[:2]
    x, y = order(w, h)
    gx, gy = _block()
    px = im[np.minimum(y[:, None] + gy, h - 1), np.minimum(x[:, None] + gx, w - 1)]
    a = np.frombuffer(blocks, '>u2').reshape(-1, 4).astype(np.int64)

    def full(v):
        return np.stack([(v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31], -1).astype(np.float32)

    def mixes(u, v):
        return np.stack([u, v, np.floor((2 * u + v) / 3), np.floor((u + 2 * v) / 3)], -2)

    def level(v, top):
        return np.round(np.clip(v, 0, 255) * top / 255).astype(np.int64)

    def packed(v):
        return level(v[..., 0], 31) << 11 | level(v[..., 1], 63) << 5 | level(v[..., 2], 31)

    c = px[:, :, :3].astype(np.float32)
    chosen = (a[:, 2] << 16 | a[:, 3])[:, None] >> (30 - 2 * np.arange(16)) & 3
    now = ((np.take_along_axis(mixes(full(a[:, 0]), full(a[:, 1])), chosen[:, :, None], 1) - c) ** 2).sum(2)
    bad = np.nonzero((now.max(1) > 32 ** 2) & (px[:, :, 3].min(1) >= 128) & (a[:, 0] > a[:, 1]))[0]
    out = bytearray(blocks)
    i, j = np.triu_indices(16, 1)
    for k in range(0, len(bad), 96):
        n = bad[k:k + 96]
        first, second = c[n][:, i], c[n][:, j]
        u = packed(np.concatenate([first, 2 * first - second, first, (3 * first - second) / 2], 1))
        v = packed(np.concatenate([second, 2 * second - first, (3 * second - first) / 2, second], 1))
        d = ((c[n][:, None, :, None] - mixes(full(u), full(v))[:, :, None]) ** 2).sum(4)
        near = d.argmin(3)
        e = (d.min(3) ** 2).sum(2)
        best, m = e.argmin(1), np.arange(len(n))
        for t in np.nonzero((e[m, best] < .8 * (now[n] ** 2).sum(1)) & (u[m, best] != v[m, best]))[0]:
            p, q, z = int(u[t, best[t]]), int(v[t, best[t]]), near[t, best[t]]
            if p < q:
                p, q, z = q, p, np.array([1, 0, 3, 2])[z]
            out[n[t] * 8:n[t] * 8 + 8] = struct.pack('>HHI', p, q, _bits(z))
    return bytes(out)


def _bits(chosen):
    out = 0
    for k in chosen:
        out = out << 2 | int(k)
    return out


def _holed(px):
    """a block with clear texels: two colours, the mix between them, and clear"""
    solid = px[:, 3] >= 128
    c = px[solid, :3].astype(float)
    if not len(c):
        return struct.pack('>HHI', 0, 0xFFFF, 0xFFFFFFFF)

    def level(v, n):
        return np.clip(np.round(v * ((1 << n) - 1) / 255), 0, (1 << n) - 1).astype(int)

    def full(v):
        return np.array([(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31])

    mean = c.mean(0)
    axis = np.linalg.svd(c - mean, full_matrices=False)[2][0] if len(c) > 1 else np.array([1., 0, 0])
    t, best = (c - mean) @ axis, None
    for lo, hi in ((t.min(), t.max()), (np.percentile(t, 15), np.percentile(t, 85))):
        a, b = sorted(int(level(v[0], 5) << 11 | level(v[1], 6) << 5 | level(v[2], 5))
                      for v in (np.clip(mean + axis * lo, 0, 255), np.clip(mean + axis * hi, 0, 255)))
        colours = np.stack([full(a), full(b), (full(a) + full(b)) / 2])
        d = ((px[:, None, :3].astype(float) - colours[None]) ** 2).sum(2)
        e = float(d.min(1)[solid].sum())
        if best is None or e < best[0]:
            best = e, struct.pack('>HHI', a, b, _bits(np.where(solid, d.argmin(1), 3)))
    return best[1]


def rgba8(im):
    """4x4 tiles: sixteen pairs of opacity and red, then sixteen of green and blue"""
    h, w = im.shape[:2]
    t = im.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    return np.concatenate([t[:, :, [3, 0]].reshape(-1, 32), t[:, :, [1, 2]].reshape(-1, 32)], 1).tobytes()


def _tiled(bytes_):
    h, w = bytes_.shape
    return bytes_.reshape(h // 4, 4, w // 8, 8).transpose(0, 2, 1, 3).tobytes()


def ia4(opacity, grey):
    """one grey (0..15) with an opacity (0..255) of its own a texel"""
    return _tiled(np.round(opacity / 17).astype(np.uint8) << 4 | grey)


def i8(v):
    """one brightness (0..255) a texel"""
    return _tiled(v)


def i4(v):
    """sixteen steps of brightness (0..255), two texels a byte"""
    h, w = v.shape
    t = np.round(v / 17).astype(np.uint8).reshape(h // 8, 8, w // 8, 8).transpose(0, 2, 1, 3).reshape(-1, 2)
    return (t[:, 0] << 4 | t[:, 1]).tobytes()


def unpack(im):
    """a CMPR picture of a finished model -> RGBA rows"""
    if im.format != CMPR:
        raise ValueError('A picture of kind %d is not expected in a giant.' % im.format)
    w, h = im.width, im.height
    a = np.frombuffer(im.data, '>u2')[:(w + 7) // 8 * ((h + 7) // 8) * 16].reshape(-1, 4).astype(int)
    colour = np.empty((len(a), 4, 4), np.uint8)
    for k in (0, 1):
        r, g, b = a[:, k] >> 11, a[:, k] >> 5 & 63, a[:, k] & 31
        colour[:, k] = np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 0 * r + 255], 1)
    p, q, four = colour[:, 0].astype(int), colour[:, 1].astype(int), (a[:, 0] > a[:, 1])[:, None]
    colour[:, 2] = np.where(four, (p * 2 + q) // 3, (p + q) // 2)
    colour[:, 3] = np.where(four, (p + q * 2) // 3, (p + q) // 2)
    colour[:, 3, 3] = np.where(four[:, 0], 255, 0)
    chosen = (a[:, 2] << 16 | a[:, 3])[:, None] >> (30 - 2 * np.arange(16)) & 3
    x, y = order(w, h)
    gx, gy = _block()
    out = np.zeros(((h + 7) // 8 * 8, (w + 7) // 8 * 8, 4), np.uint8)
    out[y[:, None] + gy, x[:, None] + gx] = np.take_along_axis(colour, chosen[:, :, None], 1)
    return out[:h, :w].copy()


def half(im):
    """half the size, the colour weighted by its opacity"""
    h, w = im.shape[:2]
    p = im.astype(float).reshape(h // 2, 2, w // 2, 2, 4).transpose(0, 2, 1, 3, 4).reshape(h // 2, w // 2, 4, 4)
    a = p[:, :, :, 3:]
    colour = np.where(a.sum(2) > 0, (p[:, :, :, :3] * a).sum(2) / np.maximum(a.sum(2), 1e-9), p[:, :, :, :3].mean(2))
    return np.round(np.concatenate([colour, a.mean(2)], 2)).astype(np.uint8)
