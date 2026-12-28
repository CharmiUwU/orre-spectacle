"""Lenses, veils and cut-out edges: which triangles are not solid, and the pictures of those that are half clear."""
import numpy as np
from PIL import Image

SPOTS = np.array([((a + s / 3) / 8, (b + s / 3) / 8) for s in (1, 2) for a in range(8) for b in range(9 - s - a)])
SPOTS = np.c_[SPOTS, 1 - SPOTS.sum(1)]              # 64 places spread over a triangle: a lens is clear in its middle, not at its rim


def seen_through(picture, uvs, triangles):
    """how solid the picture is at the 64 places of each triangle, 0 to 255"""
    h, w = picture.shape[:2]
    at = np.einsum('gk,tkc->tgc', SPOTS, uvs[triangles]) % 1
    return picture[(at[..., 1] * h).astype(int) % h, (at[..., 0] * w).astype(int) % w, 3]


def area(points, triangles):
    a, b, c = (points[triangles[:, k]] for k in range(3))
    return np.linalg.norm(np.cross(b - a, c - a), axis=1)


def clear(p, triangles, picture, alpha=1.):
    """how each triangle of a material is drawn: 0 solid, 1 with the clear places of its picture cut out, 2 as glass or a veil"""
    solid = np.zeros(len(triangles), int)
    if alpha < .999:
        return solid + 2
    if picture[..., 3].min() >= 248:
        return solid
    there = seen_through(picture, p.uvs, triangles)
    half, none = ((there > 8) & (there < 248)).mean(1), (there <= 8).mean(1)
    shows, size = half + none > .05, area(p.points, triangles)
    if not shows.any():
        return solid
    return np.where(shows, 2 if (half * size)[shows].sum() > .1 * size[shows].sum() else 1, 0)


def steps(picture, uvs, triangles, points):
    """The game keeps eight steps of clearness in a picture, but a lens has mostly one all over. -> the picture without what belongs to the
    whole glass, and that number, which goes into the material: the one with which the eight steps come nearest to the picture."""
    rows = np.asarray(picture).copy()
    there, size = seen_through(rows, uvs, triangles).astype(int), area(points, triangles) + 1e-9
    much, value = np.bincount(there.ravel(), np.repeat(size, len(SPOTS)), 256), np.arange(256)
    much /= much.sum()
    low = max(8, int(np.flatnonzero(np.cumsum(much[::-1])[::-1] > .002).max()))
    off = [(much * np.abs(np.round(np.minimum(value / top, 1) * 7) / 7 * top - value)).sum() for top in range(low, 256)]
    top = low + int(np.argmin(off))
    rows[..., 3] = np.minimum(np.round(rows[..., 3] * (255 / top)), 255)
    return Image.fromarray(rows), top / 255


def piece(picture, uvs):
    """the part of a picture that these texture places use, in a size of its own (a power of two, up to 512 nothing is made smaller), and
    the places in it"""
    corner, size = np.floor(uvs.min(0)), picture.size
    uvs = uvs - corner
    if uvs.max() > 1:
        return picture, uvs + corner
    first = [int(max(np.floor(q * k) - 3, 0)) for q, k in zip(uvs.min(0), size)]
    last = [int(min(np.ceil(q * k) + 3, k)) for q, k in zip(uvs.max(0), size)]
    wide = [b - a for a, b in zip(first, last)]
    new = [min(512, 1 << int(np.ceil(np.log2(max(8, k))))) for k in wide]
    rows = np.asarray(picture.crop((*first, *last))).astype(np.float32) / 255
    rows[..., :3] *= rows[..., 3:]                  # (a clear place gives no colour)
    rows = np.stack([np.asarray(Image.fromarray(rows[..., k]).resize(new, Image.BICUBIC)) for k in range(4)], 2)
    rows[..., :3] = np.where(rows[..., 3:] > .004, rows[..., :3] / np.maximum(rows[..., 3:], .004), 0)
    return Image.fromarray((rows.clip(0, 1) * 255 + .5).astype('u1')), (uvs * size - first) / wide
