"""The combiner stages of the Z-Moves' models, exactly, wherever the bank's do not show what the 3DS's six do.

Both are worked out with the same random pictures, the meshes' own colours and the bank's own constants (zproof.py); where they differ,
zstages.py makes them anew.  Only the stages change, the list of constants and what the buffer holds at first, and the alpha of a mesh whose
material reads its red there.  Materials that read the light are zlight.py's.  Four are helped by hand:

  the Z sign of Marshadow's move      reads three channels of its picture apart: the picture is mixed for the player's stages
  a glow and the halo of a shot       fade by the mesh's own alpha too: it stands in the mesh's colour, which is black
  Eevee's stage                       had a tint of its own"""
import struct

import numpy as np

import megafx
from megafx import CA, CC, KA, KC, OPERANDS, PREV, STAGE_REGS
from pica import put_operand, reads
from props3ds import MATERIAL, VERTEX as CORNER, put_stages
from zbank import rows, u16, u32
from zlight import own_colours
import zproof
import zstages

VERTEX, PICTURES, CONSTANT, BEFORE = 0, (3, 4, 5), 14, 15        # (sources of a stage)
RGB, BLUE = 0, 12                                # (what a colour takes of one)
BY_ALPHA = 6, 7                                  # (the 3DS's blend factors)
PLAN = 0xF4                                      # (of the light: a byte of a material's head)
RIGHT, BETTER = .004, .01                        # (how far off, of the whole range)
SIGN, GLOW, HALO, TINTED = 'Zmark_MT', 'power_fairy_MT', 'bullet_aura_MT', 'bg_eevee_MT'


def colour_of(*inputs):
    return (*(CC[x] for x in inputs), 0, 0, 0, PREV)


def alpha_of(*inputs):
    return (*(CA[x] for x in inputs), 0, 0, 0, PREV)


class Material:
    """a material of the cartridge's model"""

    def __init__(self, gf, m, regs):
        self.name, self.constants, self.constant_of, self.regs = m['name'], m['constants'], list(m['constant_of']), regs
        self.colours = np.array(own_colours(gf, m['name']) or [(1.,)*4], float).clip(0, 1)
        self.fades = bool(m['blend_enabled'] and {m['blend_src'], m['blend_dst']} & {*BY_ALPHA} or m['alpha_test'])


def materials(cartridge, model):
    data, gf = cartridge.effect(model), cartridge.model(model)
    sections = megafx.model_pack(data)
    ends = sorted([o for section in sections for _, o in section] + [len(data)])
    shaders = {name: megafx.shader_regs(data[o:ends[ends.index(o) + 1]]) for name, o in sections[4]}
    return [Material(gf, m, shaders.get(m['fsh']) or {}) for m in gf['materials']]


def grey(regs):
    """A stage that reads the blue of the one before as a grey (Lunala's gate): that one is a constant times grey pictures, so it can take the
    constant's blue itself."""
    out = dict(regs)
    for s in range(1, 6):
        blue = [i for a, i, code in reads(out, s, BEFORE) if not a and code == BLUE]
        if not blue:
            continue
        sources, operands, combine = (out.get(STAGE_REGS[s - 1] + k, 0) for k in range(3))
        for i in range(OPERANDS[combine & 15]):
            source, code = sources >> 4*i & 15, operands >> 4*i & 15
            if source == CONSTANT and code == RGB:
                put_operand(out, s - 1, 0, i, CONSTANT, BLUE)
            elif source not in PICTURES or code != RGB:
                return regs
        for i in blue:
            put_operand(out, s, 0, i, BEFORE, RGB)
    return out


class Part:
    """a part of a block (a view of it)"""

    def __init__(self, block, k):
        self.block, self.part = block, block[u32(block, u32(block, 12) + 4*k):]
        self.ticks = u16(self.part, 0x20)

    def head(self, k):
        at = u32(self.part, 0x34) + MATERIAL*k
        return self.part[at:at + MATERIAL]

    def constants(self, head):
        """six colours at each tick (a view)"""
        first, step = struct.unpack_from('>2I', head, 0x18)
        return np.ndarray((self.ticks, 6, 4), np.uint8, self.part, first, (step, 4, 1))

    def corners(self, k):
        """the colours at the corners of a material's meshes (views)"""
        table = u32(self.part, 0x38)
        for batch in range(table, table + 16*u16(self.part, 0x26), 16):
            material, _, corners, offset, _ = struct.unpack_from('>HHIII', self.part, batch)
            if material == k:
                yield np.ndarray((corners, 4), np.uint8, self.part, offset + 12, (CORNER, 1))


class Test:
    """how far a head's stages are from the 3DS's, at some of the ticks"""

    def __init__(self, material, regs, constants, fades):
        self.m, self.regs, self.fades, self.grey = material, regs, fades, regs != material.regs
        ticks = len(constants)
        self.constants = constants[sorted({0, *(k*ticks//7 for k in range(1, 7)), ticks - 1})]/255.
        self.numbers = np.random.default_rng(3)

    def off(self, head, red=False):
        worst = 0.
        for constants in self.constants:
            vertex = self.m.colours[self.numbers.integers(0, len(self.m.colours), zproof.COUNT)]
            pictures = [self.numbers.uniform(0, 1, (zproof.COUNT, 4)) for _ in range(3)]
            if self.grey:
                pictures = [p[:, [0, 0, 0, 3]] for p in pictures]
            given = vertex[:, [0, 1, 2, 0]] if red else vertex
            off = zproof.source(self.m.regs, self.m.constant_of, constants, vertex, pictures) - zproof.player(head, constants, given, pictures)
            off = np.abs(off)
            worst = max(worst, off[:, :3].mean() + (off[:, 3].mean() if self.fades else 0.))
        return worst


def exact(part, k, material):
    """one material of a part"""
    head = part.head(k)
    constants = part.constants(head)
    if material.name == SIGN:
        return sign(part.block, head, constants)
    if material.name in (GLOW, HALO) and head[PLAN] == 2:
        return edge(head, part.corners(k), material.name)
    tinted = material.name == TINTED
    if tinted:
        constants[:, 1, :3] = [round(v*255) for v in material.constants[1][:3]]
    regs, fades = grey(material.regs), material.fades or bool(head[0])
    test = Test(material, regs, constants, fades)
    before = test.off(head)
    if head[PLAN] or before <= RIGHT and not tinted:
        return
    before = max(before, .5) if tinted else before
    own_alpha = any(a and code < 2 for s in range(6) for a, _, code in reads(material.regs, s, VERTEX))

    def fold(number, channel):
        values = constants[:, number, :3] if channel == 'rgb' else constants[:, number, 'rgba'.index(channel)]
        return 0 if values.max() == 0 else 1 if values.min() == 255 else None
    for red in (False,) if own_alpha else (False, True):
        new = bytearray(head)
        try:
            put_stages(new, *zstages.made(regs, material.constant_of, fold, red))
        except ValueError:
            continue
        if test.off(new, red) < min(BETTER, before/2):
            head[:] = new
            for corners in part.corners(k) if red else ():
                corners[:, 3] = corners[:, 0]
            return


def sign(block, head, constants):
    """Its colour is (red k0 + (1 - red) k1) green x k1's alpha, its alpha (1 - blue) x both alphas, and k1 never has any red: the picture carries
    red x green in its red, (1 - red) x green in green and blue, 1 - blue in its alpha."""
    if constants[:, 1, 0].any():
        raise ValueError('the second constant of the Z sign has red')
    width, height, _, _, at = struct.unpack_from('>HHIII', block, u32(block, 20) + 16*u16(head, 0x20))
    tiles = np.ndarray((width*height//16, 2, 16, 2), np.uint8, block, at)          # (alpha and red of 16 points, then green and blue)
    red, green, blue = (tiles[:, side, :, k].astype(int) for side, k in ((0, 1), (1, 0), (1, 1)))
    tiles[:, 0, :, 0], tiles[:, 0, :, 1] = 255 - blue, (red*green + 127)//255
    tiles[:, 1] = (((255 - red)*green + 127)//255)[:, :, None]
    tev = megafx.Tev(None)
    tev.konst = [0, 1]
    tev.stage(0, 'rgbr', KC['rgb'] + 1, KA['a'], colour_of('ZERO', 'TEXC', 'KONST', 'ZERO'), alpha_of(*['ZERO']*4))
    tev.stage(0, 'rgbr', KC['rgb'], KA['a'], colour_of('ZERO', 'TEXA', 'KONST', 'CPREV'), alpha_of(*['ZERO']*4))
    tev.stage(0, 'rgba', KC['a'] + 1, KA['a'], colour_of('ZERO', 'CPREV', 'KONST', 'ZERO'), alpha_of('ZERO', 'TEXA', 'KONST', 'ZERO'))
    tev.stage(255, 'rgba', KC['rgb'], KA['a'] + 1, colour_of('ZERO', 'ZERO', 'ZERO', 'CPREV'), alpha_of('ZERO', 'APREV', 'KONST', 'ZERO'))
    put_stages(head, tev, ('static', 0))


def edge(head, meshes, name):
    """Added light whose alpha is the mesh's own x (1 - green), where the vertex alpha carries 1 - green alone (plan glove).  The mesh's colour
    is black and reads as nothing: it carries the mesh's own alpha as a grey, and the stage that read it multiplies the light by it."""
    for corners in meshes:
        if corners[:, :3].any():
            raise ValueError('%s: the mesh has a colour' % name)
        corners[:, :3], corners[:, 3] = corners[:, 3:], 255
    at = 0x30 + 16*(head[8] - (2 if name == GLOW else 1))
    head[at + 4:at + 9] = bytes((*colour_of('ZERO', 'CPREV', 'RASC', 'ZERO')[:4], 0))
    head[at + 9:at + 13] = bytes(alpha_of('ZERO', 'ZERO', 'ZERO', 'APREV')[:4])


def stages(cartridge, bank, models):
    """in place.  models: {row: [(model, motion) of its first parts]}; what comes after these stays as it is"""
    done, known = set(), {}
    for r in rows(bank):
        if r[4] in done:
            continue
        done.add(r[4])
        block = memoryview(bank)[r[4]:r[4] + r[5]]
        for k, (model, _) in enumerate(models[r[0]]):
            if model not in known:
                known[model] = materials(cartridge, model)
            for i, material in enumerate(known[model]):
                exact(Part(block, k), i, material)
