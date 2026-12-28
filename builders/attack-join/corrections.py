"""Corrections of single moves in the pack. Each one has its reason; all but Glaciate's change numbers in place.

The section of places (DMPL): a key has sets of effects; a set has places (first and last tick, kind, joint, whose, point, offset, ...) and
sizes (first and last tick, three factors, ...). Kind 5 is a point of a Pokemon (whose 0: the user, 1: the target), kind 8 stands before
the camera."""
import math
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parent / 'attack-bake'), str(HERE.parent / 'attack-models')]
import dmxk
from section import EVENT, Sec, load_section, put, text, write_section
from tools.common import require

KEY, SET, PLACE, SIZE = 0x30, 0x50, 0x1C, 0x14
SHIFT, TURN = 0x174, 0x18C                      # where an emitter stands in its set and how it is turned, in its record
CAMERA, GROUND, MIDDLE = 8, 32, 15              # kind of a place; points of a body
STAGE, PLATE, STAND = 191, 333, 126             # commands of the scripts: stage away (0) or back (1), a colour over it, where a model stands

# What crosses the way to the target by its own speed, let go by a set that stays at the user: sand, gas, snow, winds, scales. In the source
# the two stand 440 cm apart, here much further, so it ended half way. The mark tells the game to spread the set's places over the present way
# from this tick on. 196 and 524 show the user alone at first.
CROSSING = {
    ('move-28', 'ew028_at_fast_sand'): 1, ('move-28', 'ew028_bullet01'): 1, ('move-139', 'ew139_at_smoke'): 1,
    ('move-196', 'ew196_at_start'): 60, ('move-405', 'ew405_bullet01'): 1, ('move-410', 'ew410_distLine'): 1,
    ('move-524', 'ew524_at_start'): 55, ('move-584', 'ew584_at_start'): 1, ('move-799', 'ew799_at_scale'): 1,
}
# Place 2 of a script is the target's own, not the middle of the field. These stood half a way (250 cm) behind it. True: it goes through the
# whole field, so it is still measured by the length of the way; the others count by the target's size.
AT_TARGET = {
    ('move-314', 'ew314_df_hit'): False, ('move-404', 'ew404_bg01'): False, ('move-616', 'ew616_crack'): False,
    ('move-784', 'ew784_wind'): False, ('move-807', 'ew807_df_fire_under'): True,
}
HALF_WAY = 250.
# Made for the body of the only Pokemon that has the move (3.2 m high): on others the ribbons round it left the picture. They get the size
# for a body of 1.8 m.
ROUND_A_GIANT = {('move-888', 'ew0888_charge'): 180 / 320, ('move-20888', 'ew0888_charge'): 180 / 320}
# Glaciate brings a landscape of its own, which our smaller arenas would stand in: they are away while it is whole. The ice in front of it
# shows what stood there before, so the stage runs into the landscape's colour while that appears.
GLACIATE = [
    (83, 92, PLATE, 0, 0, 0, 7, 0, 0, .69, .80, .93, 1., 0.),
    (92, 92, STAGE, 0, 0, 0, 7, 0, 1, 0., 0., 0., 0., 0.),
    (223, 223, STAGE, 0, 0, 0, 7, 1, 1, 0., 0., 0., 0., 0.),
]


def steam(pack):
    """Hydro Steam: its jet lies along +z in the pack, but the steam round it still stood upright over the user's mouth"""
    pack.seek(8)
    count, start = struct.unpack('>II', pack.read(8))
    pack.seek(start)
    keys = {text(name): (at, size) for name, at, size in struct.iter_unpack('>32s2I24x', pack.read(64 * count))}
    require('move-876' in keys, 'Hydro Steam is missing in the pack')
    start, size = keys['move-876']
    pack.seek(start)
    key = pack.read(size)
    part, found = dmxk.tables(key), []
    for at in range(part['sets'], part['sets'] + 64 * part['nsets'], 64):
        name, first, count = struct.unpack_from('>48s2H', key, at)
        if text(name) == 'ew0876_at_beam':
            found += [part['rec'] + part['rsz'] * record for record in range(first, first + count)]
    found = [at for at in found if text(key[at:at + 32]) == 'yuge']
    require(len(found) == 1, 'Hydro Steam has no steam in this pack')
    for field, value in ((SHIFT, (0, 0, .5)), (TURN, (math.pi / 2, 0, 0))):
        pack.seek(start + found[0] + field)
        pack.write(struct.pack('>3f', *value))


def models(section):
    """the section of move models with the rows of the stage in their order and the changes for 549 and 616"""
    whole = Sec(section)
    named = {key['name']: key for key in whole.keys}
    require({'move-549', 'move-616'} <= named.keys(), "Glaciate or Land's Wrath has no models in this pack")
    for key in whole.keys:
        rows = list(EVENT.iter_unpack(key['scr'])) + (GLACIATE if key is named['move-549'] else [])
        if any(row[2] == STAGE for row in rows):                    # within a tick the stage comes last
            rows.sort(key=lambda row: (row[0], row[1], row[2] == STAGE))
            key['scr'] = b''.join(EVENT.pack(*row) for row in rows)
    # Land's Wrath's floor and its light stand at the target, too
    stands = [row for thing in named['move-616']['objs'] for row in thing[11] if row[2] == STAND and row[7] == 2]
    require(stands, "Land's Wrath has no floor in this pack")
    for row in stands:
        row[7] = 1
    return write_section(whole)


class Places:
    """the section of places, changed in place"""
    def __init__(self, data):
        self.data = data
        require(data[:4] == b'DMPL', 'Not a section of places')
        count, start = struct.unpack_from('>II', data, 8)
        self.keys = {text(data[at:at + 32]): struct.unpack_from('>II', data, at + 32)
                     for at in range(start, start + KEY * count, KEY)}

    def sets(self, key):
        """(offset, name) of the sets of a key"""
        require(key in self.keys, f'{key} has no places in this pack')
        count, start = self.keys[key]
        return [(at, text(self.data[at:at + 48])) for at in range(start, start + SET * count, SET)]

    def rows(self, at, sizes=False):
        """offsets of the places or the sizes of a set"""
        step = SIZE if sizes else PLACE
        start = struct.unpack_from('>I', self.data, at + (0x40 if sizes else 0x3C))[0]
        return range(start, start + step * self.data[at + (0x39 if sizes else 0x38)], step)

    def named(self, wanted):
        """(offset of the set, value) for every set that `wanted` names by key and name; all have to be there"""
        found = [(at, wanted[key, name], (key, name)) for key in {k for k, _ in wanted} for at, name in self.sets(key) if (key, name) in wanted]
        missing = wanted.keys() - {who for *_, who in found}
        require(not missing, f'Sets missing in the pack: {sorted(missing)}')
        return [(at, value) for at, value, _ in found]


def places(data):
    """all changes in the section of places"""
    p = Places(data)
    floats = lambda at, count: struct.unpack_from(f'>{count}f', data, at)

    for at, tick in p.named(CROSSING):
        require(p.rows(at, True), 'A set that crosses the way has no size to carry the mark')
        for row in p.rows(at, True):
            data[row + 0x12] = tick

    for at, whole_field in p.named(AT_TARGET):
        if data[at + 0x37] == 1:                                    # an entry without particles
            continue
        for row in p.rows(at):
            require(data[row + 0x19] == 1, 'A place at the target is not measured by the way')
            struct.pack_into('>f', data, row + 16, floats(row + 16, 1)[0] - HALF_WAY)
            data[row + 0x19] = whole_field

    for at, factor in p.named(ROUND_A_GIANT):
        for row in p.rows(at, True):
            struct.pack_into('>3f', data, row + 4, *[value * factor for value in floats(row + 4, 3)])

    # Dynamax Cannon's shimmer is the only set before the camera without a distance: its sheet of glass (8 x 5 m) stood in the lens and threw
    # a second picture of the target about. At the target's distance in that shot it does what its numbers were made for.
    for at, name in p.sets('move-744'):
        for row in p.rows(at) if name.startswith('ew744_blur') else ():
            require(data[row + 4] == CAMERA and floats(row + 8, 3) == (0, 0, 0), "Dynamax Cannon's glass has a distance already")
            struct.pack_into('>f', data, row + 16, 427.)

    # Topsy-Turvy's disc and its two lights: the script's own point 32 is the middle of the body, as its camera shows; in the pack it is
    # the ground
    for at, _ in p.sets('move-576'):
        for row in p.rows(at):
            if data[row + 7] == GROUND:
                data[row + 7] = MIDDLE

    # Sets are drawn in the order of the list: Glaciate's wind before the camera comes after the landscape, which covered it
    (wind, one), (landscape, other) = p.named({('move-549', 'ew549_gamen'): 'wind', ('move-549', 'ew549_field'): 'landscape'})
    require((one, other) == ('wind', 'landscape'), "Glaciate's sets stand in another order")
    data[wind:landscape + SET] = data[wind + SET:landscape + SET] + data[wind:wind + SET]


def apply(source, out):
    """writes the pack `source` with every correction to `out`"""
    put(source, models(load_section(source)), out)
    with open(out, 'r+b') as pack:
        steam(pack)
        pack.seek(24)
        start, size = struct.unpack('>II', pack.read(8))
        pack.seek(start)
        data = bytearray(pack.read(size))
        places(data)
        pack.seek(start)
        pack.write(data)
    print('Corrections of single moves: done', flush=True)
