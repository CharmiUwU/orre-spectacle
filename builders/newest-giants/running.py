"""Pictures that run over a giant's parts all the time.

What runs lies as a picture object of its own behind the whole picture that the part has; that one stays the first, and is what a
game shows that does not know of the clip."""
import struct
from collections import namedtuple

import numpy as np

import colours
import new_parts
import places
import shading
import texels
from giant import EDGE
from swordfix import enc, put_x, put_y

ACROSS, DOWN, SHARE = 2, 3, 9          # (what a run changes: a picture object's place, or how much of it is mixed in)
# how a picture object goes into what those before it gave, its colour and its opacity: its colour instead of theirs, laid on
# them by its opacity, mixed in by its share, multiplied
INSTEAD, LAID, MIXED, TIMES = (5, 5), (1, 5), (3, 5), (4, 5)
SOFT = 256                             # (a picture with soft edges is no larger than this)

Run = namedtuple('Run', 'texture what ticks keys even', defaults=(True,))      # (even: from key to key, else held)
Lies = namedtuple('Lies', 'scale place wrap ratio', defaults=((1, 1),))        # (ratio: our uv for one of Sword's, across and down)


# ---- picture objects ----

def laid(giant, part, place, wrap):
    """how a picture object lies on a part so that it reads a picture as Sword does, whose own lies at `place`"""
    (a, b, c, d), _miss = giant.fit(part)
    t = part.texture
    across, down = t.repeat_s / t.scale[0], t.repeat_t / t.scale[1]
    kx, ky = place[0] * a * across, place[1] * c * down
    return Lies((1 / kx, 1 / ky), (t.trans[0] - float(put_x(place, b)) / kx, t.trans[1] - float(put_y(place, d)) / ky),
                tuple(EDGE[x] for x in wrap), (a * across, c * down))


def as_own(part):
    """as the part's own picture lies"""
    t = part.texture
    return Lies((t.scale[0] / t.repeat_s, t.scale[1] / t.repeat_t), t.trans[:2], (t.wrap_s, t.wrap_t))


def picture_object(giant, like, entry, lies, how):
    """a picture object with the settings of another one: its place"""
    at = giant.add(bytes(giant.data[like:like + 0x5C]))
    for pointer in (0, 4, 0x50, 0x54, 0x58):
        giant.set(at + pointer, 0)
    new_parts.lay(giant, at, lies.scale, lies.place, lies.wrap)
    struct.pack_into('>If', giant.data, at + 0x40, giant.u32(at + 0x40) & ~0xFFF0000 | how[0] << 16 | how[1] << 20, 1.0)
    giant.point(at + 0x4C, entry)
    return at


def behind(giant, material, items):
    """picture objects behind those a material has: their places. items: (the picture's entry, how it lies, how it goes in)"""
    before, out = giant.textures(material), []
    for number, item in enumerate(items, len(before)):
        at = picture_object(giant, before[0], *item)
        giant.set(at + 8, number)
        giant.point((before + out)[-1] + 4, at)
        giant.set(material + 4, giant.u32(material + 4) | 0x10 << number)
        out.append(at)
    return out


def rounds(texture, lies, ticks, across=0, down=0):
    """a picture object that goes on by `across` and `down` of Sword's uv in a round"""
    steps = (ACROSS, across, across / lies.ratio[0]), (DOWN, down, -down / lies.ratio[1])
    return [Run(texture, what, ticks, [(0, lies.place[what - 2]), (ticks, lies.place[what - 2] + step)]) for what, by, step in steps if by]


# ---- pictures ----

def picture(source, n, which='Col0Tex', most=1024):
    """one of Sword's pictures, doubled where that makes no side longer than `most`"""
    a = source.finer.rgba(n, which)
    return a if max(a.shape[:2]) <= most else source.plain.rgba(n, which)


def linear(a):
    return colours.linear(a[:, :, :3] / 255.)


def glowing(rgb):
    """linear colours as the whole picture of a part that shines by itself has them (without its form: a picture that runs cannot
    carry the shape under it)"""
    return enc(shading.finish(np.asarray(rgb, np.float32), np.ones(rgb.shape[:2], np.float32), 1.0, 1.0))


def raised(rgb, top):
    """a picture brighter by `top`: the still shade that is multiplied into it can only darken"""
    return np.concatenate([np.clip(rgb * top, 0, 255), np.full(rgb.shape[:2] + (1,), 255.)], 2).round().astype(np.uint8)


def add(giant, rgba, soft=False):
    """a new picture, the same one only once: the place of its entry"""
    key = rgba.shape, rgba.tobytes(), soft
    if key not in giant.added:
        content, form = (texels.rgba8(rgba), texels.RGBA8) if soft else (texels.cmpr(rgba), texels.CMPR)
        giant.added[key] = new_parts.new_picture(giant, content, rgba.shape[1], rgba.shape[0], form)
    return giant.added[key]


def _parts(giant, n):
    """one part of each of our materials that are Sword's `n`"""
    out = {}
    for part in sorted(giant.made_of(n), key=lambda p: p.index):
        out.setdefault(part.mesh.material, part)
    return list(out.values())


# ---- the kinds ----

def own(giant, n, ticks, across=0, down=0):
    """the part's one picture runs"""
    out, look = [], giant.source.info.look(n)
    for part in _parts(giant, n):
        lies = laid(giant, part, look['C'], look['wc'])._replace(place=part.texture.trans)
        out += rounds(giant.textures(giant.place(part))[0], lies, ticks, across, down)
    return out


def under(giant, n, ticks, across=0, down=0):
    """the second picture runs beneath the first one, which lies still and has an opacity of its own"""
    source, out = giant.source, []
    look, first = source.info.look(n), picture(source, n)
    still = first.copy()
    still[:, :, :3] = glowing(linear(first))[:, :, :3]
    while max(still.shape[:2]) > SOFT:
        still = texels.half(still)
    run = add(giant, glowing(linear(picture(source, n, 'LyCol0Tex')) + look['rest'][2:5]))
    still = add(giant, still, True)
    for part in _parts(giant, n):
        lies = laid(giant, part, look['L'], look['wl'])
        items = (run, lies, INSTEAD), (still, laid(giant, part, look['C'], look['wc']), LAID)
        out += rounds(behind(giant, giant.place(part), items)[0], lies, ticks, across, down)
    return out


def layer(giant, n, ticks, across=0, down=0):
    """the second picture runs, and is all that shows or lies on one even colour; the first one's opacity stays with the part's
    whole picture"""
    source, out = giant.source, []
    look, even = source.info.look(n), linear(picture(source, n)).reshape(-1, 3).mean(0)
    second, (share, _light, *added, _tint) = picture(source, n, 'LyCol0Tex', 512), look['rest']
    a = second[:, :, 3:] / 255. * share
    run = add(giant, glowing(even * (1 - a) + (linear(second) + np.array(added)) * a))
    for part in _parts(giant, n):
        lies = laid(giant, part, look['L'], look['wl'])
        out += rounds(behind(giant, giant.place(part), [(run, lies, INSTEAD)])[0], lies, ticks, across, down)
    return out


def pulse(giant, n, ticks, share):
    """the second picture comes and goes over the first one, up to a share of it"""
    part, = _parts(giant, n)
    old, state = giant.look.picture(part.texture.image).astype(float), tuple(giant.source.info.look(n)['rest'])
    h, w = old.shape[:2]
    shades = shading.shade(giant, sorted(giant.made_of(n), key=lambda p: p.index), w, h)

    def with_second(share):
        rgb, _opacity, light = colours.compose(giant.source, giant.source.finer, n, giant.fit(part)[0], w, h, (share,) + state[1:])
        return enc(shading.finish(rgb, light, shades)).astype(float)
    new = np.clip(old + with_second(1.0) - with_second(0.0), 0, 255).round().astype(np.uint8)
    new[:, :, 3] = 255
    texture, = behind(giant, giant.place(part), [(add(giant, new), as_own(part), MIXED)])
    struct.pack_into('>f', giant.data, texture + 0x44, 0.0)
    return [Run(texture, SHARE, ticks, [(k * ticks / 20, share * (.5 - .5 * float(np.cos(2 * np.pi * k / 20)))) for k in range(21)])]


def shade(giant, n, ticks, across=0, down=0):
    """the second picture runs and is all the colour there is; the shape's shading, out of the whole picture there was, lies still
    on it"""
    part, = _parts(giant, n)
    look, second, box = giant.source.info.look(n), picture(giant.source, n, 'LyCol0Tex')[:, :, :3], giant.fit(part)[0]
    old = giant.look.picture(part.texture.image)[:, :, :3].astype(float)
    h, w = old.shape[:2]
    u, v = np.meshgrid(colours.across(box, w), colours.down(box, h))
    now = colours.layer(second.astype(np.float32), look, 'L', u.ravel(), v.ravel()).reshape(h, w, 3)
    shades = (old.sum(2) + 1) / (now.sum(2) + 1)
    seen = places.cover(giant, giant.made_of(n), w, h)
    top = min(float(np.percentile(shades[seen], 99.5)), 250 / float(second.max()))
    still = np.clip(shades.reshape(h // 2, 2, w // 2, 2).mean((1, 3)) / top * 255, 0, 255)[:, :, None]
    run, still = add(giant, raised(second, top)), add(giant, raised(np.repeat(still, 3, 2), 1))
    lies = laid(giant, part, look['L'], look['wl'])
    texture = behind(giant, giant.place(part), [(run, lies, INSTEAD), (still, as_own(part), TIMES)])[0]
    return rounds(texture, lies, ticks, across, down)


def _fire(giant, n):
    """a fire's three pictures. In Sword two running masks and a still one say how far the colour goes from the outer to the
    inner one; here the first mask is painted from colour to colour, the second one lies on it with the inner colour, by its
    share, and the still one on both"""
    source, own = giant.source, giant.source.info.mats[n]['colours']
    outer, inner = (np.array(own[k][:3], float) for k in ('BaseColor0', 'LayerColor0'))
    first, second, still = (source.plain.rgba(n, k) / 255. for k in ('Blend0Tex', 'Blend1Tex', 'LerpTex'))

    def colour(s):
        return colours.display(outer + (inner - outer) * np.clip(s, 0, 1)[:, :, None])

    def share(s):
        """how far the shown colour has gone, by its green"""
        dark = colour(0 * s)
        return (colour(s) - dark)[:, :, 1] / float((colour(1 + 0 * s) - dark)[0, 0, 1])

    def rgba(rgb, a):
        return (np.concatenate([rgb, a[:, :, None]], 2) * 255 + .5).clip(0, 255).astype(np.uint8)
    # two shares one after the other come to a little less than their sum: the second one is raised until they come nearest to it
    x, y = (q.ravel() for q in np.meshgrid((np.arange(200) + .5) / 200, (np.arange(200) + .5) / 200))
    s, t = (colours.sample(a.astype(np.float32), x, y, (0, 0))[:, 0][None] for a in (first, second))
    both, s, t = share(np.minimum(1, s + t)), share(s), share(t)
    power = min(np.arange(1, 3.01, .05), key=lambda p: float(np.abs(1 - (1 - s) * (1 - t) ** p - both).mean()))
    over = 1 - (1 - np.clip(share(second[:, :, 0]), 0, 1)) ** power
    # the still one: right over no fire and over full fire
    lo, hi = share(still[:, :, 0]), share(np.minimum(1, 1 - still[:, :, 3] + still[:, :, 0]))
    a = np.clip(1 + lo - hi, 0, 1)
    q = np.clip(lo / np.maximum(a, 1 / 255.), 0, 1)[:, :, None]
    none, full = np.zeros(a.shape), np.ones(a.shape)
    return (add(giant, rgba(colour(first[:, :, 0]), np.ones(first.shape[:2]))),
            add(giant, rgba(np.tile(colours.display(inner), second.shape[:2] + (1,)), over), True),
            add(giant, rgba(colour(none) * (1 - q) + colour(full) * q, a), True))


def fire(giant, n, ticks, down):
    """a part that burns. down: how far the fire's two masks climb in a round"""
    out, plain, pictures = [], (1.0, 1.0, 0.0, 0.0, 0.0, 0.0), _fire(giant, n)
    for part in _parts(giant, n):
        runs, still = laid(giant, part, plain, (0, 0)), laid(giant, part, plain, (1, 1))
        items = zip(pictures, (runs, runs, still), (INSTEAD, LAID, LAID))
        for texture, by in zip(behind(giant, giant.place(part), items), down):
            out += rounds(texture, runs, ticks, 1, by)
    return out
