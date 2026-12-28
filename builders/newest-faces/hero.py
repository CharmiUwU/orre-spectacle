"""The hero's face for XD's result screen, in the style of the disc's picture of Michael: drawn from his battle model with the camera, the light, the contrast,
the shadow and the fade that were measured on that picture. There is one picture for each side of the screen."""
import struct

import numpy as np

from framing import rotation
import gx
from look import Look, placed
from look3d import CULL_BACK, XLU
import raster

ARCHIVE, STANDING = 'pkx_ken_a1.fsys', 9            # his battle model on XD's disc, and its motion that stands
VIEW, SIDE = (-30.375, 1.375, -.1875), 5.89375      # how he is turned, and how much of him the picture is wide
NEARNESS, SQUASH = .153, .886                       # the width against the camera's distance; heights are a little flat
CONTRAST, AMBIENT = 1.15, .79
LAMPS = ((.98, 0, -.17), .54), ((-.81, .34, -.47), .38)
TOP, MIDDLE = 6, 97                                 # the row of the head's upper end and the column of its middle, in the small picture
W, H, TIMES, FINE = 200, 150, 4, 4                  # the small picture, the sharp one, and what is drawn


def head(look):
    """the points of the smallest limb that carries nearly all of the uppermost part of the body"""
    height, best = look.points[look.visible][:, 1], None
    up = look.visible & (look.points[:, 1] > height.max() - .18 * (height.max() - height.min()))
    for i in range(len(look.m.joints)):
        carried = look.under(i)[look.main]
        if (carried & up).sum() / up.sum() > .97 and (best is None or carried.sum() < best.sum()):
            best = carried
    return look.points[best & look.visible]


def middle(points, turned, column):
    """the middle of the view that puts the head where it belongs"""
    c, px, far = (points.min(0) + points.max(0)) / 2, SIDE / W, SIDE / NEARNESS
    for _ in range(4):
        q = (points - c) @ turned.T
        near = far / (far - q[:, 2])
        x, y = q[:, 0] * near, q[:, 1] * near * SQUASH
        c = c + np.array([(x.min() + x.max()) / 2 - (column - W / 2) * px, (y.max() - (H / 2 - TOP) * px) / SQUASH, 0]) @ turned
    return c


def paint(look, turned, c, w, h, way):
    """(colour, clearness) of what the camera shows"""
    scale, far, q = w / SIDE, SIDE / NEARNESS, (look.points - c) @ turned.T
    xy = q[:, :2] * (far / np.maximum(far - q[:, 2], far * .05))[:, None] * np.array([1, SQUASH])
    n = look.normals @ turned.T
    n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    xyz = np.stack([w / 2 + xy[:, 0] * scale, h / 2 - xy[:, 1] * scale, -q[:, 2] * scale], 1).astype(np.float32)
    normals, visible = n.astype(np.float32), look.there.astype(np.uint8)

    def sheet():
        return np.zeros((h, w, 4), np.float32), np.full((h, w), 1e30, np.float32)
    colours, lights = sheet(), []
    for lamp, _ in LAMPS:
        lamp = np.array(lamp) * np.array([way, 1, 1])
        lights.append((sheet(), np.array([*(lamp / np.linalg.norm(lamp)), 0, 1, 0, 0, 1, 1], np.float32)))
    unlit = np.array([0, 0, 1, 1, 0, 0, 0, 1, 1], np.float32)
    for i, (me, _, triangles, _) in enumerate(look.parts):
        if look.solid[i] <= .004:
            continue
        material = look.material(me)
        x = next(x for x in material.textures if x.image is not None)
        reflected = x.flags & 15 == 1
        uv = placed(np.stack([.5 + .5 * n[:, 0], .5 - .5 * n[:, 1]], 1) if reflected else look.UV, x, {})
        mode = int(material.pe is not None or bool(material.rendermode & XLU))
        layer = dict(triangles=triangles, xyz=xyz, normals=normals, visible=visible, uv=uv, wrap=(x.wrap_s, x.wrap_t), mode=mode,
                     cull=int(bool((me.pobj_flags or 0) & CULL_BACK)), image_alpha=int(bool(x.flags >> 20 & 15 or mode)))
        image = look.image(x)
        raster.draw(*colours, None, i, light=unlit, image=image, colour=[c / 255 for c in material.diffuse[:3]], **layer)
        white = image.copy()
        white[:, :, :3] = 255
        for picture, light in lights:       # the light by itself, cut out as the texture is
            raster.draw(*picture, None, i, light=light, image=white, lit=1, **layer)
    light = AMBIENT + sum(strength * picture[0][:, :, :1] for (_, strength), (picture, _) in zip(LAMPS, lights))
    return np.clip(np.maximum(colours[0][:, :, :3], 0) ** CONTRAST * light, 0, 1), colours[0][:, :, 3:]


def blur(mask, s):
    r = int(3 * s) + 1
    k = np.exp(-.5 * (np.arange(-r, r + 1) / s) ** 2)
    k /= k.sum()
    p = np.pad(mask, r)
    for _ in range(2):
        p = np.stack([np.convolve(row, k, 'same') for row in p]).T
    return p[r:-r, r:-r]


def face(look, way):
    """the sharp picture; way 1: he looks to the right, -1: to the left"""
    yaw, pitch, roll = VIEW
    turned = rotation(yaw * way, pitch, roll * way)
    w, h = W * TIMES, H * TIMES
    colour, a = paint(look, turned, middle(head(look), turned, MIDDLE if way > 0 else W - MIDDLE), w * FINE, h * FINE, way)
    seen = np.concatenate([colour * a, a], 2).reshape(h, FINE, w, FINE, 4).mean((1, 3))
    body = seen[:, :, 3]
    shadow = np.roll(np.roll(blur(body, 2.5 * TIMES), 3 * TIMES, 0), -way * TIMES, 1)
    shadow[:3 * TIMES] = 0
    clearness = body + shadow * (1 - body)
    colour = np.where(clearness[:, :, None] > 1e-4, seen[:, :, :3] / np.maximum(clearness[:, :, None], 1e-4), 0)
    fade = np.clip((148.5 - (np.arange(h) + .5) / TIMES) / 16, 0, 1)[:, None]      # the disc's fade to black as well as to clear
    return np.clip(np.dstack([colour * fade[:, :, None], clearness * fade]) * 255 + .5, 0, 255).astype(np.uint8)


def palette(colours):
    """RGBA from 0 to 255 -> 16-bit colours"""
    a = np.clip(np.round(colours[:, 3] / 255 * 7), 0, 7).astype(int)
    five, four = [np.clip(np.round(colours[:, :3] / 255 * top), 0, top).astype(int) for top in (31, 15)]
    solid = colours[:, 3] >= 242
    v = np.where(solid, 0x8000 | five[:, 0] << 10 | five[:, 1] << 5 | five[:, 2], a << 12 | four[:, 0] << 8 | four[:, 1] << 4 | four[:, 2])
    return np.where(~solid & (a == 0), 0, v).astype(np.uint16)


def nearest(points, middles):
    return np.concatenate([((points[i:i + 4000, None] - middles[None]) ** 2).sum(2).argmin(1) for i in range(0, len(points), 4000)])


def few_colours(im, n=250):
    """the small picture with at most 256 colours: (its pixels, the colours). They are the middles of groups that look alike"""
    f = im.astype(float)
    a = f[:, :, 3:] / 255
    s = np.concatenate([f[:, :, :3] * a, f[:, :, 3:]], 2).reshape(H, TIMES, W, TIMES, 4).mean((1, 3))
    a = s[:, :, 3:]
    q = np.concatenate([np.where(a > 0, s[:, :, :3] * 255 / np.maximum(a, 1e-6), 0), a], 2).reshape(-1, 4)
    w = np.concatenate([q[:, :3] * q[:, 3:] / 255, q[:, 3:] * 1.2], 1)      # as they are seen
    rng = np.random.default_rng(1)
    middles = w[rng.choice(len(w), 1)]
    d = ((w - middles[0]) ** 2).sum(1)
    while len(middles) < n:
        i = int(rng.choice(len(w), p=d / d.sum()))
        middles = np.vstack([middles, w[i]])
        d = np.minimum(d, ((w - w[i]) ** 2).sum(1))
    for _ in range(12):
        near = nearest(w, middles)
        count = np.bincount(near, minlength=n)[:, None]
        middles = np.where(count > 0, np.stack([np.bincount(near, w[:, k], n) for k in range(4)], 1) / np.maximum(count, 1), middles)
    weight = np.maximum(q[:, 3], 1e-3)
    mean = [np.bincount(near, q[:, k] * weight, n) / np.maximum(np.bincount(near, weight, n), 1e-9) for k in range(3)]
    mean.append(np.bincount(near, q[:, 3], n) / np.maximum(np.bincount(near, minlength=n), 1))
    pal = np.unique(np.concatenate([[0], palette(np.stack(mean, 1))])).astype(np.uint16)
    shown = gx.from_rgb5a3(pal).astype(float)
    return nearest(w, np.concatenate([shown[:, :3] * shown[:, 3:] / 255, shown[:, 3:] * 1.2], 1)).reshape(H, W).astype(np.uint8), pal


def texture(im, michael):
    """the small picture in the form of Michael's, with his header"""
    pixels, pal = few_colours(im)
    full = np.zeros((152, W), np.uint8)
    full[:H] = pixels
    head = bytearray(michael[:0x80])
    struct.pack_into('>2I', head, 0x18, 2, 2)       # smoothed when it is drawn larger or smaller
    colours = np.zeros(256, '>u2')
    colours[:len(pal)] = pal
    return bytes(head) + full.reshape(38, 4, 25, 8).transpose(0, 2, 1, 3).tobytes() + colours.tobytes()


def build(pictures):
    """the file for the game: a list of (hero, looks to the left, the small texture's place and size, the sharp picture's size and place), then both pictures"""
    look = Look(pictures.member(ARCHIVE), options=dict(motion=STANDING))
    michael = {n: data for n, _, data in pictures.members('chara_big.fsys') if n.endswith('_rinto_0101')}
    rows, body, start = [], b'', 128
    for left, way in ((0, 1), (1, -1)):
        im = face(look, way)
        small = texture(im, michael['charaface_big_%s_rinto_0101' % 'lr'[left]])
        at = start + len(body)
        rows.append((0, left, at, len(small), im.shape[1], im.shape[0], at + len(small), 0))
        body += small + im.tobytes()
    return b'WFAC' + struct.pack('>2I', 1, len(rows)) + b''.join(struct.pack('>8I', *row) for row in rows).ljust(start - 12, b'\0') + body
