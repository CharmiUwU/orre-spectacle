"""The giant Mimikyu of Let's Snuggle Forever with its own shading.

Ultra Sun draws it as it draws every Pokemon, in six colour stages with three tables of light:
  shade  = t0 + t1 - .5 + t1 - .5                    each sum held within 0..1; t1 is the picture of the shaded colour
  colour = (t0 x m + shade x (1 - m)) x (1 + green)  m = red x the third picture's alpha
Red and green are read from the model's own tables by the angle between the surface and the view.  The converter had kept t0 alone,
so the cloth was one flat colour.  The player brings the light as it does for models with a plan of their own: green in the vertex
colour, red in its alpha.
"""
import struct

import megafx
import zbank
from zbank import u16, u32

ROW, MODEL, PART = 726, 6112, b'ez_2_726_atk_pk02'
TAIL = 2                               # material of a stiff piece without normals
LIGHT = 4, 2, 2, 2                     # the player's plan (green in the colour, red in the alpha), the angle each table is read with
# A stage: picture, swap, constants of colour and alpha, then colour a b c d and operation, alpha a b c d and operation.
# Colours: 0 the last stage, 1 its alpha, 8 picture, 10 vertex, 12 one, 15 nothing.  Alpha: 0 last, 4 picture, 5 vertex, 7 nothing.
# Operation 4 takes one half off.
STAGES = ((2, 0, 12, 0, 15, 15, 15, 15, 0, 7, 4, 5, 7, 0),              # m
          (1, 0, 12, 0, 15, 15, 15, 8, 0, 7, 7, 7, 0, 0),               # t1
          (0, 0, 12, 0, 8, 15, 15, 0, 4, 7, 7, 7, 0, 0),                # t0 + t1 - .5
          (1, 0, 12, 0, 8, 15, 15, 0, 4, 7, 7, 7, 0, 0),                # .. + t1 - .5
          (0, 0, 12, 0, 0, 8, 1, 15, 0, 7, 7, 7, 0, 0),                 # t0 where m is 1
          (255, 0, 12, 0, 15, 0, 10, 0, 0, 7, 7, 7, 0, 0))              # x (1 + green)


def shade(bank, cartridge):
    pack = cartridge.effect(MODEL)
    tables = megafx.lighting_luts(pack[megafx.model_pack(pack)[0][0][1]:])
    red, green = tables[megafx.LUT_RR], tables[megafx.LUT_RG]
    light = b''.join(bytes(max(0, min(255, round(x * 255))) for x in t) for t in (red, green, tables.get(megafx.LUT_RB) or red))
    # A round body shows every angle, each with a weight that grows towards the view: what green is on the whole.
    mean = sum(green[k] * (k + .5) for k in range(128)) / sum(k + .5 for k in range(128))
    done = 0
    for r in zbank.rows(bank):
        for k in range(u32(bank, r[4] + 8) if r[0] == ROW else 0):
            p = r[4] + u32(bank, r[4] + u32(bank, r[4] + 12) + 4 * k)
            if bytes(bank[p:p + 32]).split(b'\0')[0] == PART:
                shade_part(bank, p, light, round(255 * mean))
                done += 1
    if done != 2:
        raise ValueError('The giant Mimikyu is not where it should be')


def shade_part(bank, p, light, mean):
    """The part keeps its length: its materials have the same constants all along and share the first one's list from now on; the
    tables lie where the second's was."""
    frames, count, pieces = u16(bank, p + 0x20), u16(bank, p + 0x24), u16(bank, p + 0x26)
    materials = [p + u32(bank, p + 0x34) + 256 * k for k in range(count)]
    lists = [struct.unpack_from('>2I', bank, m + 0x18) for m in materials]
    first, size = lists[0]
    same = bytes(bank[p + first:p + first + size])
    at = (lists[1][0] + 15) & ~15
    if (any(n != size or any(bank[p + o + n * f:p + o + n * (f + 1)] != same for f in range(frames)) for o, n in lists)
            or at + len(light) > lists[1][0] + size * frames):
        raise ValueError('The giant Mimikyu is not as the converter leaves it')
    bank[p + at:p + at + len(light)] = light
    for m in materials:
        struct.pack_into('>I', bank, m + 0x18, first)
        bank[m + 8] = len(STAGES)
        for k, stage in enumerate(STAGES):
            bank[m + 0x30 + 16 * k:m + 0x40 + 16 * k] = bytes(stage) + bytes(2)
        struct.pack_into('>I4B', bank, m + 0xF0, at, *LIGHT)
    for k in range(pieces):
        material, _, corners, vertices, skin = struct.unpack_from('>HHIII', bank, p + u32(bank, p + 0x38) + 16 * k)
        if material == TAIL and not skin:
            for v in range(corners):
                bank[p + vertices + 40 * v + 12:p + vertices + 40 * v + 16] = bytes((mean, mean, mean, 255))
