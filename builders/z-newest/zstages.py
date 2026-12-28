"""The six combiner stages of a 3DS material as GX stages, exactly.

megafx.py keeps the colour a stage leaves in the combiner's buffer (register E0, bits 8 to 11) but not its alpha (bits 12 to 15): a material
that reads it there gets a constant.  Here both halves are kept, each for itself, a half that nobody reads is not made, and every way GX has
for an operand is tried until the stage takes the fewest.

An operand is (source, channel, 1 for one minus it, number of the constant): sources vtx, t0 to t2, buf, k, prev, reg0, reg1, one, zero."""
from itertools import combinations, product

import megafx
from megafx import ALPHA_OPERAND, CA, CC, COLOUR_OPERAND, KA, KC, OPERANDS, PREV, REG0, REG2, SRC, STAGE_REGS

ZERO, ONE = ('zero', 'rgb', 0), ('one', 'rgb', 0)
NONE = (ZERO,)*4
CONSTANT = 'constant'                            # (instead of the number of an input)
INPUTS = dict(prev=('CPREV', 'APREV'), reg0=('C0', 'A0'), reg1=('C1', 'A1'), buf=('C2', 'A2'), vtx=('RASC', 'RASA'))
REPLACE, MODULATE, ADD, ADD_SIGNED, INTERPOLATE, SUBTRACT, MULTIPLY_ADD, ADD_MULTIPLY = 0, 1, 2, 3, 4, 5, 8, 9
PLAIN, HALF_LESS = 0, 2                          # (GX's bias: minus a half)


def nothing(o):
    return o[0] == 'zero' and not o[2] or o[0] == 'one' and o[2]


def whole(o):
    return o[0] == 'one' and not o[2] or o[0] == 'zero' and o[2]


def inverse(o):
    return *o[:2], 1 - o[2], *o[3:]


def simple(op, operands):
    """a combiner with nothing or one among its operands as the simpler one it is"""
    q = [ONE if whole(o) else ZERO if nothing(o) else o for o in operands]
    zero, one = [o == ZERO for o in q], [o == ONE for o in q]
    if op == INTERPOLATE:
        if q[0] == q[1] or one[2]:
            return simple(REPLACE, q[:1])
        if zero[2]:
            return simple(REPLACE, q[1:2])
        if zero[1]:
            return simple(MODULATE, [q[0], q[2]])
        if zero[0]:
            return simple(MODULATE, [q[1], inverse(q[2])])
    elif op == MODULATE:
        if zero[0] or zero[1]:
            return REPLACE, [ZERO]
        if one[0] or one[1]:
            return simple(REPLACE, [q[one[0]]])
    elif op == ADD:
        if zero[0] or zero[1]:
            return simple(REPLACE, [q[not zero[1]]])
        if one[0] or one[1]:
            return REPLACE, [ONE]
    elif op == SUBTRACT:
        if zero[1]:
            return simple(REPLACE, q[:1])
        if zero[0] or one[1]:
            return REPLACE, [ZERO]
        if one[0]:
            return simple(REPLACE, [inverse(q[1])])
    elif op == MULTIPLY_ADD:
        if zero[0] or zero[1]:
            return simple(REPLACE, q[2:])
        if zero[2]:
            return simple(MODULATE, q[:2])
        if one[0] or one[1]:
            return simple(ADD, [q[one[0]], q[2]])
        if one[2]:
            return REPLACE, [ONE]
    elif op == ADD_MULTIPLY:
        if zero[2]:
            return REPLACE, [ZERO]
        if one[2]:
            return simple(ADD, q[:2])
        if zero[0] or zero[1]:
            return simple(MODULATE, [q[zero[0]], q[2]])
        if one[0] or one[1]:
            return simple(REPLACE, q[2:])
    return op, q


def slots(op, q):
    """the ways GX has for a combiner, d + (1 - c) a + c b: [(a, b, c, d, its operation, its bias)].  A complement goes where it costs nothing"""
    ways = []
    both = [q[:2], q[1::-1]]
    if op == REPLACE:
        ways = [(ZERO, ZERO, ZERO, q[0], 0, 0), (ONE, ZERO, inverse(q[0]), ZERO, 0, 0)]
    elif op == MODULATE:
        ways = [way for x, y in both for way in ((ZERO, x, y, ZERO, 0, 0), (x, ZERO, inverse(y), ZERO, 0, 0))]
    elif op in (ADD, ADD_SIGNED):
        bias = HALF_LESS if op == ADD_SIGNED else PLAIN
        ways = [way for x, y in both for way in ((x, ZERO, ZERO, y, 0, bias), (ONE, ZERO, inverse(x), y, 0, bias))]
    elif op == INTERPOLATE:
        ways = [(q[1], q[0], q[2], ZERO, 0, 0), (q[0], q[1], inverse(q[2]), ZERO, 0, 0)]
    elif op == SUBTRACT:
        ways = [(q[1], ZERO, ZERO, q[0], 1, 0), (ONE, ZERO, inverse(q[1]), q[0], 1, 0)]
    elif op == MULTIPLY_ADD:
        ways = [way for x, y in both for way in ((ZERO, x, y, q[2], 0, 0), (x, ZERO, inverse(y), q[2], 0, 0))]
    return [way for way in ways if not any(o[2] for o in way[:4] if o[0] not in ('zero', 'one'))]


def takes(o, alpha):
    """what an operand takes of a stage: (number of the input, picture, whether its red is the alpha, constant), or None: GX cannot read it"""
    source, channel = o[:2]
    if source == 'zero':
        return (CA if alpha else CC)['ZERO'], None, None, None
    if source == 'one':
        return (CONSTANT, None, None, ONE) if alpha else (CC['ONE'], None, None, None)
    if source == 'k':
        return CONSTANT, None, None, (channel, o[3])
    if source in ('t0', 't1', 't2'):
        if channel == 'rgb':
            return None if alpha else (CC['TEXC'], int(source[1]), None, None)
        return ((CA if alpha else CC)['TEXA'], int(source[1]), int(channel == 'r'), None) if channel in ('a', 'r') else None
    if source not in INPUTS or channel not in (('a',) if alpha else ('rgb', 'a')):
        return None
    return (CA if alpha else CC)[INPUTS[source][channel == 'a']], None, None, None


def fit(colour, alpha):
    """the inputs of one stage with these operands in its slots a to d: (picture, red as its alpha, constants of colour and alpha, inputs of both),
    or None: they do not go into one"""
    chosen, inputs = [None]*4, ([], [])
    for side, operands in enumerate((colour, alpha)):
        for o in operands:
            taken = takes(o, side)
            if taken is None:
                return None
            number, picture, red, constant = taken
            for k, x in ((0, picture), (1, red), (2 + side, constant)):
                if x is not None:
                    if chosen[k] not in (None, x):
                        return None
                    chosen[k] = x
            inputs[side].append((CA if side else CC)['KONST'] if number == CONSTANT else number)
    return *chosen, *inputs


def own(register, alpha):
    return register, 'a' if alpha else 'rgb', 0


def ways(half, alpha):
    """the ways to make one half of a stage: [(its slots, what has to stand in the first and second register before)]"""
    if half is None:
        return [((*NONE, 0, 0), ())]
    op, q = half
    first, second = own('reg0', alpha), own('reg1', alpha)
    if op == ADD_MULTIPLY:                       # (the sum is cut at one before it is multiplied: into a register first)
        total = 'sum', '', 0, *q[:2]
        return [(s, (total,)) for s in slots(MODULATE, [first, q[2]])] + [(s, (total, q[2])) for s in slots(MODULATE, [first, second])]
    out, real = [], [i for i, o in enumerate(q) if o[0] not in ('zero', 'one')]
    for count in range(min(2, len(real)) + 1):
        for chosen in combinations(real, count):
            there = dict(zip(chosen, (first, second)))
            out += [(s, tuple(q[i] for i in chosen)) for s in slots(op, [there.get(i, o) for i, o in enumerate(q)])]
    return out


def alone(o, alpha):
    """the slots that put an operand or a sum into a register, or None: a sum that takes two stages"""
    if o[0] == 'sum':
        return next((s[:4] for s in slots(ADD, list(o[3:])) if fit(*((NONE, s[:4]) if alpha else (s[:4], NONE)))), None)
    plain = *o[:2], 0, *o[3:]
    return (ONE, ZERO, plain, ZERO) if o[2] else (ZERO, ZERO, ZERO, plain)


def keep(register, alpha):
    return ZERO, ZERO, ZERO, own(register, alpha)


def before(colours, alphas):
    """the stages that put these operands into the registers: [(inputs, register of the colour, of the alpha)], or None"""
    stages, waiting = [], ([*enumerate(colours, REG0)], [*enumerate(alphas, REG0)])

    def one(alpha, slots_of_it, register):
        """a stage for one half; the other keeps what its first register has"""
        inputs = fit(*((keep('reg0', 0), slots_of_it) if alpha else (slots_of_it, keep('reg0', 1))))
        return inputs and (inputs, *((REG0, register) if alpha else (register, REG0)))
    if any(alone(o, alpha) is None for alpha, operands in enumerate(waiting) for _, o in operands):
        return None
    colours, alphas = waiting
    while colours or alphas:
        pair = next(((c, a) for c, a in product(colours, alphas) if fit(alone(c[1], 0), alone(a[1], 1))), None)
        if pair:
            c, a = pair
            colours.remove(c)
            alphas.remove(a)
            stages.append((fit(alone(c[1], 0), alone(a[1], 1)), c[0], a[0]))
            continue
        alpha = not colours
        register, o = waiting[alpha].pop(0)
        stage = one(alpha, alone(o, alpha), register)
        if stage is None:
            return None
        stages.append(stage)
    return stages


class Stages(megafx.Tev):
    def put(self, inputs, colour, alpha):
        """colour, alpha: (operation, bias, scale, register)"""
        picture, red, of_colour, of_alpha, c, a = inputs
        of_colour = KC['rgb'] if of_colour is None else KC[of_colour[0]] + self.konst_reg(of_colour[1])
        of_alpha = KA['a'] if of_alpha is None else 0 if of_alpha == ONE else KA[of_alpha[0]] + self.konst_reg(of_alpha[1])
        self.stage(255 if picture is None else picture, 'rgbr' if red else 'rgba', of_colour, of_alpha, (*c, *colour), (*a, *alpha))

    def add(self, colour, alpha, scales, registers):
        """one stage of the 3DS; colour, alpha: (operation, operands), or None where nobody reads that half"""
        found = []
        for (c, colours), (a, alphas) in product(ways(colour, 0), ways(alpha, 1)):
            last = fit(c[:4], a[:4])
            first = before(colours, alphas) if last else None
            if first is not None:
                found.append((first, last, c, a))
        if not found:
            raise ValueError('a stage cannot be made: %s %s' % (colour, alpha))
        first, last, c, a = min(found, key=lambda way: len(way[0]))
        for inputs, *put in first:
            self.put(inputs, (0, 0, 0, put[0]), (0, 0, 0, put[1]))
        self.put(last, (*c[4:], scales[0], registers[0]), (*a[4:], scales[1], registers[1]))


def read(regs, constant_of, fold, red):
    """the six stages: [(colour, alpha, scales)], a half as (operation, operands)"""
    def operand(s, source, code, alpha):
        source = {'lit': 'one', 't3': 'zero'}.get(SRC.get(source), SRC.get(source, 'zero'))
        channel, inverted = (ALPHA_OPERAND if alpha else COLOUR_OPERAND).get(code, ('a' if alpha else 'rgb', 0))
        if source in ('one', 'zero'):
            return source, 'rgb', inverted
        if source == 'k':
            value = fold(constant_of[s], channel)
            return ('k', channel, inverted, constant_of[s]) if value is None else ('one' if value else 'zero', 'rgb', inverted)
        return source, 'a' if red and alpha and (source, channel) == ('vtx', 'r') else channel, inverted
    stages = []
    for s, base in enumerate(STAGE_REGS):
        sources, operands, combine, _, scale = (regs.get(base + k, 0) for k in range(5))
        ops = combine & 15, combine >> 16 & 15
        if {*ops} & {6, 7}:
            raise ValueError('a dot product')
        colour = simple(ops[0], [operand(s, sources >> 4*i & 15, operands >> 4*i & 15, 0) for i in range(OPERANDS[ops[0]])])
        alpha = simple(ops[1], [operand(s, sources >> 16 + 4*i & 15, operands >> 12 + 4*i & 7, 1) for i in range(OPERANDS[ops[1]])])
        stages.append((colour, alpha, (scale & 3, scale >> 16 & 3)))
    return stages


def halves(half, source):
    """which halves of the stage before, or of the buffer, one reads"""
    return {int(o[1] == 'a') for o in half[1] if o[0] == source}


def made(regs, constant_of, fold=lambda number, channel: None, red=False):
    """-> stages, what the buffer holds at first, as pica.stages gives them.  ValueError: it cannot be made with what the player has
    fold: 0 or 1 for a constant's channel that is nothing or full all along, else None;  red: whether the alpha of the mesh's corners is
    their red"""
    stages, taken, out = read(regs, constant_of, fold, red), regs.get(0xE0, 0) >> 8 & 255, Stages(constant_of)

    def seen(t, half):
        """whose colour (0) or alpha (1) stage t finds in the buffer: it takes a stage's result for the stage after the next"""
        return max((s for s in range(min(4, t - 1)) if taken >> 4*half + s & 1), default=None)
    # which halves are read by the next stage, and which through the buffer
    direct, kept = [[False, False] for _ in stages], [[False, False] for _ in stages]
    direct[5] = [True, True]
    for t in range(5, -1, -1):
        for half in (0, 1):
            if not direct[t][half] and not kept[t][half]:
                continue
            for h in halves(stages[t][half], 'prev') if t else ():
                direct[t - 1][h] = True
            for h in halves(stages[t][half], 'buf'):
                if seen(t, h) is not None:
                    kept[seen(t, h)][h] = True
    for s, (colour, alpha, scales) in enumerate(stages):
        live = [direct[s][h] or kept[s][h] for h in (0, 1)]
        if not any(live):
            continue
        if not s:
            colour, alpha = (simple(op, [ZERO if o[0] == 'prev' else o for o in q]) for op, q in (colour, alpha))
        for h in (0, 1):
            if kept[s][h] and s < 5 and any(h in halves(stages[s + 1][k], 'buf') for k in (0, 1) if direct[s + 1][k] or kept[s + 1][k]):
                raise ValueError('stage %d reads the buffer stage %d writes' % (s + 1, s))
        through = [not live[h] or half == (REPLACE, [own('prev', h)]) and not scales[h] for h, half in enumerate((colour, alpha))]
        copies = kept[s]
        if not s or not all(through):
            # a half that only the buffer passes on goes straight into it, one that nobody reads into the first register
            registers = [REG0 if not live[h] else PREV if direct[s][h] else REG2 for h in (0, 1)]
            out.add(colour if live[0] else None, alpha if live[1] else None, [scales[h] if live[h] else 0 for h in (0, 1)], registers)
            copies = [kept[s][h] and direct[s][h] for h in (0, 1)]
        if any(copies):
            out.put(fit(*(keep('prev' if copies[h] else 'buf', h) for h in (0, 1))), (0, 0, 0, REG2), (0, 0, 0, REG2))
    out.konst = out.konst or [0]
    return out, ('static', regs.get(0xFD, 0) & 0xFFFFFFFF)
