"""What a material shows with random pictures, worked out as the 3DS does it and as the player does it with the stages it got: is it the same?"""
import numpy as np

from megafx import ALPHA_OPERAND, COLOUR_OPERAND, SRC, STAGE_REGS

COUNT = 400                                      # (random points)
CHANNELS = dict(rgb=slice(0, 3), r=slice(0, 1), g=slice(1, 2), b=slice(2, 3), a=slice(3, 4))
BIAS, SCALE = (0., .5, -.5, 0.), (1., 2., 4., .5)


def combined(op, a, b, c):
    """a combiner of the 3DS before its scale"""
    return {1: lambda: a*b, 2: lambda: a + b, 3: lambda: a + b - .5, 4: lambda: a*c + b*(1 - c), 5: lambda: a - b,
            8: lambda: a*b + c, 9: lambda: np.minimum(a + b, 1)*c}.get(op, lambda: a)()


def source(regs, constant_of, constants, vertex, pictures):
    """the result of the 3DS's six stages (points x 4).  constants: 6 x 4;  vertex: what the mesh gives, points x 4;  pictures: three of these.
    The light counts as one"""
    points, taken = len(vertex), regs.get(0xE0, 0) >> 8 & 255
    first = np.array([regs.get(0xFD, 0) >> 8*i & 255 for i in range(4)])/255.
    result, buffer = np.zeros((points, 4)), np.tile(first, (points, 1))
    coming = buffer.copy()
    for s, base in enumerate(STAGE_REGS):
        sources, operands, combine, _, scale = (regs.get(base + k, 0) for k in range(5))
        have = dict(vtx=vertex, lit=np.ones((points, 4)), lit2=np.ones((points, 4)), t0=pictures[0], t1=pictures[1], t2=pictures[2], buf=buffer,
                    k=np.tile(constants[constant_of[s]], (points, 1)), prev=result)
        halves = []
        for alpha in (0, 1):
            op, read = combine >> 16*alpha & 15, []
            for i in range(3):
                code = operands >> 12*alpha + 4*i & (7 if alpha else 15)
                channel, inverse = (ALPHA_OPERAND if alpha else COLOUR_OPERAND).get(code, ('a' if alpha else 'rgb', 0))
                x = have.get(SRC.get(sources >> 16*alpha + 4*i & 15), np.zeros((points, 4)))[:, CHANNELS[channel]]
                read.append(1 - x if inverse else x)
            half = (combined(op, *read)*(1 << (scale >> 16*alpha & 3))).clip(0, 1)
            halves.append(np.broadcast_to(half, (points, 1 if alpha else 3)))
        result, buffer = np.concatenate(halves, 1), coming.copy()
        if s < 4:
            for alpha, channel in enumerate(('rgb', 'a')):
                if taken >> 4*alpha + s & 1:
                    coming[:, CHANNELS[channel]] = result[:, CHANNELS[channel]]
    return result


def player(head, constants, vertex, pictures):
    """the result of the GX stages in a material's head (megafx.write_material says how it is laid out)"""
    points = len(vertex)
    registers = [np.zeros((points, 4)) for _ in range(3)]
    registers.append(np.tile(constants[head[12]] if head[11] else np.frombuffer(bytes(head[0x10:0x14]), np.uint8)/255., (points, 1)))

    def constant(select, alpha):
        if select < 8:
            return np.full((points, 1), 1 - select/8.)
        if select < 16:
            return np.tile(constants[head[0x14 + select - 12]][:3], (points, 1))
        return np.full((points, 1), constants[head[0x14 + (select & 3)]][select - 16 >> 2])
    for at in range(0x30, 0x30 + 16*head[8], 16):
        number, swap, of_colour, of_alpha = head[at:at + 4]
        picture = np.zeros((points, 4)) if number == 255 else pictures[number]
        if swap & 3:
            picture = picture[:, [0, 1, 2, 0]]
        values = [x[:, CHANNELS[c]] for x in registers for c in ('rgb', 'a')]
        values += [x[:, CHANNELS[c]] for x in (picture, vertex) for c in ('rgb', 'a')]
        values += [np.full((points, 1), 1.), np.full((points, 1), .5), constant(of_colour, 0), np.zeros((points, 1))]
        alphas = [*values[1:12:2], constant(of_alpha, 1), values[15]]
        made = []
        for have, q, width in ((values, head[at + 4:at + 9], 3), (alphas, head[at + 9:at + 14], 1)):
            a, b, c, d = (have[i] for i in q[:4])
            mixed = (1 - c)*a.clip(0, 1) + c*b.clip(0, 1)
            x = ((d - mixed if q[4] & 1 else d + mixed) + BIAS[q[4] >> 1 & 3])*SCALE[q[4] >> 3 & 3]
            made.append((q[4] >> 5 & 3, np.broadcast_to(x.clip(0, 1), (points, width))))
        registers = [x.copy() for x in registers]
        registers[made[0][0]][:, :3], registers[made[1][0]][:, 3:] = made[0][1], made[1][1]
    return registers[0]
