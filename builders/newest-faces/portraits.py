"""From a look to its pictures: portraits and whole pictures at four times the game's size, then the sizes and formats the packs and the game take."""
import io
import json

from PIL import Image
import numpy as np

import framing
import gx
from look import Look, Reflecting

FACE, BODY, ICON, TIMES = 42, 64, 58, 4      # the game's sizes; an icon's longer side
BIG = FACE * TIMES


def on_black(picture):
    """what draw gives, on black: bytes"""
    return np.clip(picture[:, :, :3].astype(float) * 255 + .5, 0, 255).astype(np.uint8)


def clear(picture):
    """what draw gives, with its clearness: bytes"""
    a = picture[:, :, 3:4]
    colour = np.where(a > 1e-4, picture[:, :, :3] / np.maximum(a, 1e-4), 0)
    return np.clip(np.dstack([colour, a]) * 255 + .5, 0, 255).astype(np.uint8)


def portrait(models, eyes, options, view=framing.best, fine=4):
    """the head, normal above shiny, each framed by itself"""
    looks = [Look(m, eyes, options) for m in models]
    return np.vstack([on_black(x.draw(view(x), BIG, fine=fine)) for x in looks])


def pictures(models, eyes, options, view=framing.best):
    """(the head, normal above shiny; the whole Pokemon, [normal, shiny]). Where both models stand the same, both are seen from the same place"""
    normal, shiny = [Look(m, eyes, options) for m in models]
    first = view(normal)
    same = len(normal.points) == len(shiny.points) and len(normal.parts) == len(shiny.parts) and \
        float(np.abs(normal.points - shiny.points).max()) < .02 * first[2]
    if same:
        shiny.hidden = normal.hidden
    second = first if same else view(shiny)
    face = np.vstack([on_black(x.draw(v, BIG, fine=4)) for x, v in ((normal, first), (shiny, second))])
    normal.hidden = shiny.hidden = None
    first = framing.whole(normal)
    second = first if same else framing.whole(shiny)
    return face, [clear(x.draw(v, BODY * TIMES, fine=3)) for x, v in ((normal, first), (shiny, second))]


def other_side(models, eyes, options, view=framing.best):
    """the head looking to the right. A head that does not look straight ahead needs its own turn there"""
    options = dict(options, right=1)
    if 'right_turn' in options:
        options['turn'] = options['right_turn']
    return portrait(models, eyes, options, view)


def shadow_lugia(model):
    """XD's own model. The game shows one picture of it, normal or shiny"""
    look = Reflecting(model, '..e..', dict(turn=30, pitch=4, motion=0))
    turned, middle, _ = framing.best(look)
    face = on_black(look.draw((turned, middle + np.array([0, .2, 0]) @ turned, 14.6), BIG, fine=4))
    return np.vstack([face, face]), [clear(look.draw(framing.whole(look), BODY * TIMES, fine=3))] * 2


def shrink(picture, w, h):
    """a picture (colour times clearness) at another size, as bytes, without a dark or a light edge"""
    b = np.dstack([np.asarray(Image.fromarray(picture[:, :, i].astype(np.float32)).resize((w, h), Image.LANCZOS)) for i in range(4)])
    a = np.clip(b[:, :, 3:4], 0, 1)
    colour = np.where(a > 1 / 255, b[:, :, :3] / np.maximum(a, 1 / 255), 0)
    return np.clip(np.dstack([colour, a]) * 255 + .5, 0, 255).astype(np.uint8)


def spread(mask, r):
    out, n = mask.copy(), int(np.ceil(r + 1))
    h, w = mask.shape
    for y in range(-n, n + 1):
        for x in range(-n, n + 1):
            weight = min(1., r + 1 - np.hypot(x, y))
            if weight <= 0 or not (x or y):
                continue
            part = out[max(0, y):h - max(0, -y), max(0, x):w - max(0, -x)]
            np.maximum(part, mask[max(0, -y):h - max(0, y), max(0, -x):w - max(0, x)] * weight, out=part)
    return out


def lined(body, r=3.2):
    """a whole picture with the thin black line round it that the game's own have (r: at four times their size)"""
    a = body.astype(np.float32) / 255
    a[:, :, :3] *= a[:, :, 3:4]
    solid = (a[:, :, 3] > .25).astype(np.float32)
    a[:, :, 3] += (1 - a[:, :, 3]) * (spread(solid, r) * spread(1 - solid, 1.5))
    return a


def strip(icon, w):
    """a box icon as the game's texture has it: three times one below the other, at the bottom of its square, a pixel higher, two pixels higher"""
    k = icon.shape[1] // w
    h = icon.shape[0] // k
    out, x = np.zeros((192 * k, 64 * k) + icon.shape[2:], icon.dtype), (64 - w) // 2 * k
    for f in range(3):
        y = (f * 64 + 64 - h - (f if h + f <= 64 else 0)) * k
        out[y:y + h * k, x:x + w * k] = icon
    return out


def icon_name(b, w, h):
    pal, pixels = gx.split_colours(b, w, h)
    texels = strip(pixels, w).reshape(48, 4, 8, 8).transpose(0, 2, 1, 3).tobytes()
    return gx.indexed_name(64, 192, texels, pal)


def icons(both):
    """(w, h, [file of the normal and the shiny box icon], [the same four times as large])"""
    both = [lined(x) for x in both]
    ys, xs = np.nonzero(np.maximum(both[0][:, :, 3], both[1][:, :, 3]) >= .13)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    scale = ICON / max(x1 - x0, y1 - y0)
    w, h = max(1, round((x1 - x0) * scale)), max(1, round((y1 - y0) * scale))
    both = [a[y0:y1, x0:x1] for a in both]
    return w, h, [gx.colours(shrink(a, w, h)) for a in both], [shrink(a, w * TIMES, h * TIMES) for a in both]


def small(face):
    """a portrait (normal above shiny) as the packs take it"""
    two = [np.asarray(Image.fromarray(face[BIG * i:BIG * (i + 1)]).resize((FACE, FACE), Image.LANCZOS)) for i in (0, 1)]
    return gx.encode(np.dstack([np.vstack(two), np.full((2 * FACE, FACE), 255, np.uint8)]))


def ring():
    """the game's circle: how much of each point of a portrait it shows"""
    y, x = np.mgrid[:BIG, :BIG] + .5 - BIG / 2
    return np.clip(22.5 * TIMES - np.hypot(x, y) + .5, 0, 1)


def round_face(face):
    """a portrait for the sharp set: clear outside the game's circle"""
    return np.dstack([face, (np.vstack([ring()] * 2) * 255 + .5).astype(np.uint8)])


def png(im):
    out = io.BytesIO()
    Image.fromarray(im).save(out, 'PNG', compress_level=9)
    return out.getvalue()


def files(face, both=None, right=None):
    """every file of a look: 'face', 'body', 'body-shiny', 'icon', 'icon-shiny' for the packs, the same with 'sharp-' in front as PNG (a face as wide as the
    disc's own when there is one that looks to the right), and 'facts': the size of its icon and the names of its sharp pictures"""
    out = {'face': small(face), 'sharp-face': png(round_face(face))}
    facts = {'names': {'face': gx.face_name(out['face'])}}
    if right is not None:
        out['sharp-both'] = png(np.hstack([round_face(face), round_face(right)]))
    if both:
        w, h, icon, large = icons(both)
        facts['size'] = w, h
        for i, end in enumerate(('', '-shiny')):
            out['body' + end] = gx.encode(shrink(lined(both[i]), BODY, BODY))
            out['icon' + end], out['sharp-icon' + end] = icon[i], png(strip(large[i], w))
            facts['names']['icon' + end] = icon_name(icon[i], w, h)
    out['facts'] = json.dumps(facts).encode()
    return out


def draw(how, models, eyes, options, both_ways):
    """every file of a look. how: 'look' (portrait and whole picture), 'letter' (the same, the whole letter in the circle), 'giant', 'face' (portraits alone),
    'by hand' (the same, finer), 'shadow' (Shadow Lugia); both_ways: with the portrait that looks to the right"""
    if how == 'shadow':
        return files(*shadow_lugia(models[0]))
    if how in ('giant', 'face', 'by hand'):
        return files(portrait(models, eyes, options, framing.giant if how == 'giant' else framing.best, 6 if how == 'by hand' else 4))
    view = framing.round_whole if how == 'letter' else framing.best
    return files(*pictures(models, eyes, options, view), other_side(models, eyes, options, view) if both_ways else None)
