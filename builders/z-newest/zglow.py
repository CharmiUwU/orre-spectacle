"""The Z-Power on a Pokemon: its rim light and the small flames that rise from it, laid behind the clips of a z-body file.

'ZPG1', number of rows, of Pokemon, offsets of rows, Pokemon and picture from here (all little endian), then
  a row       u32 its number in the effect bank, u16 when it is switched on, u16 when off (ticks)
  a Pokemon   u16 species, form, flames that burn at a time x 256, height (cm); u8 edge, swing (x 100), power (0: no rim light), blue, how
              wide and how high a flame is (x 100), 6 free;  the first stands for all that Ultra Sun does not have
  the picture of the flames, 1024 x 64 in GX's I8 tiles: 16 pictures
Word 5 of the file's header says where this begins; an older player passes it over."""
import struct

import numpy as np

import gfmodel
import zscript
from zbank import pad, rows

GLOW = 0x17                                      # (script command: on or off)
TABLE, MODELS, LIGHT = '/a/1/4/0', '/a/0/9/4', '/a/0/9/7'
RECORDS, POWER, FLAMES = 1, 3, 7                 # (piece of the table; entry of the light, its piece)
WIDTH, HEIGHT = 1024, 64
NO_RIM = 100                                     # (with a greater power none is drawn)
ANYONE = .4, .2, 4, .4, 1, 1                     # (edge, swing, power, blue, wide, high)


def pieces(data):
    count = struct.unpack_from('<H', data, 2)[0]
    ends = struct.unpack_from('<%dI' % (count + 1), data, 4)
    return [data[a:b] for a, b in zip(ends, ends[1:])]


def spans(rom, bank):
    """[(row, on, off)] of the Z-Moves and their openings"""
    out = []
    for move, script, ticks, *_ in rows(bank):
        if move and not 622 <= move % 10000 <= 728 or move >= 20000:
            continue
        on, found = None, []
        # (what switches it off comes before what switches it on in the same frame)
        for tick, lit, _ in sorted((2*r.first, r.i(1), r.i(0)) for r in zscript.selected(rom, script)[1] if r.command == GLOW):
            if lit and on is None:
                on = tick
            elif not lit and on is not None and tick > on:
                found.append((move, on, tick))
                on = None
        if on is not None:
            found.append((move, on, ticks))
        if len(found) > 1:
            raise ValueError('script %d switches the glow on more than once' % script)
        out += found
    return out


def pokemon(rom):
    """[(species, form, flames at a time, height, edge, swing, power, blue, wide, high)]"""
    table = pieces(rom.garc(TABLE).get_entry(0))[RECORDS]
    count, size = struct.unpack_from('<2H', table, 4)
    models, out = rom.garc(MODELS), []
    for at in range(8, 8 + size*count, size):
        species, blue, power, edge, swing, form, wide, high, rare = struct.unpack_from('<I16x4f2xH12x2fH', table, at)
        slot = rom.resolve_model_slot(species, form)
        model = gfmodel.read_gfmodel(pieces(models.get_entry(1 + 9*(slot[2] if slot[1] & 1 else slot[0])))[0])
        heights = [v[1] for mesh in model['meshes'] for piece in mesh['submeshes'] for v in piece['positions']]
        # (a flame can stand on every corner, for 16 ticks)
        out.append((species, form, len(heights)*16/rare, max(heights) - min(heights), edge, swing, 0 if power > NO_RIM else power, blue, wide, high))
    middle = sorted(p[2] for p in out)[len(out)//2]
    return [(0, 0, middle, 0, *ANYONE)] + out


def picture(raw):
    """the 3DS's 8 x 8 tiles, whose points go in a Z pattern, as GX's 8 x 4 ones"""
    k = np.arange(64)
    tiles = np.empty((HEIGHT//8, WIDTH//8, 8, 8), np.uint8)
    tiles[:, :, k >> 1 & 1 | k >> 2 & 2 | k >> 3 & 4, k & 1 | k >> 1 & 2 | k >> 2 & 4] = np.frombuffer(raw, np.uint8).reshape(HEIGHT//8, WIDTH//8, 64)
    return tiles.reshape(HEIGHT//8, WIDTH//8, 2, 4, 8).transpose(0, 2, 1, 3, 4).tobytes()


def glowing(rom, body, bank):
    """a z-body file with this behind it.  bank: the Z-Moves' effects"""
    table, creatures = spans(rom, bank), pokemon(rom)
    flames = pieces(rom.garc(LIGHT).get_entry(POWER))[FLAMES]
    if struct.unpack_from('<2H', flames, 0x68) != (WIDTH, HEIGHT):
        raise ValueError('the picture of the flames has another size')
    second = 32 + 8*len(table)
    out = bytearray(struct.pack('<4s7I', b'ZPG1', len(table), len(creatures), 32, second, second + 20*len(creatures) + 31 & ~31, 0, 0))
    out += b''.join(struct.pack('<I2H', *row) for row in table)
    for species, form, burning, height, edge, swing, power, blue, wide, high in creatures:
        parts = *(round(100*x) for x in (edge, swing)), round(power), *(round(100*x) for x in (blue, wide, high))
        out += struct.pack('<4H6B6x', species, form, min(65535, round(256*burning)), round(height), *parts)
    pad(out).extend(picture(flames[0x80:0x80 + WIDTH*HEIGHT]))
    body = pad(bytearray(body))
    struct.pack_into('<2I', body, 16, len(body) + len(out), len(body))
    return body + out
