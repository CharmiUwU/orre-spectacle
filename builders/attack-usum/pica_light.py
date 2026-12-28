"""The light of the 3DS's props: three tables in the model (red, green, blue), each looked up with an angle its material names.

The player reads them at every vertex in every picture and hands them to the material in the vertex colour and alpha, by one of these plans:
  hand    colour = its own x blue, alpha = red        (K0 + blue x own colour + red x K2: fists, hands, feet)
  glove   colour = its own, alpha = 1 - green         (K0 + (1 - green) K1.a x K2 + own colour: Karate Chop)
  ice     colour = its own, alpha = blue              (... blue x picture ...: Ice Ball)
  toon    colour = green, alpha = red                 (picture x (lit or dark by red) x (1 + green): bone, shell, spikes)
  whole   the whole colour, from three constants      (a white picture: Barrage's and Magnet Bomb's bombs)"""
import struct

import megafx
from megafx import ALPHA_OPERAND, COLOUR_OPERAND
from pica import put_operand, reads

LIGHT = 2                              # the second light colour among a stage's sources
ANGLES = (0, 2, 3)                     # N.H (half way between eye and light), N.V (the eye), L.N (the light)
ANGLE_WORD = 0x1D1


def angles(model):
    """{material: with which angle red, green and blue are read}, from the command lists of a model"""
    out, p = {}, 0
    while (p := model.find(b'material', p)) >= 0:
        size = struct.unpack_from('<I', model, p + 8)[0]
        b = model[p + 16:p + 16 + size]
        p += 16
        if len(b) < 16 or not 0 < b[4] < 60:
            continue
        name = b[5:5 + b[4]].decode('latin1')
        for o in range(0x40, len(b) - 8, 4):
            head = struct.unpack_from('<I', b, o + 4)[0]
            reg, more = head & 0xffff, head >> 20 & 0xff
            within = reg == ANGLE_WORD or head >> 31 and 0x1c0 <= reg <= ANGLE_WORD <= reg + more
            if not head >> 16 & 15 or more >= 16 or not within:
                continue
            word = struct.unpack_from('<I', b, o if reg == ANGLE_WORD else o + 4 + 4 * (ANGLE_WORD - reg))[0]
            out[name] = tuple(word >> s & 7 for s in (24, 20, 16))
    return out


def tables(model):
    """red, green, blue as 3 x 256 bytes (0 to 127 for 0 to 1, 128 to 255 for -1 to 0); green and blue that are not there are red's, red is one"""
    found = megafx.lighting_luts(model)
    red = found.get(megafx.LUT_RR) or [1.] * 256
    return b''.join(bytes(max(0, min(255, int(round(x * 255)))) for x in found.get(k) or red) for k in (megafx.LUT_RR, megafx.LUT_RG, megafx.LUT_RB))


def uses(regs):
    """what the stages read of the light, for their colours and for their alphas: [(stage, operand, channel, 1 - it)]"""
    colour, alpha = [], []
    for s in range(6):
        for a, i, code in reads(regs, s, LIGHT):
            (alpha if a else colour).append((s, i, *(ALPHA_OPERAND if a else COLOUR_OPERAND).get(code, ('a' if a else 'rgb', 0))))
    return colour, alpha


def plan(regs):
    colour, alpha = uses(regs)
    if not colour and not alpha:
        return None
    of_colour, of_alpha = ({u[2:] for u in side} for side in (colour, alpha))
    if (4, 0, 'b', 1) in colour:
        return 'whole'
    if of_alpha == {('g', 1)}:
        return 'glove'
    if ('a', 1) in of_alpha and of_colour == {('b', 0)}:
        return 'ice'
    if of_colour == {('b', 0)} and of_alpha == {('r', 0)}:
        return 'hand'
    if of_colour <= {('g', 0)} and of_alpha <= {('r', 0), ('g', 0)}:
        return 'toon'
    raise ValueError('the light is read in a way not known: %s %s' % (colour, alpha))


def registers(regs, how):
    """the registers with the vertex colour and alpha where the light stood
    -> registers, whether the converter shall read them in its own 'toon' way"""
    if how in (None, 'whole', 'toon'):
        return regs, how == 'toon'
    out = dict(regs)
    colour, alpha = uses(regs)
    if how == 'ice':
        for s, i, _, _ in colour:
            put_operand(out, s, 0, i, 0, 2)          # (the vertex alpha as a colour)
    else:
        for s, i, _, _ in alpha:
            put_operand(out, s, 1, i, 0, 0)          # (the colour's own use of it counts as one: the product stands in the vertex colour)
    return out, False
