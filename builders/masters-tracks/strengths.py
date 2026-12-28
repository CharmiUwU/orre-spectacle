"""From what a face does (faces.py) and what is seen of its open mouth (teeth.py) to the eight strengths of mouths.bin.

On the way there is a curve of ten numbers a tick: open, wide, narrow, smile, frown, raised, pressed and brows, each as a share of
WHOLE, then the opening and the teeth in it, in squares of the mouth's width. fitted() turns a curve into the strengths with which a
converted head shows the same mouth: the same opening, as many teeth in it, the corners in the same place."""
from collections import namedtuple

import numpy as np

from faces import BROWS, CORNERS_OUT, CORNERS_UP, GAP, UPPER

NAMES = 'open wide narrow smile frown raised pressed brows'.split()
# what the lips do at the full strength, in widths of the mouth
WHOLE = OPEN, WIDE, NARROW, SMILE, FROWN, RAISED, PRESSED, UP = .42, .12, .20, .12, .14, .15, .07, .20
MOST = 1, 1.1, 1.5, 1.1, 1.5, 1, 1, 1       # (the corners may go farther than those of a converted head can: fitted() takes what it can)
MOST_PRESSED = .35                          # above that the line of the mouth goes into the face

# How a converted head answers to the strengths, in widths of its mouth, seen from the front: with
# f = 1 + wider * wide + broader * smile - rounder * narrow the opening is f * (drop * open + lift * raised), and f * (row + more * raised)
# of it are teeth; out and up tell how far each strength takes the corners.
# Counted on twelve heads in the way of teeth.py, the mean of them. The numbers belong to the lips.bin that masters-faces makes.
Heads = namedtuple('Heads', 'drop lift row more wider broader rounder out up')
HEADS = Heads(.3975, .0881, .0497, .0839, .2592, .2338, .466,
              np.array([0., .1292, -.2509, .0994, -.03, 0., -.04, 0.]), np.array([-.0494, .0099, -.0643, .1878, -.1384, .0297, 0., 0.]))
# the same for the first tables of the lips: the shapes made by hand were chosen with them (shape())
FIRST = Heads(.3973, .0884, .0488, .0766, .2659, .2627, .4499,
              np.array([0, .13, -.2435, .1, -.03, 0, -.04, 0]), np.array([-.0494, .0098, -.0266, .188, -.1384, .03, 0, 0]))


def positive(v):
    return np.maximum(v, 0)


def line(face, rest, seen):
    """How long the line of this trainer's mouth is to the eye, in distances of its corners' joints: the width of the opening without the
    corners' own way, at every moment in which the mouth stands well open."""
    way, seen = np.asarray(face, float) - rest, np.asarray(seen)
    open_ = seen[:, 0] > .08
    return (seen[open_, 2] - 2 * way[open_][:, CORNERS_OUT].mean(1)).tolist()


def curve(face, rest, seen=None, long=1., down=.55):
    """rest: the numbers of this trainer's calm face; seen: what teeth.py counted, without it the opening is reckoned from the lips; long: the
    middle one of line(); down: how much of the turning down of a shut mouth is kept. These games' faces smile a little at rest and lose
    that smile, the converted ones start from a straight mouth and would mourn."""
    way = np.asarray(face, float) - rest
    gap, upper = way[:, GAP], way[:, UPPER]
    out, up = way[:, CORNERS_OUT].mean(1), way[:, CORNERS_UP].mean(1)
    up = up - np.clip(1 - gap / .15, 0, 1) * upper                  # lips that are shut and move as one: the corners against them
    v = np.minimum(np.stack([positive(gap - upper) / OPEN, positive(out) / WIDE, positive(-out) / NARROW, positive(up) / SMILE, positive(-up) / FROWN,
                             positive(upper) * np.clip(gap / .06, 0, 1) / RAISED, positive(-gap - .01) / PRESSED,
                             positive(way[:, BROWS].mean(1)) / UP], 1), MOST)
    opening = reckoned(v) if seen is None else np.asarray(seen, float)[:, :2]
    opening = opening * np.minimum(1, 1.1 * positive(gap) / np.maximum(opening[:, 0], 1e-6))[:, None]      # (a crease beside shut lips is no opening)
    wide_open = np.clip(opening[:, 0] / .1, 0, 1)
    v[:, 4] = np.minimum(v[:, 4], 1 + .5 * wide_open) * (down + (1 - down) * wide_open)
    v[:, 1:5] /= long
    return np.concatenate([v, opening / long], 1)


def reckoned(v):
    """the opening from the lips alone; a tenth of it teeth, as in most of Sword's speaking mouths"""
    opening = (1 + .3 * v[:, 1] - .35 * v[:, 2]) * (.342 * v[:, 0] + .0684 * v[:, 5])
    return np.stack([opening, .1 * opening], 1)


def soft(v, times=1):
    """the tremble of a single tick taken out, the ends kept"""
    v = np.array(v, float)
    for _ in range(times):
        v[1:-1] = (v[:-2] + 2 * v[1:-1] + v[2:]) / 4
    return v


def quiet(v, edge=.1):
    """what is smaller than the edge fades to nothing: a mouth at rest is at rest"""
    v = np.array(v, float)
    v[:, :8] *= np.clip(v[:, :8] / edge, 0, 1)
    if v.shape[1] > 8:
        v[:, 8:] *= np.clip(v[:, 8:9] / (.38 * edge), 0, 1)
    return v


def broadened(v, heads):
    return 1 + heads.wider * v[:, 1] + heads.broader * v[:, 3] - heads.rounder * v[:, 2]


def fitted(curve):
    """A mouth opens by the lower lip and by the upper one. In the games the teeth go up with the upper lip, on converted heads they stay, so that
    only `raised` bares them: the two are shared out anew. And `open` takes the corners down with it, which in the games is in their own way."""
    v, heads, others = np.asarray(curve, float), HEADS, [0, 5, 6]
    out, up = v[:, 1] * WIDE - v[:, 2] * NARROW, v[:, 3] * SMILE - v[:, 4] * FROWN
    area, teeth = v[:, 8], v[:, 9]
    r = np.zeros((len(v), 8))
    r[:, 0], r[:, 5], r[:, 6], r[:, 7] = v[:, 0], v[:, 5], np.minimum(v[:, 6], MOST_PRESSED), v[:, 7]
    for _ in range(6):
        x, y = out - r[:, others] @ heads.out[others], up - r[:, others] @ heads.up[others]
        r[:, 1:5] = 0
        # wide, smile, narrow and frown lie round about: the two on both sides of the corners' way are taken
        for a, b in ((1, 3), (3, 2), (2, 4), (4, 1)):
            d = heads.out[a] * heads.up[b] - heads.out[b] * heads.up[a]
            p, q = (x * heads.up[b] - y * heads.out[b]) / d, (y * heads.out[a] - x * heads.up[a]) / d
            here = (p >= -1e-9) & (q >= -1e-9) & ~r[:, 1:5].any(1)
            r[here, a], r[here, b] = p[here], q[here]
        r[:, 1:5] = np.clip(r[:, 1:5], 0, 1)
        f = broadened(r, heads)
        part = np.minimum(1, f * (heads.row + heads.more * v[:, 5]) / np.maximum(f * (heads.drop * v[:, 0] + heads.lift * v[:, 5]), 1e-6))
        part = (teeth + .01 * part) / (area + .01)
        size = np.minimum(area / f, heads.drop + heads.lift)
        raised = np.clip((part * size - heads.row) / heads.more, 0, 1)
        raised = np.where(size - heads.lift * raised > heads.drop, np.minimum(v[:, 5], (size - heads.drop) / heads.lift), raised)
        raised = soft(raised[:, None], 4)[:, 0]
        r[:, 5], r[:, 0] = raised, np.clip((size - heads.lift * raised) / heads.drop, 0, 1)
    return r


def shape(**strengths):
    """a mouth made by hand, in the strengths with which it was chosen, as one tick of a curve: fitted() gives it back"""
    r, heads = np.array([[strengths.get(name, 0) for name in NAMES]], float), FIRST
    out, up, f = r[0] @ heads.out, r[0] @ heads.up, broadened(r, heads)[0]
    opened, raised = r[0, 0], r[0, 5]
    area = f * (heads.drop * opened + heads.lift * raised)
    teeth = min(area, f * (heads.row + heads.more * raised)) if area > 0 else 0
    return np.array([area / .342, max(out, 0) / WIDE, max(-out, 0) / NARROW, max(up, 0) / SMILE, max(-up, 0) / FROWN,
                     raised, r[0, 6], r[0, 7], area, teeth])
