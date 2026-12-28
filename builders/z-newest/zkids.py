"""Particles that give birth to others: the splashes of a raindrop, the sparks a rocket leaves behind, the smoke of a flying stone.

The cartridge keeps what they are in a block of their own behind their emitter's record; the first converters never read
it.  Each such block becomes one more record at the end of the particles' part of its effect, and the emitter's +0x3FC says
where it is, from the start of that part.  Pictures the effect does not have yet are added behind them.

As far as the player draws both alike the record has the form of an emitter's: +0x20 to +0x2F, its emitter's own size, turn
and place (+0x50 to +0x8B), colours and alpha (+0x1C8 to +0x1EF), the pivot +0x234, the picture +0x240, the registers +0x2C0
to +0x347 and, where the emitter's forces act on the children as well, their words.  Its other words are its own:
  +0x30 u32     what it takes from the one that bears it: 2 colour 0, 4 alpha, 8 size, 0x10 turn, 0x20 its way as its speed,
                0x40 it goes with the emitter, 0x800 the forces, 0x4000 its pictures begin anywhere, 0x8000 colour 1; and what
                its step does: bit 16 air, 17 gravity, 18 it turns, 19 its turning slows, 21 its way is what it covered
  +0x34 u32[4]  how many at once; steps between two births; the first after so many per cent of the parent's life; own life
  +0x44 f32     how much of the parent's way;  +0x48 speed away from it, any way;  +0x8C f32[3] speed by chance
  +0x98 f32     how far from it they begin
  +0x9C f32[3]  alpha: its own, at the end, at the start;  +0x100 u32[2] when it begins to go, until when it comes
  +0xA8 f32     share of the parent's size;  +0xAC f32[2] own size;  +0xB4 f32 its random part
  +0x108 +0x114 u32 as +0x100 for the size, +0x10C +0x118 f32[2] at the end, at the start
  +0xB8 u32     which axis of the parent's turn (1 2 3; else all);  +0xBC f32[3] own turn, +0xC8 its random part
  +0xD4 f32[3]  turn a step, +0xE0 its random part;  +0xEC f32 what is left of it
  +0xF0 f32[3]  gravity;  +0xFC f32 air
  +0x120 u8[3]  every second one turns the other way;  +0x124 u8[2] every second one's picture is mirrored
  +0x128 u32    stills to pick from;  +0x144 f32[3] colour 0;  +0x174 f32[3] colour 1
"""
import hashlib
import struct

import bake
import spbd
import zbank
from zbank import u32
from zparticles import EMITTER, emitters, f32, long_list

BLOCK = 0x560                                                   # the children's block, from the start of their emitter's record
STAGES = [base + k for base in spbd.STAGE_REGS for k in range(5)]
TILES = {1: (8, 32), 3: (4, 32), 6: (4, 64)}                    # kind of picture: width of a tile, its bytes


def up(n):
    return (n + 31) & ~31


def bears(record):
    return struct.unpack_from('<I', record)[0] == 1 and record[0x548] & 1


def combiner(regs):
    """(kind of colour, kind of alpha) as an emitter's own record gives them, from the combiner's registers"""
    colour = 0 if regs.get(0xCA, 0) & 15 == 0 else {0: 1, 1: 2, 2: 3}[regs.get(0xD2, 0) & 15]
    return colour, int(regs.get(0xCA, 0) >> 16 & 15 == 5)


def encoded(picture, w, h, red):
    """[(kind, bytes)] the picture as the GameCube keeps it, the smallest way first"""
    grey = all(picture[i] == picture[i + 1] == picture[i + 2] for i in range(0, len(picture), 4))
    opaque = all(picture[i] == 255 for i in range(3, len(picture), 4))
    out = []
    if grey and opaque and red:
        out.append((1, bake.gx_i8(picture, w, h)))
    if grey:
        out.append((3, bake.gx_ia8(picture, w, h)))
    out.append((6, bake.gx_rgba8(picture, w, h)))
    return out


def child(f, data, parent, picture):
    """The children's record.  f: their emitter's record in the cartridge, data: the whole file; parent: their emitter in the
    bank; picture(texture, alpha from red) -> its number"""
    o = len(data) - len(f)
    c, texblock, matblock = o + BLOCK, u32le(data, 0x14), u32le(data, 0x40)

    def whole(at):
        return struct.unpack_from('<i', data, c + at)[0]

    def number(at):
        return struct.unpack_from('<f', data, c + at)[0]

    def numbers(at, n):
        return struct.unpack_from(f'<{n}f', data, c + at)

    out = bytearray(EMITTER)

    def put(at, form, *values):
        struct.pack_into('>' + form, out, at, *values)

    takes, does, life = u32le(f, 0x548), u32le(data, c + 0x10), whole(8)
    regs = {r: v for r, v, _ in spbd._read_pica_commands(data, matblock + u32le(data, c + 0x1C0) + 8, (0x190 - 8) // 4)}
    colour, by_alpha = combiner(regs)
    look = dict(matc=regs, alpha_combiner=by_alpha)
    if (whole(0x34) != -1 or u32le(data, c + 0x44) not in (0, 2, 3, 8) or u32le(data, c + 0x4C) > 2 or f32(f, 0x2B0, '<') != 1
            or number(0xE8) != 1 or does & ~0x205F):
        raise ValueError('Children of an unknown kind')
    out[:32] = parent[:32]
    mode = bake.alpha_mode(look)
    put(0x20, '8B', u32le(data, c + 0x44), 4, 0 if takes & 0x40 else 1, parent[0x23], bake.blend_of(look),
        u32le(data, c + 0x4C), bake.tex_combine(regs), bake.colour_source(look))
    put(0x28, '2B', mode, 0)
    texture = spbd.read_texres(data, c + 0x50, texblock)
    put(0x2A, '2hH', picture(texture, bool(mode & 2)) if texture else -1, -1, colour)
    steps = (does & 1) << 16 | (does >> 1 & 1) << 17 | (does >> 2 & 1) << 18 | (does >> 3 & 1) << 19 | (does >> 4 & 1) << 21
    put(0x30, '4Ii2f', takes & 0xCFFE | steps, whole(0), whole(0xC), whole(4), life, number(0x14), number(0x18))
    out[0x50:0x8C] = parent[0x50:0x8C]
    put(0x8C, '4f', *numbers(0x1C, 4))
    put(0x9C, '3f', *numbers(0xEC, 3))
    goes, comes = whole(0x160), whole(0x16C)
    end, start = numbers(0x164, 2), numbers(0x170, 2)
    if not does & 0x40:                                         # its size stands still at what its birth made of it
        if (life - 1) * comes // 100:
            raise ValueError('Children that grow at first and then stand still')
        goes, comes = life, 0
    put(0xA8, '4f', number(0xF8), *numbers(0xFC, 2), number(0x104))
    put(0xB8, 'I', u32le(data, c + 0x108))
    put(0xBC, '12f', *numbers(0x10C, 12))
    put(0xEC, 'f', number(0x13C))
    put(0xF0, '4f', *numbers(0x14C, 3), number(0x1B4))
    put(0x100, '3I2fI2f', whole(0x158), whole(0x15C), goes, *end, comes, *start)
    out[0x120:0x123] = data[c + 0x140:c + 0x143]
    put(0x124, '2B', data[c + 0x1A9] == 1, data[c + 0x1AA] == 1)
    stills = struct.unpack_from('<H', data, c + 0x178)[0]
    put(0x128, 'I', max(1, stills))
    put(0x144, '3f', *numbers(0xD0, 3))
    put(0x174, '3f', *numbers(0xDC, 3))
    put(0x1C4, 'f', 1.)
    out[0x1C8:0x1F0] = parent[0x1C8:0x1F0]
    put(0x234, '2f', *numbers(0x144, 2))
    put_pictures(put, data, c, does, stills, regs, takes)
    put(0x2C0, '2I', regs.get(0x101, 0), regs.get(0x104, 0))
    put(0x2C8, '30I', *[regs.get(r, 0) for r in STAGES])
    put(0x340, '2I', regs.get(0xE0, 0), regs.get(0xFD, 0))
    put(0x3E0, 'B', bake.tex_alpha_combine(regs))
    more = 1 | (2 if f[0x17B] and does & 2 else 0)
    if takes & 0x800:                                           # what pulls and pushes its emitter's particles does so with it
        acting = u32(parent, 0x1F0) & 0x1F
        put(0x1F0, 'I', acting)
        more |= u32(parent, 0x3F8) & 0x370
        if acting:
            for at, n in ((0x268, 4), (0x27C, 4), (0x2A8, 4), (0x370, 4), (0x3A0, 0x34)):
                out[at:at + n] = parent[at:at + n]
    put(0x3F8, 'I', more)
    return bytes(out)


def put_pictures(put, data, c, does, stills, regs, takes):
    """the texture slot: a list the child runs through, or one still of several"""
    table = data[c + 0x184:c + 0x1A4]
    per, use = struct.unpack_from('<2h', data, c + 0x1A4)
    kind, count, shown = 0, 1, table[:16]
    if does & 0x2000 and use > 1:
        kind, count = 1 if per == 0 else 4 if data[c + 0x1A8] else 2, use
        if use > 16:
            count, shown = long_list(table, use)
    elif stills > 1:
        kind, count = 3, min(255, stills)
    wrap = regs.get(0x83, 0)
    put(0x240, '4BH2B', max(1, data[c + 0x17A]), max(1, data[c + 0x17B]), kind, count, max(0, per), 0, 0)
    put(0x248, '2f', *struct.unpack_from('<2f', data, c + 0x17C))
    put(0x264, '4B', bake.PICA_WRAP[wrap >> 12 & 7], bake.PICA_WRAP[wrap >> 8 & 7], takes >> 14 & 1, wrap & 6 == 0)
    put(0x26C, '16s', shown)
    put(0x280, '4B', 1, 1, 0, 1)


def u32le(data, at):
    return struct.unpack_from('<I', data, at)[0]


class Pictures:
    """The pictures of an effect's particles, and those that its children add."""

    def __init__(self, block, part):
        self.part, self.new = part, []
        self.count, at = u32(block, part + 24), part + u32(block, part + 28)
        self.table = [block[at + 16 * i:at + 16 * i + 16] for i in range(self.count)]
        self.known = {}
        for i, entry in enumerate(self.table):
            w, h, kind, _, place = struct.unpack('>HHI4sI', entry)
            tile, size = TILES[kind]
            size *= -(-w // tile) * -(-h // 4)
            self.known.setdefault((w, h, kind, digest(block[part + place:part + place + size])), i)

    def number(self, texture, red):
        w, h = texture['width'], texture['height']
        ways = encoded(bytes(spbd.decode_texture(texture)), w, h, red)
        for kind, data in ways:
            if (w, h, kind, digest(data)) in self.known:
                return self.known[w, h, kind, digest(data)]
        kind, data = ways[0]
        i = self.known[w, h, kind, digest(data)] = self.count + len(self.new)
        self.new.append((struct.pack('>HHI4x', w, h, kind), data))
        return i

    def append(self, block):
        """a new table with all pictures and the new ones behind it, at the end of the block"""
        if not self.new:
            return
        place = len(block) - self.part
        at = up(place + 16 * (self.count + len(self.new)))
        body = bytearray()
        for entry, data in self.new:
            self.table.append(entry + struct.pack('>I', at + len(body)))
            body += data + bytes(up(len(data)) - len(data))
        block += b''.join(self.table)
        block += bytes(self.part + at - len(block)) + body
        struct.pack_into('>2I', block, self.part + 24, len(self.table), place)


def digest(data):
    return hashlib.sha1(data).digest()


def with_children(block, sets):
    """an effect's block with the children of its particles; None when it has none, or has them already"""
    todo = [e for e in emitters(block, sets) if bears(e.record)]
    if not todo or any(u32(block, e.at + 0x3FC) for e in todo):
        return None
    block = bytearray(block)
    part = todo[0].part
    pictures = Pictures(block, part)
    base = len(block) - part
    children = [child(e.record, sets.file(e.number), block[e.at:e.at + EMITTER], pictures.number) for e in todo]
    for k, (e, data) in enumerate(zip(todo, children)):
        struct.pack_into('>I', block, e.at + 0x3FC, base + EMITTER * k)
        block += data
    pictures.append(block)
    block += bytes(up(len(block)) - len(block))
    struct.pack_into('>I', block, 0x38, len(block) - part)
    struct.pack_into('>I', block, 0x30, len(block))
    return bytes(block)


def add(bank, sets):
    """the bank with the children of all particles"""
    new = {}
    for r in zbank.rows(bank):
        if r[4] not in new:
            block = with_children(bank[r[4]:r[4] + r[5]], sets)
            if block:
                new[r[4]] = block
    return zbank.replaced(bank, new)
