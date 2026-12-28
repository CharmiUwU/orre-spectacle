"""The portrait of a trainer, in the style of the disc's picture of Michael: camera, light, contrast, shadow and fade were measured on it.
It shows the head with all that sits on it, and the shoulders."""
import numpy as np

from raster import draw

W, H, TIMES, FINE = 200, 150, 4, 2                  # the small picture, how much larger the sharp one is, and how much finer it is drawn
YAW, PITCH = np.radians(30.375), np.radians(1.375)  # how the head is turned
FAR, SQUASH = 38, .886                              # how far away the camera is; heights are a little flat
CONTRAST, AMBIENT = 1.15, .86
LAMPS = ((.98, 0, -.17), .42), ((-.81, .34, -.47), .3)
TALL, WIDE, SMALLEST, LARGEST = 116, 184, 17., 36.  # the most of the small picture a head may take, and the least and the most dots for one unit


def turned(points, normals, head, way):
    """as the camera sees them: the head's middle at the origin, its own turn taken out"""
    a, b = YAW * way - np.arctan2(head[8], head[10]), PITCH
    nod = np.array([[1, 0, 0], [0, np.cos(b), -np.sin(b)], [0, np.sin(b), np.cos(b)]])
    turn = nod @ np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
    points, normals = (points - head[12:15]) @ turn.T, normals @ turn.T
    points[:, :2] *= (FAR / np.maximum(FAR - points[:, 2], 8))[:, None]
    points[:, 1] *= SQUASH
    return points, normals


def framed(figure, points, way):
    """what the camera shows: the middle's x, the lower edge's y, the height"""
    skull, jaw = figure.head & figure.used, figure.jaw & figure.used
    x, y, z = points.T
    face = jaw.sum() > 3
    low = y[jaw] if face else y[skull & (abs(x) < 1.2) & (z > .5)]
    if not len(low):                                # a head without a face, as a costume may have it: all that sits on the neck
        skull = figure.on_neck & figure.used
        low = y[skull]
    chin, top = float(low.min()), float(y[skull].max())
    above = skull & (y > chin)
    left, right = float(x[above].min()), float(x[above].max())
    dots = min(max(min(TALL / (top - chin), WIDE / (right - left)), SMALLEST), LARGEST)
    middle = (left + right) / 2 + 3 * way / dots
    if (right - left) * dots > WIDE:                # wider than the picture: the face counts for more
        middle = middle * .4 + (float(x[jaw].mean()) if face else 0.) * .6
    bottom = top + 7 / dots - H / dots if (top - chin) * dots <= TALL + 1 else chin - 27 / dots
    return middle, bottom, H / dots


def blur(mask, s):
    r = int(3 * s) + 1
    k = np.exp(-.5 * (np.arange(-r, r + 1) / s) ** 2)
    k /= k.sum()
    p = np.pad(mask, r)
    for _ in range(2):
        p = np.stack([np.convolve(row, k, 'same') for row in p]).T
    return p[r:-r, r:-r]


def portrait(figure, pose, way):
    """the sharp picture, RGBA, of a trainer that looks to the right (way 1) or to the left (-1)"""
    head = pose.of('Head')
    points, normals = turned(*figure.posed(pose), head, way)
    view = framed(figure, points, way)
    lamps = [(np.array(at) / np.linalg.norm(at) * [way, 1, 1], strength) for at, strength in LAMPS]

    def light(colours, facing):
        first, second = (strength * np.clip(facing @ at, 0, 1) for at, strength in lamps)
        return np.clip(colours ** CONTRAST * (AMBIENT + first + second)[:, None], 0, 1)
    w, h = W * TIMES, H * TIMES
    seen = draw(figure, points, normals, (w * FINE, h * FINE), view, light)
    seen[..., :3] *= seen[..., 3:]
    seen = seen.reshape(h, FINE, w, FINE, 4).mean((1, 3))
    body = seen[..., 3]
    shadow = np.roll(np.roll(blur(body, 2.5 * TIMES), 3 * TIMES, 0), -way * TIMES, 1)
    shadow[:3 * TIMES] = 0
    clearness = body + shadow * (1 - body)
    colour = np.where(clearness[..., None] > 1e-4, seen[..., :3] / np.maximum(clearness[..., None], 1e-4), 0)
    x, y = (np.arange(w) + .5) / TIMES, (np.arange(h) + .5) / TIMES
    fade = np.clip((148.5 - y) / 16, 0, 1)[:, None] * np.clip((np.minimum(x, W - x) - .5) / 13, 0, 1)[None]      # below, and at both sides
    return np.clip(np.dstack([colour * fade[..., None], clearness * fade]) * 255 + .5, 0, 255).astype(np.uint8)
