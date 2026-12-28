"""The light on a picture's texels: the soft form shading of all skins, and parts that shine by themselves."""
import struct

import numpy as np

import colours
import skinbake
import swordfix
from places import edges, texels

ROOM, SHAPE, BEND = swordfix.ROOM, swordfix.LAMP, 2.2


def shade(giant, parts, w, h, key_alone=False):
    """the shading that the first conversion laid on every skin, over the picture that the parts read.
    key_alone: how far each texel faces the key light, 0..1"""
    rows = []
    for part in parts:
        v = part.triangles.reshape(-1)
        for shift in giant.shifts(part):
            row = np.zeros((len(v), 9))
            row[:, :2], row[:, 2:5] = giant.corners(part, shift).reshape(-1, 2), giant.normals[v]
            row[:, 5], row[:, 8] = 1, 1
            rows.append(row)
    rows = np.concatenate(rows).astype('<f4')
    light = dict(skinbake.LIGHT, **(dict(fill_strength=0.0, ambient=0.0, form=1.0) if key_alone else {}))
    job = struct.pack('<6I', 0x31424B53, w, h, w, h, 1 | 32)
    job += struct.pack('<3f', *skinbake.KEY)
    job += struct.pack('<6f', *(light[k] for k in ('key_strength', 'fill_strength', 'ambient', 'detail', 'form', 'ao')))
    job += struct.pack('<4f2I', 1.0, 1.0, 0.0, 0.0, *edges(parts[0].texture))
    job += bytes(64 + 80 + 5 * 8)                        # (no layers, no pictures: the shape alone)
    job += struct.pack('<I', len(rows) // 3) + rows.tobytes()
    made = skinbake.run(job, w, h)[0]
    return swordfix.LUT[np.frombuffer(bytes(made['rgba']), np.uint8).reshape(h, w, 4)[:, :, :1]] * 2.0


def form(facing, weight):
    """the shape of a part that shines by itself: brighter where it faces the key light, but Sword's own brightness on
    average, so that its light is not dimmed"""
    f = (SHAPE[0] + SHAPE[1] * np.clip(facing, 0, 1)) ** BEND
    mean = float((f[:, :, 0] * weight).sum() / max(weight.sum(), 1e-9))
    return np.minimum(f / max(mean, 1e-3), 1.25)


def finish(rgb, light, shades, glow=None):
    """the colours as the game gets them: in their shade, a light of their own over it. glow: the form of a part that shines
    by itself (its light is full from three quarters on), 1.0 for one without any"""
    if glow is None:
        q = np.minimum(light, 1.0)[:, :, None]
        v = rgb * (shades * (1 - q) + q + swordfix.GLOW * light[:, :, None])
    else:
        if not np.isscalar(glow):                        # (where colour and light fill all three colours it is white-hot: no shape there)
            hot = np.clip((1 + light) * rgb.min(2), 0, 1)[:, :, None]
            glow = glow + (np.maximum(glow, 1) - glow) * hot
        q = np.minimum(light / .75, 1.0)[:, :, None]
        v = rgb * (shades * ROOM * (1 - q) + glow * q + swordfix.GLOW * np.maximum(light[:, :, None] - 1, 0))
    return (np.minimum(v, 1) + v / np.maximum(v.max(2, keepdims=True), 1.0)) / 2


def reflection(giant, n, parts, w, h):
    """what Sword's reflection picture adds to parts, as the first conversion laid it on the body: read where the normal
    points as seen from straight ahead"""
    picture = giant.source.plain.rgba(n, 'SphereMapTex')[:, :, :3] / 255.
    reach = .85                                          # (how far out on it a normal at right angles to the view reads)
    total, count = np.zeros((h * w, 3)), np.zeros(h * w)
    for part in parts:
        corners = giant.corners(part)
        for j, b in swordfix.spread(corners, w, h, 128):
            v = np.einsum('kc,tcx->tkx', b, giant.normals[part.triangles[j]]).reshape(-1, 3)
            v /= np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)
            c = colours.sample(picture, .5 + .5 * reach * v[:, 0], .5 - .5 * reach * v[:, 1], (1, 1))
            at = texels(np.einsum('kc,tcx->tkx', b, corners[j]).reshape(-1, 2), w, h, edges(part.texture))
            count += np.bincount(at, None, w * h)
            for k in range(3):
                total[:, k] += np.bincount(at, c[:, k], w * h)
    return colours.spill(total.reshape(h, w, 3), count.reshape(h, w, 1), (1, 2, 4, 8))
