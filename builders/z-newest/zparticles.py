"""What Ultra Sun's own program does with the particles of an effect bank, and the first converters lowered, left out or
read from the wrong place.

Every step goes over all emitters of a bank (or of a single effect file), holds each against its own record in the
cartridge and changes it in place.  A second run changes nothing.  What stands where in an emitter of the bank is said at
each step; the places were free before.
"""
from collections import namedtuple
from functools import lru_cache
import math
import struct

import bake
import spbd
import zbank
from zbank import u16, u32

EMITTER = 0x400                       # bytes of an emitter in a bank
SLACK = 0x800                         # a short file's last record ends early: zeros behind it
PI = 3.14159274101
ANGLE = math.tau / (1 << 32)
RANDOM, MAGNET, SPIN, COLLISION, CONVERGENCE = 1, 2, 4, 8, 16
READ_BEFORE = RANDOM | SPIN | CONVERGENCE | 0x20

# The black bars of 193, 289 and 293 stand before the camera, and 287 plays as XD's own: these keep their fitted numbers.
FITTED = {20193, 20287, 20289, 20293}
WHOLE = 0x140, *range(0x1A4, 0x1BC, 4)                                  # words that are whole numbers
CHANGED = 0x50, 0x54, 0x58, 0x68, 0x6C, 0x70, *range(0x140, 0x1BC, 4)   # size, place and colours

Emitter = namedtuple('Emitter', 'row part number place at name record')


def f32(data, at, order='>'):
    return struct.unpack_from(order + 'f', data, at)[0]


class Sets:
    """The particle sets of the cartridge."""

    def __init__(self, cartridge):
        self.cartridge = cartridge

    def file(self, number):
        data = self.cartridge.effect(number)
        if data[:4] != b'SPBD':
            raise ValueError(f'Resource {number} is no set of particles')
        return data + bytes(SLACK)

    @lru_cache(None)
    def records(self, number):
        """[(name, record up to the end of the file)] of a set's emitters, in the file's order"""
        f = self.file(number)
        names = struct.unpack_from('<I', f, 0x10)[0]
        count, table = struct.unpack_from('<2I', f, 0x58)
        out = []
        for k in range(count):
            o = struct.unpack_from('<I', f, table + 8 * k)[0]
            a = names + struct.unpack_from('<I', f, o + 0x38)[0]
            out.append((f[a:f.index(b'\0', a)], f[o:]))
        return out

    @lru_cache(None)
    def made(self, number):
        """a set's emitters as the particles' own converter makes them"""
        return [bake.pack_emitter(e, (0, 0), 0) for e in spbd.read_spbd(self.file(number))['sets'][0]['emitters']]


def blocks(bank):
    """[(first row that shows it, offset)] of the effects in a bank; a single effect file has one"""
    if bank[:4] == b'MGFX':
        return [(0, 0)]
    found = {}
    for r in zbank.rows(bank):
        found.setdefault(r[4], r[0])
    return [(row, at) for at, row in sorted(found.items())]


def emitters(bank, sets):
    for row, at in blocks(bank):
        part = at + u32(bank, at + 0x34)
        if part == at:
            continue
        for k in range(u32(bank, part + 8)):
            number, first, count = struct.unpack_from('>I2H', bank, part + u32(bank, part + 12) + 64 * k)
            records = sets.records(number)
            if len(records) != count:
                raise ValueError(f'Row {row}: set {number} has {len(records)} emitters, the bank {count}')
            for j, (name, record) in enumerate(records):
                e = part + u32(bank, part + 20) + EMITTER * (first + j)
                if bytes(bank[e:e + 32]).split(b'\0')[0] != name[:31]:
                    raise ValueError(f'Row {row}: emitter {j} of set {number} is another one in the bank')
                yield Emitter(row, part, number, j, e, name, record)


def order(bank, sets):
    """The program links a new particle in at the head of its emitter's list and draws from the head, so the youngest lies
    under the older ones; where bit 10 of the emitter's flags is set it goes to the end.
      +0x1F4 u8   1: the oldest is drawn first
    An emitter without a colour combiner shows its first colour alone; both colours are the first one there."""
    for e in emitters(bank, sets):
        at = e.at
        bank[at + 0x1F4] = struct.unpack_from('<I', e.record, 4)[0] >> 10 & 1
        if u16(bank, at + 0x2E) or u32(bank, at + 0x2C8) & 15 or u32(bank, at + 0x2D0) & 15:
            continue
        for first, second, size in ((0x140, 0x141, 1), (0x142, 0x143, 1), (0x144, 0x174, 0x30), (0x1A4, 0x1B0, 12),
                                    (0x1BC, 0x1C0, 4)):
            bank[at + second:at + second + size] = bank[at + first:at + first + size]


def births(bank, sets):
    """Where and how many particles are born.
      +0x1F5 bit 0   one particle a step, whatever the rate says
      +0x1F8 f32     a circle in equal steps: each up to so many degrees off its place
                     a line: where its middle lies (0: at the emitter; -1, 1: at one of its ends)
      +0x1FC f32     how much of the set's own movement a particle takes with it
    The latitude of a ball counts only where the record says so, else it is the whole ball; and where it counts, the
    ball's arc does not: the whole round."""
    for e in emitters(bank, sets):
        at, s = e.at, e.record
        shape = bank[at + 0x23]
        if struct.unpack_from('<I', s, 0x250)[0] != shape:
            raise ValueError(f'Set {e.number}: emitter {e.place} has another shape in the bank')
        away = f32(s, 0x268 if shape == 2 else 0x280, '<') if shape in (2, 12, 13) else 0.
        struct.pack_into('>B2x2f', bank, at + 0x1F5, bool(s[0x181]), away, f32(s, 0x318, '<'))
        if 4 <= shape <= 7:
            if not s[0x182] and f32(bank, at + 0xA4) < 3.14:
                struct.pack_into('>f', bank, at + 0xA4, PI)
            if s[0x182] and shape in (4, 7) and f32(bank, at + 0x9C) < 6.283:
                struct.pack_into('>2f', bank, at + 0x98, -PI, 2 * PI)


def forces(s):
    """(which forces act on an emitter's particles, {place in the bank: bytes})

    The blocks of the forces lie one behind the other behind the record (their begin stands at +0x556), in the order
    random, magnet, spin, collision, convergence."""
    g = struct.unpack_from
    if max(s[0x17D], s[0x180], s[0x183], s[0x184], s[0x185], s[0x186]) > 1:
        raise ValueError('A switch of the particles has an unknown value')
    flags = ((not s[0x180]) << 2 | (not s[0x17D]) << 3 | s[0x184] << 12 | s[0x185] << 13 | s[0x186] << 14
             | (s[0x183] and any(g('<6f', s, 0x22C))) << 15)
    if s[0x17B] and any(g('<3f', s, 0x304)):
        flags |= 2
    new = {0x374: struct.pack('>f', f32(s, 0x504, '<'))}
    acting = 0
    magnet, collision = (0.,) * 4, (0.,) * 2
    if g('<I', s, 0)[0] == 1:
        flags |= 1
        acting, p = g('<H', s, 0x54C)[0], g('<H', s, 0x556)[0]
        if acting & ~0x1F or acting and p not in (0x560, 0x748):
            raise ValueError('Unknown forces on the particles')
        if acting & RANDOM:
            new[0x3A8] = struct.pack('>i3f', *g('<i3f', s, p))
            p += 0x10
        if acting & MAGNET:
            magnet = g('<4f', s, p)
            flags |= g('<I', s, p + 16)[0] << 4
            p += 0x18
        if acting & SPIN:
            turn, axis, outward = g('<2if', s, p)
            new[0x3B8] = struct.pack('>fif', turn * ANGLE, axis, outward)
            p += 0xC
        if acting & COLLISION:
            back, ground = g('<2H', s, p)
            flags |= back << 8 | ground << 9
            collision = g('<2f', s, p + 4)
            p += 0xC
        if acting & CONVERGENCE:
            new[0x3C4] = struct.pack('>4f', *g('<4f', s, p + 4))
            p += 0x14
        if acting and p != min(x for x in g('<3H', s, 0x558) if x):
            raise ValueError('The blocks of the forces end elsewhere')
    for at, x in zip((0x370, 0x268, 0x27C, 0x2A8), magnet):
        new[at] = struct.pack('>f', x)
    new[0x3A0] = struct.pack('>2f', *collision)
    new[0x3F8] = struct.pack('>I', flags)
    return acting, new


def pictures(s, slot):
    """(kind, number and list as the first converters wrote them, as the program reads them) of a texture slot"""
    q = 0x338 + 0x78 * slot
    many = s[q + 5]
    per, use = struct.unpack_from('<2h', s, q + 8)
    table = bytes(s[q + 12:q + 44])
    kind = (3 if many > 1 else 1 if s[q] else 0) if per == 0 else 4 if s[q + 2] else 2
    was = now = use & 255, table[:16]
    if kind == 3:
        now = many, table[:16]
    elif kind and use > 16:
        now = long_list(table, use)
    return kind, was, now


def long_list(table, use):
    """A list of more than 16 pictures: its length with 0x80, and the numbers in half bytes; all 0xFF: each is its own."""
    table = table[:use] + bytes(32 - use)
    if table[:use] == bytes(range(use)):
        return 0x80 | use, b'\xff' * 16
    if max(table) > 15 or table[:2] == b'\x0f\x0f':
        raise ValueError('A list of pictures does not fit')
    return 0x80 | use, bytes(table[2 * i] << 4 | table[2 * i + 1] for i in range(16))


def fields(bank, sets):
    """What moves a particle at every step, and which pictures it shows.
      +0x1F0 bits 1, 3   besides those there are: magnet, collision;  +0x3A8 random, +0x3B8 spin, +0x3C4 convergence
      +0x268 +0x27C +0x2A8 f32   the magnet's place;  +0x370 f32 its power
      +0x374 f32         a picture grows longer by this times twice the speed of its particle
      +0x3A0 f32[2]      the collision's height, and what a bounce leaves of the speed
      +0x3F8 u32         bit 0 the air slows its particles before gravity pulls, their way is what they covered
                         1 gravity pulls along the script's axes    2 not drawn    3 goes on while its set fades
                         4 5 6 the axes the magnet pulls along      8 the collision throws back    9 its height is the ground's
                         12 13 14 every second particle lies and turns the other way about x, y, z
                         15 its own turn and place are picked anew at every birth
    Of a texture slot (+0x240, +0x280):
      +0x03 u8           a still picked by chance: how many there are to pick from; a long list: see long_list"""
    for e in emitters(bank, sets):
        acting, new = forces(e.record)
        had = u32(bank, e.at + 0x1F0)
        if (had ^ acting) & READ_BEFORE:
            raise ValueError(f'Set {e.number}: emitter {e.place} has other forces in the bank')
        struct.pack_into('>I', bank, e.at + 0x1F0, had | acting)
        for a, data in new.items():
            bank[e.at + a:e.at + a + len(data)] = data
        for slot in (0, 1):
            q = e.at + 0x240 + 0x40 * slot
            kind, was, now = pictures(e.record, slot)
            have = bank[q + 3], bytes(bank[q + 0x2C:q + 0x3C])
            # (a list of whole pictures that are not divided shows the same one all along and was shortened to one)
            still = have[0] == 1 and bank[q] == bank[q + 1] == 1 and kind in (1, 2, 4) and now[0] < 17
            if bank[q + 2] != kind or have not in (was, now) and not still:
                raise ValueError(f'Set {e.number}: emitter {e.place} has other pictures in the bank')
            if not still:
                bank[q + 3] = now[0]
                bank[q + 0x2C:q + 0x3C] = now[1]


def alpha(bank, sets):
    """The first converters lowered the emitters' alpha by a rule of thumb and moved or coloured some by hand, before the
    player blended, coloured and timed them as the program does.  Every emitter gets the factor of its record back
    (+0x1E0), its children too (+0x3FC), and its own size, place and colours."""
    for e in emitters(bank, sets):
        if e.row not in FITTED:
            made = sets.made(e.number)[e.place]
            for w in CHANGED:
                have, own = f32(bank, e.at + w), f32(made, w)
                if bank[e.at + w:e.at + w + 4] != made[w:w + 4] and (w in WHOLE or abs(have - own) > 1e-6 * abs(own)):
                    bank[e.at + w:e.at + w + 4] = made[w:w + 4]
        factor = f32(e.record, 0x2B0, '<')
        if abs(f32(bank, e.at + 0x1E0) - factor) < 1e-6:
            continue
        struct.pack_into('>f', bank, e.at + 0x1E0, factor)
        child = u32(bank, e.at + 0x3FC)
        if child:
            struct.pack_into('>f', bank, e.part + child + 0x1E0, factor)


def ways(bank, sets):
    """An emitter that makes one particle a step (births) does not count steps: what it has travelled is added up, and for
    each unit of it there is one birth, laid along that way.
      +0x334 f32   the unit, cm;  +0x338 f32 the most that counts of one step's way"""
    for e in emitters(bank, sets):
        if not bank[e.at + 0x1F5] & 1:
            continue
        unit, most, least, still = struct.unpack_from('<4f', e.record, 0x2B4)
        if unit <= 0 or least or still:
            raise ValueError(f'Set {e.number}: emitter {e.place} travels in an unknown way')
        struct.pack_into('>2f', bank, e.at + 0x334, unit, most)
