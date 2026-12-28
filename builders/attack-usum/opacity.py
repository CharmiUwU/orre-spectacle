"""An opacity that a material takes from the red of its vertex colour: Ice Ball's ice (its picture plus that red, about a half).

The player's stages hand an alpha the vertex's own alpha only, and there stands the light's blue: the ball was solid in the middle, where the light is
strongest. The red comes in by a third texture coordinate instead. It lies on the line between two neighbouring texels of one of the material's own
pictures whose reds, less one of the fixed eighths, are the smallest and the largest red of the mesh. No picture is added. After props3ds.py."""
import struct

import numpy as np

import megafx
import pica
from zbank import pad, parts, replaced, rows, u16, u32, with_parts

BY_VERTEX = bytes((7, 7, 7, 5))        # alpha inputs of a stage that hands on the vertex's alpha
BY_PICTURE = bytes((6, 7, 7, 4))       # the picture's, less a constant
OWN_COLOUR = 0


def channel(cartridge, model):
    """{number of a material: channel of the vertex colour (0 red, 1 green, 2 blue) that one of its alphas reads}"""
    data, found = cartridge.effect(model), {}
    sections = megafx.model_pack(data)
    ends = sorted([o for s in sections for _, o in s] + [len(data)])
    shaders = {name: megafx.shader_regs(data[o:ends[ends.index(o) + 1]]) for name, o in sections[4]}
    for k, m in enumerate(cartridge.model(model)['materials']):
        regs = shaders.get(m['fsh']) or {}
        for s in range(6):
            for a, _, code in pica.reads(regs, s, OWN_COLOUR):
                if a and code > 1:
                    if code & 1:
                        raise ValueError('%s: one less a channel of the vertex colour' % m['name'])
                    found[k] = (code >> 1) - 1
    return found


def reds(block, number):
    """the red of a block's picture (GX RGBA8)"""
    entry = u32(block, 20) + 16 * number
    w, h = struct.unpack_from('>HH', block, entry)
    tiles = np.frombuffer(block, np.uint8, 4 * w * h, u32(block, entry + 12)).reshape(h // 4, w // 4, 2, 16, 2)
    return tiles[:, :, 0, :, 1].reshape(h // 4, w // 4, 4, 4).transpose(0, 2, 1, 3).reshape(h, w).astype(float)


def texels(block, pictures, low, high):
    """two neighbouring texels A and B with (A - K) x scale = low and (B - K) x scale = high
    -> how far off, picture, eighths taken from 8 for K, code of the scale, places of A and B, size of the picture"""
    best = []
    for number in pictures:
        red = reds(block, number)
        h, w = red.shape
        for dy, dx in ((0, 1), (1, 0)):
            here, there = red[:h - dy, :w - dx], red[dy:, dx:]
            for a, b, turned in ((here, there, False), (there, here, True)):
                for eighths in range(1, 8):
                    k = 255 * (8 - eighths) / 8.
                    for scale in (0, 1, 2):
                        off = np.abs((a - k) * 2 ** scale - low) + np.abs((b - k) * 2 ** scale - high) + (np.minimum(a, b) < k - .5) * 99.
                        y, x = (int(i) for i in np.unravel_index(off.argmin(), off.shape))
                        ends = (x + .5, y + .5), (x + dx + .5, y + dy + .5)
                        best.append((float(off[y, x]), number, eighths, scale, *(ends[::-1] if turned else ends), (w, h)))
    return min(best)


def treated(block, part, k, which):
    """a part with that channel of the vertex colour in the opacity of its material k"""
    materials, table = struct.unpack_from('>2I', part, 0x34)
    head = materials + 0x100 * k
    ticks, units, old, size = u16(part, 0x20), part[head + 9], u32(part, head + 0x18), u32(part, head + 0x1C)
    stages = [head + 0x30 + 16 * s for s in range(part[head + 8])]
    at = [o for o in stages if part[o] == 255 and part[o + 9:o + 13] == BY_VERTEX and part[o + 13] in (0x20, 0x40)]
    if len(at) != 1 or units > 2 or size != 24 + 24 * units:
        raise ValueError('a material with no room for its opacity')
    batches = [struct.unpack_from('>HHIII', part, table + 16 * j) for j in range(u16(part, 0x26))]
    values = [(offset, np.frombuffer(part, np.uint8, 40 * count, offset).reshape(-1, 40)[:, 12 + which].astype(float))
              for material, _, count, offset, _ in batches if material == k]
    low, high = min(v.min() for _, v in values), max(v.max() for _, v in values)
    off, picture, eighths, scale, a, b, (w, h) = texels(block, sorted({u16(part, head + 0x20 + 4 * i) for i in range(units)}), low, high)
    if off >= 1.5 or high <= low:
        raise ValueError('no two texels of a picture fit the opacity')
    out = pad(bytearray(part))
    frames = len(out)
    for t in range(ticks):
        out += part[old + size * t:old + size * (t + 1)] + bytes(24 * (2 - units)) + struct.pack('>6f', 1, 0, 0, 0, 1, 0)
    pad(out)
    struct.pack_into('>II', out, head + 0x18, frames, 24 + 24 * 3)
    out[head + 9] = 3
    struct.pack_into('>H', out, head + 0x28, picture)
    o = at[0]
    out[o:o + 2] = bytes((2, 1))
    out[o + 3] = eighths
    out[o + 9:o + 13] = BY_PICTURE
    out[o + 13] |= 1 | scale << 3
    for offset, v in values:
        for j, u in enumerate((v - low) / (high - low)):
            struct.pack_into('>2f', out, offset + 40 * j + 32, (a[0] + (b[0] - a[0]) * u) / w, (a[1] + (b[1] - a[1]) * u) / h)
    return bytes(out)


def treat(cartridge, data, models):
    """the bank of this folder (bytes) -> the same with these opacities, how many materials have one
    models: {row: [(model, motion) of its parts]}"""
    new, count = {}, 0
    for r in rows(data):
        if r[4] in new:
            continue
        block, change = data[r[4]:r[4] + r[5]], {}
        for i, (part, (model, _)) in enumerate(zip(parts(block), models[r[0]])):
            for k, which in channel(cartridge, model).items():
                change[i] = treated(block, change.get(i, part), k, which)
                count += 1
        if change:
            new[r[4]] = with_parts(block, change)
    return replaced(data, new), count
