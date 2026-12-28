"""Turns as the scripts and the player count them: degrees about x, y and z, put together as Ry Rx Rz."""
import math


def matrix(angles):
    x, y, z = [math.radians(v) for v in angles]
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    return [[cy * cz + sy * sx * sz, sy * sx * cz - cy * sz, sy * cx],
            [cx * sz, cx * cz, -sx],
            [cy * sx * sz - sy * cz, sy * sz + cy * sx * cz, cy * cx]]


def product(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def turned(m, v):
    return [sum(m[i][k] * v[k] for k in range(3)) for i in range(3)]


def angles(m, near=(0, 0, 0)):
    """the angles of a turn, those nearest to `near`"""
    sx = max(-1., min(1., -m[1][2]))
    x = math.asin(sx)
    if abs(sx) > .99999:                        # looking straight up or down: z is free
        z = math.radians(near[2])
        y = math.atan2(-m[2][0], m[0][0]) + (z if sx > 0 else -z)
    else:
        y = math.atan2(m[0][2], m[2][2])
        z = math.atan2(m[1][0], m[1][1])
    best = None
    for a in ((x, y, z), (math.pi - x, y + math.pi, z + math.pi)):
        a = [math.degrees(v) for v in a]
        a = [v + 360 * round((n - v) / 360) for v, n in zip(a, near)]
        d = sum(abs(v - n) for v, n in zip(a, near))
        if best is None or d < best[0] - 1e-6:
            best = (d, a)
    return [round(v, 4) + 0. for v in best[1]]
