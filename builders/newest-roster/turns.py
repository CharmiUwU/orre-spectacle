"""Turns as quaternions and as the three angles a motion keeps (about x, then y, then z)."""
import math

import numpy as np

ROUND = 2 * math.pi


def quaternions(angles):
    c, s = np.cos(angles / 2), np.sin(angles / 2)
    cx, cy, cz = c[..., 0], c[..., 1], c[..., 2]
    sx, sy, sz = s[..., 0], s[..., 1], s[..., 2]
    return np.stack([cx * cy * cz + sx * sy * sz, sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz,
                     cx * cy * sz - sx * sy * cz], -1)


def apart(a, b):
    """degrees between two turns"""
    return np.degrees(2 * np.arccos(np.clip(np.abs((a * b).sum(-1)), 0, 1)))


def halfway(q):
    """half way from each frame to the next, the short way round"""
    a, b = q[:, :-1], q[:, 1:]
    side = np.sign((a * b).sum(-1, keepdims=True))
    side[side == 0] = 1
    m = a + b * side
    return m / np.maximum(np.linalg.norm(m, axis=-1, keepdims=True), 1e-9)


def angles(q, near):
    """the three angles of one turn, of all ways to write it the nearest to `near`"""
    w, x, y, z = q
    m = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                  [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                  [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])
    up, ways = max(-1.0, min(1.0, -m[2, 0])), []
    if abs(up) < .9999995:
        a = np.array([math.atan2(m[2, 1], m[2, 2]), math.asin(up), math.atan2(m[1, 0], m[0, 0])])
        ways += [a, np.array([a[0] + math.pi, math.pi - a[1], a[2] + math.pi])]
    # close to straight up or down the first and the third angle turn about nearly the same axis: hold the third
    c, s = math.cos(near[2]), math.sin(near[2])
    m = np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]]) @ m
    held = np.array([math.atan2(-m[1, 2], m[1, 1]), math.atan2(-m[2, 0], m[0, 0]), near[2]])
    if float(apart(quaternions(held), np.array([w, x, y, z]))) < .35:
        ways.append(held)
    ways = [v + ROUND * np.round((near - v) / ROUND) for v in ways]
    return min(ways, key=lambda v: ((v - near) ** 2).sum())
