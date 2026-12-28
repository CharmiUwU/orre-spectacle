"""The light that comes up from the ground round Gengar's limbs.

In Sword a body is lit from below with a colour of its own: by its height over the ground, and by a cloud that lies on the screen
and climbs. Here the triangles that lie low are drawn once more over themselves and add that light, the cloud laid round each limb.
The game adds colours as they are shown, not as light: the strength is bent so that the sums come out as Sword's."""
import struct

import numpy as np

import colours
import new_parts
import replace
import running
import sword_clips
import swordfix
import texels
from left_out import one_colour
from running import DOWN, SHARE, Lies, Run
from source import UNIT

OVER = .12                             # (of Sword's units: how far the light stands out from the body)
SLOPE = 64                             # (texels from the ground to the light's upper end)
SAME = .02                             # (points as near as this hang together)


def _heights(giant, parts, w, h):
    """the height over the ground (in Sword's units) of every texel that parts show, and which texels those are"""
    total, count = np.zeros((h, w)), np.zeros((h, w))
    for part in parts:
        for t, y in zip(giant.corners(part) * (w, h) - .5, giant.points[part.triangles][:, :, 1] / UNIT):
            x0, y0 = np.floor(t.min(0)).astype(int).clip(0)
            x1, y1 = np.minimum(np.ceil(t.max(0)).astype(int) + 1, (w, h))
            a, b = t[1] - t[0], t[2] - t[0]
            size = a[0] * b[1] - a[1] * b[0]
            u, v = np.meshgrid(np.arange(x0, x1) - t[0, 0], np.arange(y0, y1) - t[0, 1])
            p, q, edge = (u * b[1] - v * b[0]) / size, (v * a[0] - u * a[1]) / size, .75 / abs(size) ** .5
            on, there = (p > -edge) & (q > -edge) & (p + q < 1 + edge), (slice(y0, y1), slice(x0, x1))
            total[there][on] += (y[0] + p * (y[1] - y[0]) + q * (y[2] - y[0]))[on]
            count[there][on] += 1
    return total / np.maximum(count, 1), count > 0


def _beside(a):
    return [np.roll(a, step, axis) for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1))]


def _unlit(giant, n, parts, colour, top):
    """the parts' picture without the standing light that the first conversion painted on them: toward the colour by .65 of the
    height's share to the power of 1.5, the shape's shading over it. (the picture's colours, the texels that lay in the light)"""
    look, box, picture = giant.source.info.look(n), giant.fit(parts[0])[0], parts[0].texture.image
    old = giant.look.picture(picture)[:, :, :3].astype(float)
    h, w = old.shape[:2]
    height, on = _heights(giant, parts, w, h)
    u, v = np.meshgrid(colours.across(box, w), colours.down(box, h))
    plain = colours.layer(running.picture(giant.source, n)[:, :, :3].astype(np.float32), look, 'C', u.ravel(), v.ravel()).reshape(h, w, 3)
    share = (np.clip((top - height) / top, 0, 1) ** 1.5 * .65 * on)[:, :, None]
    painted = running.linear(plain * (1 - share) + np.array([int(255 * x ** (1 / 2.2) + .5) for x in colour], float) * share)
    shade = running.linear(old).sum(2) / np.maximum(painted.sum(2), 1e-6)
    off = np.abs(colours.display(painted * shade[:, :, None]) * 255 - old).max(2)
    low, good = on & (share[:, :, 0] > .004), on & (off <= 8)
    shade = np.where(good, shade, 0)
    for _ in range(12):                                  # (at the edges of its fields the painting ended a texel off: the neighbours' shade)
        total, count = sum(_beside(shade * good)), sum(x.astype(float) for x in _beside(good))
        new = ~good & (count > 0)
        shade[new] = (total / np.maximum(count, 1))[new]
        good = good | new
    near = low
    for _ in range(3):
        near = np.logical_or.reduce([near] + _beside(near))
    rgb = np.where((near & good)[:, :, None], colours.display(running.linear(plain) * shade[:, :, None]) * 255, old).clip(0, 255).round()
    replace.blocks(giant, picture, np.concatenate([rgb, np.full((h, w, 1), 255)], 2).astype(np.uint8), near)
    return rgb, low


def _limbs(points, triangles):
    """the number of the limb that every point belongs to: what hangs together"""
    same = np.unique(np.round(points / SAME).astype(int), axis=0, return_inverse=True)[1].reshape(-1)
    own = np.arange(same.max() + 1)
    while True:
        new = own.copy()
        np.minimum.at(new, same[triangles].reshape(-1), np.repeat(own[same[triangles]].min(1), 3))
        if (new == own).all():
            return own[same]
        own = new


def _shell(given, top, wide, tall, before):
    """(the low triangles of a mesh, whole rounds of the cloud laid round each limb; how many limbs, those `before` with them)"""
    points, normals = (np.array(given[k], float)[:, :3] for k in ('positions', 'normals'))
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    every = np.array(given['triangles'], int).reshape(-1, 3)
    limb, number, uv, triangles = _limbs(points, every), {}, [], []
    for before, one in enumerate(np.unique(limb), before):
        low = points[(limb == one) & (points[:, 1] < top)]
        middle = (low.min(0) + low.max(0)) / 2
        radius = float(np.linalg.norm((low - middle)[:, [0, 2]], axis=1).mean())
        times = max(1, round(2 * np.pi * radius / wide))
        round_it = np.arctan2(points[:, 0] - middle[0], points[:, 2] - middle[2]) / (2 * np.pi) * times + .37 * before
        for t in every[limb[every[:, 0]] == one].tolist():
            if points[t, 1].min() >= top:
                continue
            corners = [(v, int(round((round_it[t[0]] - round_it[v]) / times))) for v in t]
            for v, on in corners:                        # (a point at the seam is there once for either side)
                if (v, on) not in number:
                    number[v, on] = len(number)
                    uv.append((round_it[v] + on * times, -points[v, 1] / tall))
            triangles.append(tuple(number[c] for c in corners))
    used = [v for v, _on in number]
    return dict(given, positions=points[used] + normals[used] * OVER, normals=normals[used], uv0=uv,
                weights=[given['weights'][v] for v in used], triangles=triangles), before + 1


def ground(giant, n, ticks, wide, tall):
    """wide, tall: the size of the cloud on the limbs (in Sword's units), as it is on Sword's screen with the giant filling six
    tenths of it"""
    source, own = giant.source, giant.source.info.mats[n]
    numbers, colour = own['values'], np.array(own['colours']['GroundEffectCol'][:3], float)
    tracks = swordfix.tracks(sword_clips.content(source.name, sword_clips.ALWAYS))[0]
    climbs, more = tracks[n, 'MaskUVTransV'], tracks[n, 'MaskAddVal']
    top = (numbers['TopLine'] - numbers['bottomLine']) * numbers['topLineScale']
    turns = round((climbs[0][1] - climbs[-1][1]) * numbers['MaskUVScale'])
    cloud = colours.linear(running.picture(source, n, 'MaskTexture', 256)[:, :, 0] / 255.)
    cloud = (cloud[::2, ::2] + cloud[1::2, ::2] + cloud[::2, 1::2] + cloud[1::2, 1::2]) / 4
    plus = max(v for _frame, v in more)
    most = float(cloud.max()) + plus
    parts = sorted(giant.made_of(n), key=lambda p: p.index)
    rgb, low = _unlit(giant, n, parts, colour, top)
    # what the light adds to the shown colour of the body: one colour, by the light's strength to a power
    body, s = running.linear(rgb)[low].mean(0), np.linspace(0, most, 200)[1:]
    adds = colours.display(body + s[:, None] * colour) - colours.display(body)
    way = adds.sum(0) / np.linalg.norm(adds.sum(0))
    k = adds @ way
    tint, k = way * k[-1], k / k[-1]
    power = float((np.log(s / most) * np.log(k) * k)[:-1].sum() / (np.log(s / most) ** 2 * k)[:-1].sum())

    def shown(z):
        return (z / most) ** power

    def grey(z):
        return new_parts.new_picture(giant, texels.i8(np.round(np.clip(z, 0, 1) * 255).astype(np.uint8)), z.shape[1], z.shape[0], texels.I8)
    slope = np.repeat(((np.arange(SLOPE) + .5) / SLOPE)[:, None] ** (numbers['LerpPow'] * power), 8, 1)
    weak, strong, slope = grey(shown(cloud)), grey(shown(cloud + plus)), grey(slope)
    mean, like, hold = float(cloud.mean()), giant.place(parts[0]), ticks / climbs[-1][0]
    share = [(frame * hold, (shown(mean + v) - shown(mean)) / (shown(mean + plus) - shown(mean))) for frame, v in more]
    first = running.picture_object(giant, giant.u32(like + 8), weak, Lies((1, 1), (0, 0), (1, 1)), (0, 4))
    material = one_colour(giant, like, first, np.round(tint * 255).clip(0, 255), replace.ADDED)
    items = (strong, Lies((1, 1), (0, 0), (1, 1)), (0, 2)), (slope, Lies((1, top / tall), (0, -top / tall), (0, 0)), (0, 3))
    second = running.behind(giant, material, items)[0]
    struct.pack_into('>f', giant.data, second + 0x44, share[0][1])
    limbs = 0
    for part in parts:
        shell, limbs = _shell(part.source.given, top, wide, tall, limbs)
        new_parts.hang(giant, giant.joint(part.source.joint), [new_parts.add_mesh(giant, shell, material, lambda uv: uv)])
    climb = [(0, 0.0), (ticks, -turns)]
    return [Run(first, DOWN, ticks, climb), Run(second, DOWN, ticks, climb), Run(second, SHARE, ticks, share)]
