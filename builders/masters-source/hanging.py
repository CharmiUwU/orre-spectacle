"""Scarves, ponytails, straps: what hangs on the body and is no skirt or coat.

The files draw it right, but its joints do not always lie in it, and some of it is drawn straight out to the front, because the motions
of the game it comes from let it down."""
import re

import numpy as np

from joints import BODY, CLOTH, LEGS

OFF = 2.64                                          # so far from its thing a chain of joints is laid onto it
STIFF = re.compile('Finger|Eye|Lip|Brow|Mayu|Lid|Mouth|Jaw|Teeth|Tongue|Ball|Cheek|Nose|Twist', re.I)
LEVEL = re.compile(r'scarf|muffler|towel|^cam\d', re.I)
STEP = .05                                          # of the way down over the breast


def middle(points):
    return points.mean(0)


def spread(points):
    """how far the points reach in each of their own three directions, the least first (squares)"""
    return np.linalg.eigvalsh(np.cov((points - middle(points)).T))


def along(point, start, way):
    """the place on the line from start along way that is nearest to a point"""
    return np.clip((point - start) @ way / max(way @ way, 1e-9), 0, 1) * way


def line_up(p):
    """Single chains of joints that are bent another way than what hangs on them. Whatever turns such a joint until its line hangs down
    would swing the thing itself up or to the side. Where the middle of what a joint carries is that far off its line to the next one, the
    chain is put onto the thing: each joint where one piece goes over into the next, on the line through the pieces' middles, the last
    one at its end. At rest nothing changes by that. Things in a hand stay as they are; skirts and coats: gowns.py."""
    share, kids = p.shares(), p.children()
    free = [not BODY.match(name) and not STIFF.search(name) for name in p.names]
    for top, up in enumerate(p.parents):
        if not free[top] or up < 0 or not BODY.match(p.names[up]) or p.names[up][1:] == 'Hand':
            continue
        if p.gown and CLOTH.search(p.names[top]) and LEGS.search(p.names[up]):
            continue
        chain = [j for j in p.below(top) if free[j]]
        if max(beside(p, share, j, [k for k in kids[j] if free[k]]) for j in chain) >= OFF:
            lay_onto(p, share, chain)


def beside(p, share, j, ends):
    """how far the middle of what a joint carries is from its line, if that is much against the thickness of the thing; a fifth more where
    the line leads quite another way"""
    own = share[:, j] > .4
    if own.sum() < 6 or not ends:
        return 0
    points, start = p.points[own], p.places[j]
    way = middle(points) - start
    thick = np.sqrt(max(spread(points)[:2].sum(), 0))
    gap, line = min(((np.linalg.norm(way - along(middle(points), start, p.places[k] - start)), p.places[k] - start) for k in ends),
                    key=lambda row: row[0])
    if gap <= 1.5 * thick:
        return 0
    return gap * 1.2 if way @ line < .47 * np.linalg.norm(way) * np.linalg.norm(line) else gap


def lay_onto(p, share, chain):
    was, top, faces = p.places.copy(), chain[0], p.indices.reshape(-1, 3)
    near = np.linalg.norm(p.points[share[:, chain].sum(1) > .4] - was[top], axis=1).min(initial=99)
    for j in chain:
        if j == top and near < 2:                   # (it turns where the thing is fixed)
            continue
        up, inside = p.parents[j], share[:, p.below(j)].sum(1)
        mine, above, own = inside > .5, share[:, up] > .5, share[:, up] > .4
        if mine.any():
            held = share[:, j] > .4
            start = middle(p.points[own]) if own.any() and j != top else p.places[up]
            place = joint_between(p, mine, start, np.minimum(inside, share[:, up]) ** 2, faces[mine[faces].any(1) & above[faces].any(1)])
            if j != top:
                place = start + along(place, start, middle(p.points[held if held.any() else mine]) - start)
        elif own.any():                             # (the last one: the end of the last piece)
            piece = p.points[own] - p.places[up]
            line = middle(piece) / max(np.linalg.norm(middle(piece)), 1e-6)
            place = p.places[up] + line * np.quantile(piece @ line, .95)
        else:
            place = was[j] + p.places[up] - was[up]
        p.places[j] = place


def joint_between(p, mine, start, both, edge):
    """where a piece goes over into the one above it: what both carry, else the triangles between them, else the piece's near end"""
    if both.sum() > .3:
        return both @ p.points / both.sum()
    if len(edge):
        return middle(p.points[np.unique(edge)])
    far = np.linalg.norm(p.points[mine] - start, axis=1)
    return middle(p.points[mine][far <= np.quantile(far, .1)])


def hang_down(p):
    """The ends of a scarf or a towel and a camera on its strap that are drawn straight out to the front are laid down over the breast, and
    from where it stands out most they hang."""
    share, aside = p.shares(), np.zeros(len(p.points), bool)
    for j, name in enumerate(p.names):              # (a strip does not lie on head, arms, legs and other strips of the kind)
        if re.match('Head$|[LR](Arm|Thigh)$', name) or LEVEL.search(name):
            aside |= share[:, p.below(j)].sum(1) > .5
    for top, up in enumerate(p.parents):
        if up >= 0 and LEVEL.search(p.names[top]) and re.match('Neck$|Spine[01]$|[LR]Shoulder$', p.names[up]):
            let_down(p, share, p.below(top), aside)


def let_down(p, share, chain, aside):
    mine = share[:, chain].sum(1) > .5
    if mine.sum() < 8:
        return
    start = p.places[chain[0]].copy()
    points = p.points[mine] - start
    far = np.linalg.norm(points, axis=1)
    tip = middle(points[far > .85 * far.max()])
    flat = np.hypot(tip[0], tip[2])
    if far.max() < 2.5 or abs(tip[1]) > .3 * flat or -tip[2] < .8 * flat:
        return
    out = np.array([tip[0], 0, tip[2]]) / flat
    across = np.array([-out[2], 0, out[0]])
    outer = points @ out > .4 * (points @ out).max()
    high, mid = start[1] + np.median(points[outer][:, 1]), np.median((points @ across)[outer])
    wide = np.abs((points @ across)[outer] - mid).max()
    thing, end = thing_on_end(p, share, chain)      # (it keeps its own direction)
    thick = np.quantile(np.abs(points[outer & ~thing[mine]][:, 1] + start[1] - high), .9)

    # how far the breast stands out below the strip, and the strip's way over it: never back towards the body, and round
    body, drop = p.points[~aside & ~mine] - start, np.arange(0, 14, STEP)
    level, depth, front = body[:, 1] + start[1], body @ out, np.abs(body @ across - mid) < wide + .25
    reach = np.maximum.accumulate([depth[front & (np.abs(level - (high - h)) < .3)].max(initial=-9) if h < 12 else -9 for h in drop])
    reach = np.maximum(reach, .3) + thick + .1
    line = np.maximum(np.convolve(np.pad(reach, 6, mode='edge'), np.ones(13) / 13, 'valid'), reach - .05)
    way = np.concatenate([[0], np.cumsum(np.hypot(np.diff(line), STEP))])
    lean, edge = np.gradient(line, STEP), line[0]

    def lay(rows):
        """a point of the level strip: as far along the way down as it was beyond the edge, as far off it as it was above the strip. Its
        upper side becomes the outer one, over half a unit. Also how far it is turned."""
        a, b, c = (rows - start) @ out, (rows - start) @ across, rows[:, 1] - high
        t = np.clip(a - edge, 0, None)
        x, h, k = (np.interp(t, way, curve) for curve in (line, drop, lean))
        size, over = np.hypot(k, 1), np.clip(t / .5, 0, 1)
        nu, ny = over / size, k / size * over + (1 - over)
        long = np.hypot(nu, ny)
        nu, ny = nu / long, ny / long
        new = start + np.outer(np.where(a > edge, x, a) + c * nu, out) + np.outer(b, across)
        new[:, 1] = high - h + c * ny
        return np.where((a > edge)[:, None], new, rows), np.where(a > edge, np.arctan2(nu, ny), 0)
    strip, was = mine & ~thing, p.places.copy()
    p.places[chain] = lay(was[chain])[0]
    p.points[strip], turn = lay(p.points[strip])
    normals = p.normals[strip]
    a, c, cos, sin = normals @ out, normals[:, 1], np.cos(turn), np.sin(turn)
    p.normals[strip] = normals + np.outer(a * cos + c * sin - a, out)
    p.normals[np.flatnonzero(strip), 1] = c * cos - a * sin
    if end is not None:
        p.points[thing] += p.places[end] - was[end]


def thing_on_end(p, share, chain):
    """what is on the end of a strip and no strip itself but thick: its points and its joint"""
    thing, end, kids = np.zeros(len(p.points), bool), None, p.children()
    for j in chain:
        own = share[:, j] > .5
        if not kids[j] and own.sum() > 7 and np.sqrt(max(spread(p.points[own])[0], 0)) > .2:
            thing, end = thing | own, j
    return thing, end
