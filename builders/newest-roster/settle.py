"""The last pose of a faint, laid down.

Some games let a body hang at the end of the faint: on one edge, or half in the air. As one stiff piece it rolls downhill
here until it lies, over the last part of its fall; the turn goes into the joint under the root, everything else stays."""
import struct

import numpy as np

from archive import Archive
from body import Body
from keys import straight, thinned
from motions import poses, tracks

SUNK, DEEP = .02, .02                   # how much of the skin of a lying body is under the floor, and how deep, over its height
UP = np.array([0, 1., 0])
AROUND = np.arange(16) * np.pi / 8


def drawn(body, motion, frame):
    """the corners of every triangle that is drawn at a frame"""
    skin, ok = body.skin(motion, frame)
    faces = np.concatenate([f for mesh, k, f, _ in body.parts if body.alpha(mesh, k, motion, frame) > .02])
    return skin[faces[ok[faces].all(1)]]


def scattered(triangles, n):
    """n points spread evenly over the skin"""
    a, b, c = triangles[:, 0], triangles[:, 1], triangles[:, 2]
    area = np.cumsum(.5 * np.linalg.norm(np.cross(b - a, c - a), axis=1))
    chance = np.random.default_rng(1)
    k = np.minimum(np.searchsorted(area, (np.arange(n) + chance.random(n)) / n * area[-1]), len(a) - 1)
    u, v = chance.random((2, n))
    over = u + v > 1
    u[over], v[over] = 1 - u[over], 1 - v[over]
    return a[k] * (1 - u - v)[:, None] + b[k] * u[:, None] + c[k] * v[:, None]


def floor(skin, corners, deep):
    """how high the floor is under a body: heights of its skin and of its corners, one column for each direction"""
    k = int(SUNK * len(skin))
    return np.minimum(np.partition(skin, k, 0)[k], corners.min(0) + deep)


def outer(points):
    """the corners that are the lowest in some direction (6000 are tried)"""
    k = np.arange(6000) + .5
    z, a = 1 - 2 * k / 6000, np.pi * (1 + 5 ** .5) * k
    ways = np.stack([np.sqrt(1 - z * z) * np.cos(a), z, np.sqrt(1 - z * z) * np.sin(a)], 1)
    points = np.unique(points.round(5), axis=0)
    return points[np.unique(np.concatenate([(points @ w.T).argmin(0) for w in np.array_split(ways, 60)]))]


def rolled(skin, corners, middle, deep):
    """the direction in the body that is up once it has rolled downhill as far as it can"""
    def height(up):
        return middle @ up.T - floor(skin @ up.T, corners @ up.T, deep)
    up, step, tries = UP, 2., 0
    now, size = float(height(up[None])[0]), np.ptp(skin[:, 1])
    while step >= .25 and tries < 200:
        a = np.cross(up, [1, 0, 0] if abs(up[0]) < .8 else [0, 0, 1])
        a /= np.linalg.norm(a)
        b, s = np.cross(up, a), np.radians(step)
        ways = up * np.cos(s) + (a * np.cos(AROUND)[:, None] + b * np.sin(AROUND)[:, None]) * np.sin(s)
        heights = height(ways)
        best = int(heights.argmin())
        tries += 1
        if heights[best] < now - 1e-4 * step * size:
            up, now = ways[best], float(heights[best])
        else:
            step /= 2
    return up


def hull(points):
    """the outline of points on the floor"""
    points = sorted(set(map(tuple, np.round(points, 6))))
    if len(points) < 3:
        return np.array(points)

    def half(row):
        out = []
        for x in row:
            while len(out) > 1 and ((out[-1][0] - out[-2][0]) * (x[1] - out[-2][1])
                                    - (out[-1][1] - out[-2][1]) * (x[0] - out[-2][0])) <= 0:
                out.pop()
            out.append(x)
        return out[:-1]
    return np.array(half(points) + half(points[::-1]))


def pivot(middle, outline):
    """where the body turns: under its middle, or the nearest place that carries it"""
    if not len(outline):
        return middle
    a, side = outline, np.roll(outline, -1, 0) - outline
    inside = len(outline) > 2 and np.all(side[:, 0] * (middle[1] - a[:, 1]) - side[:, 1] * (middle[0] - a[:, 0]) >= 0)
    t = np.clip(((middle - a) * side).sum(1) / np.maximum((side * side).sum(1), 1e-12), 0, 1)
    near = a + side * t[:, None]
    far = np.linalg.norm(near - middle, axis=1)
    return middle if inside or not far.min() > 0 else near[far.argmin()]


def cross(v):
    return np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])


def between(a, b):
    """the smallest turn from one direction to another"""
    k = cross(np.cross(a, b))
    return np.eye(3) + k + k @ k / (1 + float(a @ b))


def share(turn, t):
    """a part of a turn"""
    w = np.arccos(np.clip((np.trace(turn) - 1) / 2, -1, 1))
    if w < 1e-9 or t == 0:
        return np.eye(3)
    k = cross(np.array([turn[2, 1] - turn[1, 2], turn[0, 2] - turn[2, 0], turn[1, 0] - turn[0, 1]]) / (2 * np.sin(w)))
    return np.eye(3) + np.sin(w * t) * k + (1 - np.cos(w * t)) * k @ k


def fall(body, motion, n, height):
    """the frames between which the body comes down: a third of the way, and where it lies"""
    y = np.array([np.median(drawn(body, motion, f)[..., 1]) for f in range(n)]) / height
    top, end = float(np.median(y[:4])), float(y[-1])
    if top - end < .08:
        still = np.maximum.accumulate(np.abs(y - end)[::-1])[::-1]
        last = int(np.argmax(still < .03))
        return max(0, last - 12), max(last, 8)
    way = np.minimum.accumulate(((top - y) / (top - end))[::-1])[::-1]
    return int(np.argmax(way > .34)), int(np.argmax(way > .93))


def course(body, motion, frames):
    """(the stiff move of each frame, put before everything else; the height of the standing body)"""
    n = int(round(float(body.end(motion)))) + 1
    height = float(np.ptp(drawn(body, body.idle, 0)[..., 1]))
    lying = drawn(body, motion, n - 1)
    points, skin = lying.reshape(-1, 3), scattered(lying, 12000)
    corners, middle = outer(points), skin.mean(0)
    deep = max(DEEP * height, -float(points[:, 1].min()))
    turn = between(rolled(skin, corners, middle, deep), UP)
    low = points[points[:, 1] < max(.02 * height, np.sort(skin[:, 1])[int(.02 * len(skin))])][:, [0, 2]]
    at = pivot(middle[[0, 2]], hull(low))
    at = np.array([at[0], 0, at[1]])
    degrees = float(np.degrees(np.arccos(np.clip((np.trace(turn) - 1) / 2, -1, 1))))
    first, last = frames or fall(body, motion, n, height)
    last = min(n - 2, max(last + 1, 10))
    first = max(0, min(first, last - 10 - int(degrees / 4)))
    t = np.clip((np.arange(n) - first) / (last - first), 0, 1)
    done = t * t * (3 - 2 * t)
    skins, all_corners, lowest = [], [], np.zeros(n)
    for f in range(n):
        shown = drawn(body, motion, f)
        skins.append(scattered(shown, 8000))
        all_corners.append(np.unique(shown.reshape(-1, 3), axis=0))
        lowest[f] = all_corners[f][:, 1].min()
    depth = np.maximum(DEEP * height, -lowest)

    def level(skin, corners, deep):
        return float(floor(skin[:, 1:2], corners[:, 1:2], deep)[0])
    own = np.array([level(skins[f], all_corners[f], depth[f]) for f in range(n)])
    turns = [share(turn, x) for x in done]
    down, most = np.zeros(n), np.zeros(n)
    for f in np.flatnonzero(done > 0):
        a, b = ((x - at) @ turns[f].T + at for x in (skins[f], all_corners[f]))
        down[f] = level(a, b, depth[f]) - (own[f] - done[f] * own[-1])
        most[f] = b[:, 1].min() + depth[f]
    smooth = np.convolve(np.pad(down, 2, mode='edge'), np.ones(5) / 5, 'valid')
    smooth[:max(0, first - 1)] = 0
    smooth = np.where(done > 0, np.minimum(smooth, most), 0)
    smooth[-1] = down[-1]
    smooth[-4:-1] = np.where(np.ptp(down[-4:]) < 2e-3 * height, down[-1], smooth[-4:-1])
    move = np.zeros((n, 3, 4))
    for f in range(n):
        move[f, :, :3] = turns[f]
        move[f, :, 3] = at - turns[f] @ at - np.array([0, smooth[f], 0])
    return move, height


def angles(turns, near):
    """the angles about x, y and z of each frame's turn, of the two ways to write it the one next to the frame before"""
    out, last = np.empty((len(turns), 3)), np.array(near, float)
    for f, m in enumerate(turns):
        y = np.arcsin(np.clip(-m[2, 0], -1, 1))
        a = np.array([np.arctan2(m[2, 1], m[2, 2]), y, np.arctan2(m[1, 0], m[0, 0])])
        b = np.array([a[0] + np.pi, np.pi - y, a[2] + np.pi])
        ways = [x + 2 * np.pi * np.round((last - x) / (2 * np.pi)) for x in (a, b)]
        last = out[f] = min(ways, key=lambda x: np.abs(x - last).sum())
    return out


def moved(blob, move, height, motion):
    """the model with a stiff move put before everything in one motion: every joint under the root that carries skin gets it"""
    body, archive = Body(blob), Archive(blob)
    model, frames = body.model, list(range(len(move)))
    nodes = archive.nodes(motion)
    parents = [j.parent for j in model.joints]
    used = set(np.unique(body.joints[body.weights > 0]).tolist()) | {mesh.joint for mesh, _, _, _ in body.parts if mesh.rigid}

    def carried(top):
        for j in used:
            while j >= 0 and j != top:
                j = parents[j]
            if j == top:
                return True
        return False
    world = poses(model, model.animations[motion], frames)
    _, angle, place = tracks(model, model.animations[motion], frames)
    root = world[:, 0]
    size = np.linalg.norm(root[:, :, 0], axis=1)
    back = np.transpose(root[:, :, :3], (0, 2, 1)) / size[:, None, None]
    like = next(node[1] for node in nodes if node[1])
    for top in [j for j in range(len(parents)) if parents[j] == 0 and carried(j)]:
        turned = back @ (move[:, :, :3] @ world[:, top, :, :3])
        turned = turned / np.maximum(np.linalg.norm(turned, axis=1, keepdims=True), 1e-12)
        there = np.einsum('fij,fj->fi', move[:, :, :3], world[:, top, :, 3]) + move[:, :, 3]
        there = np.einsum('fij,fj->fi', back, there - root[:, :, 3]) / size[:, None]
        if not nodes[top][1]:
            archive.move(nodes[top], like)
        for first, new, old, near in ((1, angles(turned, angle[top, 0]), angle[top], 2e-4),
                                      (5, there, place[top], 2e-4 * height)):
            for c in range(3):
                curve = new[:, c]
                if np.abs(curve - old[:, c]).max() < near:
                    continue
                bits = int(min(15, np.floor(np.log2(32767 / max(1e-6, float(np.abs(curve).max()))))))
                form = 0x20 | bits
                keys = straight(thinned(curve, 1.01 / (1 << bits) + near * .5), form)
                track = archive.put(nodes[top], first + c, archive.add(keys), len(keys), form, 0)
                struct.pack_into('>f', archive.data, track + 8, 0.0)
    return archive.file(4)


def settle(plain, shiny, motion, frames=None):
    """both models of a look with the last pose of the faint laid down; frames: where the fall begins and ends, by eye"""
    move, height = course(Body(plain), motion, frames)
    return [moved(blob, move, height, motion) for blob in (plain, shiny)]
