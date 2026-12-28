"""Whole skins, own colours and the light for the models of the Z-Moves: props3ds.py with the kinds of materials that only they have.

  rock    toon where the mesh has a colour of its own: colour = that x (1 + green) / 2, alpha = red
  two     glove where red x a picture is added as well: colour = red, alpha = 1 - green; the mesh's own colour has to be black, or white
  rim     the same where the mesh has several colours: red counts as nothing (it is small wherever a surface does not face the eye)
  flat    and where the mesh needs its alpha itself: 1 - green counts as a half
  alone   one of the three tables only, as a colour or an alpha: the vertex alpha
Where the converter's stages do not show what the 3DS's six do, zstages.py makes them (zproof.py finds out)."""
import numpy as np

from megafx import CA, CC, KA
import pica
from pica import put_operand, reads
import pica_light
import props3ds
from props3ds import plain
import zproof
import zstages

VERTEX, ONE, CONSTANT = 0, 1, 14                 # (sources of a stage; the first light colour counts as one)
BLACK, WHITE, ONES = bytes(3), b'\xff'*3, b'\xff'*256
SAME = .002                                      # (of the whole range, on average)
FIFTH = KA['a'] + 4                              # (the alpha of a constant that the player has no place for)
DOUBLE, HALF = 1, 3                              # (GX's scales)
VOLCANO = 'kazan_zimen_MT'


def alpha_of(source, register=0):
    return (*(CA[x] for x in ('ZERO', 'ZERO', 'ZERO', source)), 0, 0, 0, register)


def adds_red(regs, material):
    """whether a stage adds red x a picture (red x a constant that is black is nothing)"""
    for s, i, _, _ in pica_light.uses(regs)[0]:
        base = pica.STAGE_REGS[s]
        other, constant = regs.get(base, 0) >> 4*(1 - i) & 15 if i < 2 else None, material['constants'][material['constant_of'][s]]
        if regs.get(base + 2, 0) & 15 != zstages.MULTIPLY_ADD or other != CONSTANT or max(constant[:3]) > .004:
            return True
    return False


def own_colours(gf, name):
    """what the meshes give their corners in a material"""
    pieces = [p for mesh in gf['meshes'] for p in mesh['submeshes'] if p['name'] == name and p['triangles']]
    return [c for p in pieces for c in (p['colors'] if p.get('has_color') and p['colors'] else [p['fixed'] or (1.,)*4])]


def with_red(gf, material):
    """the plan for such a one"""
    own = {plain(c) for c in own_colours(gf, material['name'])}
    colours, solid = {c[:3] for c in own}, all(c[3] == 255 for c in own)
    material['white'] = colours == {WHITE}
    if len(colours) == 1:
        if not colours <= {BLACK, WHITE}:
            raise ValueError('%s has a colour of its own beside red and 1 - green, more than a vertex carries' % material['name'])
        if solid or not material['blend_enabled']:
            return 'two'
    return 'rim' if solid else 'flat'


def by_alpha(regs):
    """a material that reads one table only -> its registers with the vertex alpha instead, the table, the channels of the mesh that its alphas
    read: they count as one from here on.  None: it cannot be done"""
    colour, alpha = pica_light.uses(regs)
    table, out, own = {use[2] for use in colour + alpha}, dict(regs), set()
    if len(table) != 1:
        return None
    for s in range(6):
        for a, i, code in reads(regs, s, VERTEX):
            if a:
                own.add('argb'[code >> 1])
                put_operand(out, s, 1, i, ONE, code & 1)
            elif code in (2, 3):
                return None
    for s, i, _, inverse in colour:
        put_operand(out, s, 0, i, VERTEX, 2 + inverse)
    for s, i, _, inverse in alpha:
        put_operand(out, s, 1, i, VERTEX, inverse)
    return out, table.pop(), own


def shows(regs, constant_of, tev, buffer):
    """whether these stages give what the 3DS's six do"""
    head = bytearray(256)
    head[9] = 3
    try:
        props3ds.put_stages(head, tev, buffer)
    except ValueError:
        return False
    if any(stage[3] == FIFTH for stage in tev.stages):
        return False
    numbers = np.random.default_rng(5)
    constants, vertex, *pictures = [numbers.uniform(0, 1, (n, 4)) for n in (6, *[zproof.COUNT]*4)]
    off = zproof.source(regs, constant_of, constants, vertex, pictures) - zproof.player(head, constants, vertex, pictures)
    return np.abs(off).mean(0).max() < SAME


class ZMoves(props3ds.Rules):
    first = 1
    plans = {**props3ds.Rules.plans, 'flat': 0, 'rock': 6}
    loose = 'whole', 'alone'

    def __init__(self, cartridge, models):
        self.models = {row: [props3ds.described(cartridge, *key) for key in keys] for row, keys in models.items()}

    def parts(self, cartridge, row, script):
        return self.models[row]

    def plan(self, model, material, regs, gf):
        try:
            how = pica_light.plan(regs)
            if how is None:
                return None
        except ValueError:
            how = None
        if how == 'glove' and adds_red(regs, material):
            how = with_red(gf, material)
        try:
            if how:
                new, toon = self.registers(regs, how, material, {})
                self.stages(self.pictures(new, how), list(material['constant_of']), toon)
                return how
        except ValueError:
            pass
        return 'alone' if by_alpha(regs) else None

    def registers(self, regs, how, material, made):
        out, (colour, alpha) = dict(regs), pica_light.uses(regs)
        if how == 'two':
            for s in range(6):
                for a, i, code in reads(regs, s, VERTEX):       # (nothing, or one: the first light colour, or one minus it)
                    one = material['white'] or code in ((0, 1) if a else (2, 3))
                    put_operand(out, s, a, i, ONE, code & 1 if one else 1 - (code & 1))
            for s, i, _, inverse in colour:
                put_operand(out, s, 0, i, VERTEX, inverse)
            for s, i, _, inverse in alpha:
                put_operand(out, s, 1, i, VERTEX, 1 - inverse)
        elif how in ('rim', 'flat'):
            for s, i, _, inverse in colour:
                put_operand(out, s, 0, i, ONE, 1 - inverse)
            for s, i, _, _ in alpha:
                put_operand(out, s, 1, i, VERTEX if how == 'rim' else ONE, 0)
        elif how == 'alone':
            out, made['table'], made['alphas'] = by_alpha(regs)
            made['solid'] = not material['blend_enabled']
        else:
            return super().registers(regs, how, material, made)
        return out, False

    def pictures(self, regs, how):
        try:
            return super().pictures(regs, how)
        except ValueError:                       # (all places are taken: a picture's green stays as the converter reads it)
            if how != 'alone':
                raise
            return regs

    def stages(self, regs, constant_of, toon):
        tev, buffer = super().stages(regs, constant_of, toon)
        if toon or shows(regs, constant_of, tev, buffer):
            return tev, buffer
        try:
            exact = zstages.made(regs, constant_of)
        except ValueError:
            return tev, buffer
        return exact if shows(regs, constant_of, *exact) else (tev, buffer)

    def finish(self, model, materials, meshes):
        for i, q in enumerate(materials):
            change = dict(toon=rock, rim=rim, flat=flat, two=two, alone=alone).get(q['how'])
            if change:
                change(q, [m['colours'] for m in meshes if m['mat'] == i])


def the_one(q, stages, what):
    if len(stages) != 1:
        raise ValueError('%s: no stage of its own for %s' % (q['name'], what))
    return stages[0]


def rock(q, colours):
    if q['own'] and any(plain(c)[:3] != WHITE for mesh in colours for c in mesh):
        zero, light, before = CC['ZERO'], CC['RASC'], CC['CPREV']
        stage = the_one(q, [x for x in q['tev'].stages if tuple(x[4]) == (zero, light, before, before, 0, 0, 0, 0)], 'the light')
        stage[4] = zero, light, before, zero, 0, 0, DOUBLE, 0
        q['how'] = 'rock'


def rim(q, colours):
    q['how'] = 'glove'


def flat(q, colours):
    tev = q['tev']
    second = [x for x in tev.stages if x[5][:4] == alpha_of('KONST')[:4] and KA['a'] <= x[3] < FIFTH and tev.konst[x[3] - KA['a']] == 1]
    stage = the_one(q, second, 'the rim')
    stage[5] = *stage[5][:6], HALF, stage[5][7]


def two(q, colours):
    own = {plain(c) for mesh in colours for c in mesh}
    if any(c[:3] != BLACK for c in own) and any(c[:3] != WHITE for c in own) or q['layer'] and any(c[3] != 255 for c in own):
        q['how'] = None
        return
    red, green = q['luts'][:256], q['luts'][256:512]
    q.update(how='toon', luts=bytes(255 - x for x in green) + red + ONES, angles=[q['angles'][1], q['angles'][0], 0])


def alone(q, colours):
    # (what does not blend uses its alpha for the test 'above nothing' only)
    seen = q['solid'] and all(any(plain(c)[3] for c in mesh[j:j + 3]) for mesh in colours for j in range(0, len(mesh), 3))
    if any(plain(c)['rgba'.index(x)] != 255 for x in q['alphas'] if not (x == 'a' and seen) for mesh in colours for c in mesh):
        q['how'] = None
        return
    k = 'rgb'.index(q['table'])
    q.update(how='hand', luts=q['luts'][256*k:256*k + 256] + q['luts'][256:512] + ONES, angles=[q['angles'][k], *q['angles'][1:]])
    if q['name'] == VOLCANO:                     # (its fifth constant stands in the bank in the alpha of the second; the buffer takes the stage's alpha)
        stages = q['tev'].stages
        the_one(q, [x for x in stages if x[3] == FIFTH], 'the fifth constant')[3] = KA['a'] + 1
        the_one(q, [x for x in stages if tuple(x[5]) == alpha_of('A2', pica.REG2)], 'the buffer')[5] = alpha_of('APREV', pica.REG2)


def lit(cartridge, data, models):
    """the bank (bytes) with all this, and what there is to say.  models: {row: [(model, motion) of its parts]}"""
    return props3ds.treat(cartridge, data, ZMoves(cartridge, models))
