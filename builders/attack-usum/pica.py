"""Ultra Sun's materials as GX stages: megafx.py of the Mega effects, with what the materials of the moves need besides.

  the buffer      keeps a stage's colour (register E0, bits 8 to 11) and its alpha (bits 12 to 15), each for itself; the whirlwind of Razor Wind's
                  first turn takes its shape from the alpha
  one channel     of a picture: its red by the player's way of reading red as alpha, its green or blue by a second picture that holds them
                  (Signal Beam's ball has a mask in each channel)
  as an alpha     the red, green or blue of the stage before: that one works it out in its own alpha (Magnitude's floor)
  1 - constant    the alpha of a constant cannot be taken from one in a single stage: two
  (a + b) c       the sum is cut at one before it is multiplied: two stages
  a fifth constant, where it is only an alpha at the end"""
from contextlib import contextmanager
import struct

import gfmodel
import megafx
from megafx import ALPHA_OPERAND, CA, CC, COLOUR_OPERAND, KA, KC, OPERANDS, PREV, REG0, REG1, REG2, SRC, STAGE_REGS

Z, ZA = CC['ZERO'], CA['ZERO']


class Tev(megafx.Tev):
    def konst_reg(self, constant):
        if self.konst == [0, 1, 3, 4] and constant == 5:       # (the player has four)
            return 4
        return super().konst_reg(constant)


def make_temp(tev, s, o, alpha, reg, plain=megafx.make_temp):
    source, channel, inverse = o
    colour, own = ('C0', 'A0') if reg == REG0 else ('C1', 'A1')
    if not alpha and source.startswith('t') and channel == 'r':
        stage = (CC['ONE'], Z, CC['TEXA'], Z, 0, 0, 0, reg) if inverse else (Z, Z, Z, CC['TEXA'], 0, 0, 0, reg)
        tev.stage(int(source[1]), 'rgbr', 12, 28, stage, (ZA, ZA, ZA, CA[own], 0, 0, 0, reg))
    elif alpha and source == 'k' and inverse:
        k = tev.konst_reg(tev.konst_of[s])
        keep = (Z, Z, Z, CC[colour], 0, 0, 0, reg)
        tev.stage(255, 'rgba', 12, 0, keep, (ZA, ZA, ZA, CA['KONST'], 0, 0, 0, reg))
        tev.stage(255, 'rgba', 12, KA[channel] + k, keep, (CA[own], ZA, CA['KONST'], ZA, 0, 0, 0, reg))
    else:
        plain(tev, s, o, alpha, reg)


def operand_input(op, alpha, ctx, plain=megafx.operand_input):
    source, channel, inverse = op
    if inverse or alpha or channel != 'r' or not source.startswith('t'):
        return plain(op, alpha, ctx)
    unit = int(source[1])
    if ctx['tex'] in (None, unit) and ctx['swap'] in (None, 'rgbr'):
        ctx['tex'], ctx['swap'] = unit, 'rgbr'
        return CC['TEXA']
    return None


def emit_stage(tev, s, colour, alpha, cop, aop, cscale, ascale, plain=megafx.emit_stage):
    if cop != 9 and aop != 9:
        return plain(tev, s, colour, alpha, cop, aop, cscale, ascale)
    c, a = cop == 9, aop == 9
    plain(tev, s, colour[:2] if c else colour, alpha[:2] if a else alpha, 2 if c else cop, 2 if a else aop, 1 if c else cscale, 1 if a else ascale)
    if c:
        tev.stages[-1][4] = tev.stages[-1][4][:-1] + (REG1,)
    if a:
        tev.stages[-1][5] = tev.stages[-1][5][:-1] + (REG1,)
    plain(tev, s, [('reg1', 'rgb', 0), colour[2]] if c else [('prev', 'rgb', 0)], [('reg1', 'a', 0), alpha[2]] if a else [('prev', 'a', 0)],
          int(c), int(a), cscale if c else 1, ascale if a else 1)


def skeleton(bones, plain=megafx.skeleton):
    """a bone without size hides what hangs on it until the motion gives it one: its rest pose is inverted without that size"""
    return plain([dict(b, scale=tuple(v or 1. for v in b['scale'])) for b in bones])


@contextmanager
def extended(**more):
    """inside, megafx.py's own functions find the ones above (and those given) in the place of theirs"""
    new = dict(Tev=Tev, make_temp=make_temp, operand_input=operand_input, emit_stage=emit_stage, skeleton=skeleton, **more)
    old = {name: getattr(megafx, name) for name in new}
    try:
        for name, function in new.items():
            setattr(megafx, name, function)
        yield
    finally:
        for name, function in old.items():
            setattr(megafx, name, function)


stages_plain = megafx.pica_to_tev


def stages(regs, constant_of):
    """a material's six stages, for one that reads nothing of the second light colour -> GX stages, what the buffer holds at first"""
    tev = megafx.Tev(constant_of)
    bits, first = regs.get(0xE0, 0) >> 8, ('static', regs.get(0xFD, 0))
    six, reads, reads_alpha = [], [], []
    for base in STAGE_REGS:
        source, operand, combine, _, scale = (regs.get(base + k, 0) for k in range(5))
        cop, aop = combine & 15, combine >> 16 & 15
        colour = [(SRC.get(source >> 4 * i & 15, 'zero'), *COLOUR_OPERAND.get(operand >> 4 * i & 15, ('rgb', 0))) for i in range(OPERANDS[cop])]
        alpha = [(SRC.get(source >> 16 + 4 * i & 15, 'zero'), *ALPHA_OPERAND.get(operand >> 12 + 4 * i & 7, ('a', 0))) for i in range(OPERANDS[aop])]
        reads.append(any(o[0] == 'buf' for o in colour + alpha))
        reads_alpha.append(any(o[0] == 'buf' for o in alpha) or any(o[:2] == ('buf', 'a') for o in colour))
        # the first light colour counts as one
        colour, alpha = ([('one', *o[1:]) if o[0] == 'lit' else o for o in side] for side in (colour, alpha))
        six.append((*megafx.simplify(cop, colour, 'rgb'), *megafx.simplify(aop, alpha, 'a'), 1 << (scale & 3), 1 << (scale >> 16 & 3)))
    buffer, waiting = first, None              # (waiting: a constant that is the result so far and does not stand in a register yet)

    def constant(number):
        k = tev.konst_reg(number)
        tev.stage(255, 'rgba', KC['rgb'] + k, KA['a'] + k, (Z, Z, Z, CC['KONST'], 0, 0, 0, PREV), (ZA, ZA, ZA, CA['KONST'], 0, 0, 0, PREV))
    for s, (cop, colour, aop, alpha, cscale, ascale) in enumerate(six):
        single = cop == 0 and aop == 0
        through = single and colour[0] == ('prev', 'rgb', 0) and alpha[0] == ('prev', 'a', 0)
        is_constant = single and colour[0] == ('k', 'rgb', 0) and alpha[0] == ('k', 'a', 0)
        if waiting is not None and not through and any(o[0] == 'prev' for o in colour + alpha):
            constant(waiting)
            waiting = None
        if is_constant:
            waiting = constant_of[s]
        elif not through:
            waiting = None
            megafx.emit_stage(tev, s, colour, alpha, cop, aop, cscale, ascale)
        # the buffer takes the results of the first four stages, for the stage after the next
        keeps = s < 4 and bits >> s & 1 and any(reads[s + 1:])
        keeps_alpha = s < 4 and bits >> 4 + s & 1 and any(reads_alpha[s + 2:])
        if not keeps and not keeps_alpha:
            continue
        if (waiting is not None or buffer[0] == 'konst') and bool(keeps) != bool(keeps_alpha) and any(reads_alpha[s + 1:]):
            raise ValueError('stage %d: the buffer is half a constant' % s)
        if waiting is not None:
            buffer = ('konst', waiting)
        else:
            tev.stage(255, 'rgba', 12, 28, (Z, Z, Z, CC['CPREV' if keeps else 'C2'], 0, 0, 0, REG2),
                      (ZA, ZA, ZA, CA['APREV' if keeps_alpha else 'A2'], 0, 0, 0, REG2))
            buffer = ('stage',)
    if waiting is not None or not tev.stages:
        constant(waiting if waiting is not None else constant_of[5])
    return tev, first if buffer[0] == 'stage' else buffer


def reads(regs, s, source):
    """what stage s reads of a source -> [(1 for its alpha, number of the operand, code of the channel)]"""
    source_word, operand, combine = (regs.get(STAGE_REGS[s] + k, 0) for k in range(3))
    sides = [(0, i) for i in range(OPERANDS[combine & 15])] + [(1, i) for i in range(OPERANDS[combine >> 16 & 15])]
    return [(a, i, operand >> 12 + 4 * i & 7 if a else operand >> 4 * i & 15) for a, i in sides if source_word >> 16 * a + 4 * i & 15 == source]


def put_operand(regs, s, a, i, source, code):
    """stage s reads this instead"""
    base, o, w = STAGE_REGS[s], 16 * a + 4 * i, 12 * a + 4 * i
    regs[base] = regs.get(base, 0) & ~(15 << o) | source << o
    regs[base + 1] = regs.get(base + 1, 0) & ~((7 if a else 15) << w) | code << w


def split(regs):
    """The green or the blue of a picture alone comes from a second picture that has the one in its colour and the other in its alpha
    -> registers, [(new unit, unit, channel in the colour, channel in the alpha)]"""
    single, want = [], {}
    for s in range(6):
        for unit in range(3):
            for a, i, code in reads(regs, s, 3 + unit):
                channel, inverse = (ALPHA_OPERAND if a else COLOUR_OPERAND).get(code, ('?', 0))
                if channel in ('g', 'b'):
                    single.append((s, a, i, inverse))
                    want.setdefault((unit, a), set()).add(channel)
    if not want:
        return regs, []
    units = {unit for unit, _ in want}
    used = [(regs.get(base, 0) >> o & 15) - 3 for base in STAGE_REGS for o in (0, 4, 8, 16, 20, 24)]
    new = max(u for u in used if 0 <= u < 3) + 1
    if len(units) > 1 or new > 2 or any(len(channels) > 1 for channels in want.values()):
        raise ValueError('no room for the single channels of the pictures')
    out, unit = dict(regs), units.pop()
    for s, a, i, inverse in single:
        put_operand(out, s, a, i, 3 + new, inverse)
    return out, [(new, unit, *(min(want.get((unit, a), 'g')) for a in (0, 1)))]


def reds(regs):
    """GX has no way from a colour to an alpha: where an alpha reads the red, green or blue of the stage before, that stage works the channel out
    in its own alpha, where nobody else wants that -> registers"""
    out = dict(regs)
    wants_alpha = lambda found: any(code < 2 if a else code in (2, 3) for a, _, code in found)
    for s in range(6):
        if any(a and code > 1 for source in (0, 13) for a, _, code in reads(out, s, source)):
            raise ValueError('an alpha from the red of the vertex colour or of the buffer')
        want = [(i, code) for a, i, code in reads(out, s, 15) if a and code > 1]
        if not want:
            continue
        source, operand, combine, scale = (out.get(STAGE_REGS[s - 1] + k, 0) for k in (0, 1, 2, 4))
        kept = out.get(0xE0, 0) >> 11 + s & 1 and any(wants_alpha(reads(out, t, 13)) for t in range(s + 1, 6))
        if len({code >> 1 for _, code in want}) > 1 or wants_alpha(reads(out, s, 15)) or kept or combine & 15 in (6, 7):
            raise ValueError('stage %d has no alpha to spare' % (s - 1))
        channel = want[0][1] & 6
        # codes of a colour's operand -> of an alpha's
        as_alpha = {0: channel, 1: channel + 1, 2: 0, 3: 1, 4: 2, 5: 3, 8: 4, 9: 5, 12: 6, 13: 7}
        base = STAGE_REGS[s - 1]
        out[base] = source & 0xffff | (source & 0xfff) << 16
        out[base + 1] = operand & 0xfff | sum(as_alpha.get(operand >> 4 * i & 15, 0) << 12 + 4 * i for i in range(3))
        out[base + 2] = combine & 0xffff | (combine & 15) << 16
        out[base + 4] = scale & 3 | (scale & 3) << 16
        for i, code in want:
            put_operand(out, s, 1, i, 15, code & 1)
    return out


def read_model(data):
    """the launcher's reading of a model, and with every piece of a mesh `fixed`: the colour its command list names for all vertices, or None"""
    parse = gfmodel._parse_mesh

    def with_colours(data, start, length):
        mesh = parse(data, start, length)
        for piece, colour in zip(mesh['submeshes'], named_colours(data, start + 16 + 0x80)):
            piece['fixed'] = colour
        return mesh
    gfmodel._parse_mesh = with_colours
    try:
        return gfmodel.read_gfmodel(data)
    finally:
        gfmodel._parse_mesh = parse


def named_colours(data, at):
    """from a mesh's command lists, three for each of its pieces; the first says which attributes have one value"""
    lists = []
    for _ in range(struct.unpack_from('<I', data, at + 8)[0]):
        size = struct.unpack_from('<I', data, at)[0]
        lists.append((at + 16, size))
        at += 16 + size
    for start, size in lists[::3]:
        order, slot, words, values = [0x76543210, 0xBA98], None, [], {}
        for reg, value, _ in gfmodel._read_pica_commands(data, start, size // 4):
            if reg in (gfmodel.PICA_GPUREG_VSH_ATTR_PERM_LOW, gfmodel.PICA_GPUREG_VSH_ATTR_PERM_HIGH):
                order[reg - gfmodel.PICA_GPUREG_VSH_ATTR_PERM_LOW] = value
            elif reg == gfmodel.PICA_GPUREG_FIXEDATTRIB_INDEX:
                slot, words = value, []
            elif gfmodel.PICA_GPUREG_FIXEDATTRIB_DATA0 <= reg <= gfmodel.PICA_GPUREG_FIXEDATTRIB_DATA2:
                words.append(value)
                if len(words) == 3:
                    values[slot], words = gfmodel._unpack_fixed_vec4(*words), []
        colours = [v for k, v in values.items() if (order[0] | order[1] << 32) >> 4 * k & 15 == gfmodel.ATTR_COLOR]
        yield tuple(min(1., max(0., x / 255.)) for x in colours[-1]) if colours else None
