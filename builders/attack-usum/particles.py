"""The particle sets of a script as one MPTC block, fitted to the player."""
from math import sqrt
import struct

import numpy as np

import bake
import gfmodel
import megafx
import spbd

EMITTER = 1024       # bytes of an emitter in the block


def read_matc(d, o):
    """a material's registers; the lengths of its two lists stand before them (39 + 51 or 43 + 55 words in these files)"""
    if d[o:o + 4] != b'MATC':
        raise ValueError('no MATC at %x' % o)
    a, b = struct.unpack_from('<II', d, o + 4)
    return {reg: value for reg, value, _ in gfmodel._read_pica_commands(d, o + 12, a + b)}


spbd.read_matc = read_matc


def convert(cartridge, numbers, given, folder):
    """the sets of these numbers -> (block, {number: place in the block}, the sets whose uneven sizes their emitters took over).
    given: {number: [the sizes the script gives it]}; folder: for the converter's own files"""
    raw = folder / 'work/spbd'
    raw.mkdir(parents=True, exist_ok=True)
    (folder / 'tools').mkdir(exist_ok=True)
    for number in numbers:
        (raw / ('%04d.bin' % number)).write_bytes(cartridge.effect(number))
    bake.HERE, bake.RESOURCES = str(folder / 'tools'), numbers
    bake.bake(str(folder / 'work/sets.bin'))
    data, places = megafx.read_ptc(str(folder / 'work/sets.bin'))
    b = bytearray(data)
    single_cells(b)
    fit(b)
    even = uneven(b, given)
    ribbons(b, cartridge)
    return bytes(b), places, even


def sets(b):
    """[(number, [offset of each emitter])]"""
    count, at, _, emitters = struct.unpack_from('>4I', b, 8)
    out = []
    for k in range(count):
        number, first, n = struct.unpack_from('>I2H', b, at + 64 * k)
        out.append((number, [emitters + EMITTER * j for j in range(first, first + n)]))
    return out


def single_cells(b):
    """A picture of one cell that mirrors itself may still name a list of eight cells. Stepping through it by an odd number turns a quadrant
    outward and shows a hard square: such a picture keeps its first cell. Real sheets of pictures stay as they are."""
    for _, emitters in sets(b):
        for e in emitters:
            for t in range(2):
                if struct.unpack_from('>h', b, e + 0x2A + 2 * t)[0] < 0:
                    continue
                s = e + 0x240 + 0x40 * t
                across, down, mode, count = b[s:s + 4]
                odd = any(v & 1 for v in b[s + 0x2C:s + 0x2C + min(count, 16)])
                if across == down == 1 and mode in (1, 2, 4) and count > 1 and b[s + 0x25] == 2 and odd:
                    b[s + 3], b[s + 0x2C] = 1, 0


def fit(b):
    """sizes as the player reads them, and large glows that lie over one another held back: in the narrow 4:3 shot they would hide the Pokemon"""
    u32 = lambda o: struct.unpack_from('>I', b, o)[0]
    f32 = lambda o: struct.unpack_from('>f', b, o)[0]
    put = lambda o, v: struct.pack_into('>f', b, o, v)
    masks = []
    for _, emitters in sets(b):
        for e in emitters:
            size = [f32(e + 0x100), f32(e + 0x104)]
            q = u32(e + 0x1EC)
            for _ in range(u32(e + 0x1E8)):
                kind, _, _, count = struct.unpack_from('>4I', b, q)
                if kind in (17, 18) and count:       # (tracks 17 and 18 hold the size itself here, not a factor to it)
                    size[kind - 17] = max(abs(f32(q + 20 + 8 * x)) for x in range(count))
                    put(e + 0x100 + 4 * (kind - 17), 1.)
                q += 16 + 8 * count
            width, life = sqrt(abs(size[0] * size[1])), max(1, u32(e + 0x44))
            overlap = life * f32(e + 0x40) / max(1, u32(e + 0x38) + 1)
            blend, board = b[e + 0x24], b[e + 0x20]
            gain = 1.
            if blend == 1:
                area, density = min(1., max(0., (width - 40.) / 175.)), min(1., overlap / 7.)
                gain = (1. - area * .6) * (.87 - density * .30)
                if board == 2:
                    gain = max(.53, gain)
            elif blend == 0 and width > 100 and overlap > 2:
                gain = .83
            if gain < 1.:
                put(e + 0x1E0, f32(e + 0x1E0) * gain)
            source, operand, _ = struct.unpack_from('>3I', b, e + 0x2C8)
            if (source >> 20 & 15, operand >> 16 & 7) == (4, 2) and not b[e + 0x28] & 2 and b[e + 0x3E0] in (1, 2):
                masks.append(e)
    red_masks(b, masks)


def red_masks(b, users):
    """These emitters take the coverage from the red of their second picture, and the alpha of the first in the same stage. The player has one
    way of reading for both: the red goes into the alpha of the mask, or of a copy of it where others read its own alpha."""
    second = lambda e: struct.unpack_from('>h', b, e + 0x2C)[0]
    count, emitters = struct.unpack_from('>2I', b, 16)
    for t in sorted({second(e) for e in users}):
        pictures, at = struct.unpack_from('>2I', b, 24)
        w, h, form, ws, wt, flags, off = struct.unpack_from('>HHIBBHI', b, at + 16 * t)
        if form != 3:
            raise ValueError('a mask that is no IA8 picture')
        shared = False
        for e in range(emitters, emitters + EMITTER * count, EMITTER):
            first, other = struct.unpack_from('>2h', b, e + 0x2A)
            shared |= first == t and not b[e + 0x28] & 2 or other == t and e not in users
        if shared:
            megafx.align(b)
            copy = len(b)
            b += b[off:off + 2 * w * h]
            megafx.align(b)
            table = len(b)
            b += b[at:at + 16 * pictures] + struct.pack('>HHIBBHI', w, h, form, ws, wt, flags, copy)
            megafx.align(b)
            struct.pack_into('>2I', b, 24, pictures + 1, table)
            for e in users:
                if second(e) == t:
                    struct.pack_into('>h', b, e + 0x2C, pictures)
            off = copy
        b[off:off + 2 * w * h:2] = b[off + 1:off + 2 * w * h:2]


def uneven(b, given):
    """A set's three sizes stretch its pictures too, width by x, height by y (by z for those that lie flat). The player takes the mean of the
    three for both. Where a set keeps one proportion all the time its emitters take it over (their pictures, their own size and place), and the
    set is sized evenly, by the mean: sheets before the camera (Recover's lids, Camouflage's bars). -> those sets"""
    done = set()

    def times(o, k):
        struct.pack_into('>f', b, o, struct.unpack_from('>f', b, o)[0] * k)
    for number, emitters in sets(b):
        shape = [np.abs(x) / max(1e-9, np.abs(x).mean()) for x in given.get(number, ())]
        if not shape or max(shape[0]) <= 1.02 * min(shape[0]) or max(np.abs(x - shape[0]).max() for x in shape) > .02:
            continue
        v = shape[0]
        for e in emitters:
            times(e + 0x100, v[0])
            times(e + 0x104, v[2] if b[e + 0x20] == 2 else v[1])
            # its place is said in the set's axes; its own size in its own, turned ones: each takes what the set does along it
            (cx, cy, cz), (sx, sy, sz) = (f(struct.unpack_from('>3f', b, e + 0x5C)) for f in (np.cos, np.sin))
            turn = np.array([[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz], [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
                             [-sy, sx * cy, cx * cy]])
            own = (turn ** 2).T @ v
            for a in range(3):
                times(e + 0x68 + 4 * a, v[a])
                times(e + 0x50 + 4 * a, own[a])
        done.add(number)
    return done


def ribbons(b, cartridge):
    """Emitters that draw a ribbon (5: along the way of each particle, 6: one through all of them) have a block of their own in the source, at the
    word 55A. For the player: +3E4 how many places are kept, +3E5 its eighth word, +3E6 whether it lies along the emitter, +3E7 flags (1 a second
    one across it, 4 and 8 its fourth and third word), +3E8 opacity at the head and the end, width at the head and the end"""
    for number, emitters in sets(b):
        raw = cartridge.effect(number)
        table = struct.unpack_from('<2I', raw, 0x48 + 16)[1]
        for k, e in enumerate(emitters):
            if b[e + 0x20] not in (5, 6):
                continue
            q = struct.unpack_from('<I', raw, table + 8 * k)[0]
            q += struct.unpack_from('<H', raw, q + 0x55A)[0]
            along, across, third, fourth, count, wide, narrow, eighth, head, end = struct.unpack_from('<5I2fI2f', raw, q)
            if not (along < 3 and across < 2 and fourth < 3 and 2 <= count <= 255 and 0 <= wide <= 4 and 0 <= narrow <= 4 and eighth <= 255 and
                    0 <= head <= 1 and 0 <= end <= 1):
                raise ValueError('particle set %d: no ribbon at emitter %d' % (number, k))
            b[e + 0x3E4:e + 0x3E8] = bytes((count, eighth, along, (across == 1) | 4 * bool(fourth) | 8 * bool(third)))
            struct.pack_into('>4f', b, e + 0x3E8, head, end, wide, narrow)
