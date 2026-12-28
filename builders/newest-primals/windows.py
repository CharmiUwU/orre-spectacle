"""Primal Kyogre's windows with smooth outlines: the glow in its colours, a heart where a patch is deep, the mouth with its teeth.

What the rays found has the steps of a rough grid. The areas are drawn again here: each one softened at its edge and filled with its own
colours. All sizes are for a picture of 512 texels and grow with it."""
import math

import numpy as np
from PIL import Image, ImageFilter

EDGE, STEEP = 1.5, 0.2                                  # (how round an outline is, and how soft)
PLAIN, COLOUR, HEART = 1.0, 1.5, 7                      # (how far colours run into each other: outside the glow, in it, in a heart)
DEEP, HEARTS = 10, (0.65, 1.0)                          # (how deep a patch has to be for a heart, and where in it the heart begins)
BLEED = 2                                               # (colour past the edge of the windows, for the texture filter)
# the mouth: its flat back edge, the rim there, how soft the band along the lips is and where it shows, the line of teeth
BACK, RIM, SOFT, BAND, LINE, TEETH, FINE = 4, (2, 4), 4, (0.05, 0.35), (5, 4, 1.0), 12, 6.0


def rise(low, high, x):
    """from 0 at low to 1 at high, soft at both ends"""
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def blur(picture, size):
    return picture.filter(ImageFilter.GaussianBlur(size))


def mask(where):
    return Image.fromarray(np.where(where, 255, 0).astype(np.uint8))


def values(picture):
    return np.asarray(picture).astype(float)


def flood(area, starts, width):
    """the texels of an area that hang together with these"""
    found, waiting = set(starts), list(starts)
    while waiting:
        at = waiting.pop()
        x = at % width
        for to in ((at - 1) if x else -1, (at + 1) if x < width - 1 else -1, at - width, at + width):
            if 0 <= to < len(area) and area[to] and to not in found:
                found.add(to)
                waiting.append(to)
    return found


def spread(colours, where, size):
    """the colours of an area, softened inside it and carried on past its edge"""
    only = Image.composite(colours, Image.new('RGB', colours.size), mask(where))
    near, far = ((values(blur(only, s)), values(blur(mask(where), s))[..., None]) for s in (size, size * 4))
    out = np.empty(near[0].shape)
    out[:] = np.asarray(colours)[where].astype(np.int64).sum(0) / max(1, where.sum())
    for (sums, weight), least in ((far, 2), (near, 8)):
        out = np.where(weight >= least, sums * 255.0 / np.maximum(weight, 1), out)
    return out


def draw(rgba, width, height, hits, glows, how, look):
    """rgba: the painted shell, changed in place"""
    scale, count, shape = width / 512.0, width * height, (height, width)
    window, layer = np.zeros(count, bool), np.zeros(count, np.uint8)
    window[list(hits)] = True
    layer[list(glows)] = list(glows.values())
    window, layer = window.reshape(shape), layer.reshape(shape)
    whole = values(blur(mask(window), EDGE * scale))

    def outline(where):
        part = values(blur(mask(where), EDGE * scale))
        return np.where(window & (whole > 0), rise(0.5 - STEEP, 0.5 + STEEP, part / np.maximum(whole, 1)), 0.0)
    pixels = np.frombuffer(rgba, np.uint8).reshape(*shape, 4)
    colours = Image.fromarray(pixels[..., :3].copy())
    out = spread(colours, window & (layer == 0), PLAIN * scale)
    for level in sorted(set(glows.values())):
        edge = outline(layer >= level)[..., None]
        out = out + (spread(colours, layer == level, COLOUR * scale) - out) * edge
    core = mask(layer > 0)
    for _ in range(round(DEEP * scale)):
        core = core.filter(ImageFilter.MinFilter(3))
    deep = np.zeros(count, bool)
    deep[list(flood((layer > 0).ravel().tolist(), np.flatnonzero(np.asarray(core)).tolist(), width))] = True
    edge = outline(deep.reshape(shape))
    middle = values(blur(Image.fromarray(np.rint(edge * 255).astype(np.uint8)), HEART * scale))
    out = out + (np.array(how['heart'][look], float) - out) * (rise(*HEARTS, middle / 255.0) * edge)[..., None]
    out, inside = out.reshape(count, 3), window.ravel().tolist()
    mouth(out, inside, width, height, how['mouth'], look)
    for x, y in how['tusks']:                           # (at the corners of the mouth: plain)
        out[list(flood(inside, [int(y * height) * width + int(x * width)], width))] = how['mouth']['base'][look]
    out = out.reshape(*shape, 3)
    drawn = np.where(window[..., None], np.clip(np.rint(out), 0, 255), pixels[..., :3]).astype(np.uint8)
    only = Image.composite(Image.fromarray(drawn), Image.new('RGB', (width, height)), mask(window))
    sums, weight = values(blur(only, BLEED * scale)), values(blur(mask(window), BLEED * scale))[..., None]
    past = np.minimum(255, np.floor(sums * 255.0 / np.maximum(weight, 1) + 0.5))
    drawn = np.where(~window[..., None] & (weight >= 3), past, drawn).astype(np.uint8)
    pixels[..., :3] = drawn


def distance(sources, width, height):
    """how far every texel of a box is from the nearest source, in steps to all eight neighbours"""
    out = [0.0 if source else 1e9 for source in sources]
    steps = (-1, 0, 1), (0, -1, 1), (-1, -1, 1.4142), (1, -1, 1.4142)
    for order, sign in ((range(width * height), 1), (range(width * height - 1, -1, -1), -1)):
        for at in order:
            x, y = at % width, at // width
            for dx, dy, length in steps:
                u, v = x + dx * sign, y + dy * sign
                if 0 <= u < width and 0 <= v < height:
                    out[at] = min(out[at], out[v * width + u] + length)
    return out


def mouth(out, inside, width, height, how, look):
    """the window under the jaw: plain, with a rim at the back, a soft band along the lips and a thin line of teeth"""
    scale = width / 512.0
    island = flood(inside, [int(how['at'][1] * height) * width + int(how['at'][0] * width)], width)
    xs, ys = [i % width for i in island], [i // width for i in island]
    left, right, top, bottom = min(xs), max(xs), min(ys), max(ys)
    back, middle = bottom - BACK * scale, (left + right) / 2.0
    x0, y0, w, h = left - 2, top - 2, right - left + 5, bottom - top + 5
    free = [not (0 <= x < width and 0 <= y < height and y * width + x in island) for y in range(y0, y0 + h) for x in range(x0, x0 + w)]
    border = [y * w + x for y in range(h) for x in range(w) if x in (0, w - 1) or y in (0, h - 1)]
    outer = flood(free, border, w)                      # (without the holes in it, where the tusks come through)
    lips = [i in outer and y0 + i // w < back for i in range(w * h)]
    rim = distance([i in outer and y0 + i // w >= back for i in range(w * h)], w, h)
    line = distance(lips, w, h)
    line = Image.frombytes('L', (w, h), bytes(min(255, int(v * FINE + 0.5)) for v in line))
    line = [v / FINE for v in blur(line, 1.0 * scale).tobytes()]
    pad = int(SOFT * scale * 3) + 2
    wide = np.zeros((h + 2 * pad, w + 2 * pad), bool)
    wide[:max(0, math.ceil(back) - y0 + pad)] = True
    wide[pad:pad + h, pad:pad + w] = np.array(lips).reshape(h, w)
    band = blur(mask(wide), SOFT * scale).crop((pad, pad, pad + w, pad + h)).tobytes()
    first, high, thick = LINE
    for i in island:
        x, y = i % width, i // width
        at = (y - y0) * w + x - x0
        inner = float(rise(*RIM, rim[at] / scale))
        turn = math.atan2((x + 0.5 - middle) / ((right - left) / 2.0 / max(1.0, bottom - top)), back - y)
        tooth = abs(line[at] / scale - (first + high * abs(2 * ((turn / math.pi * TEETH + 0.5) % 1.0) - 1)))
        colour = how['rim'][look]
        for tone, share in (('base', inner), ('band', float(rise(*BAND, band[at] / 255.0)) * inner * 0.9),
                            ('teeth', (1 - float(rise(thick * 0.5, thick * 0.5 + 0.9, tooth))) * inner)):
            colour = [a + (b - a) * share for a, b in zip(colour, how[tone][look])]
        out[i] = colour
