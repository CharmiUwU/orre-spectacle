"""The models and sets of particles of the pooled groups that a scene of the base bank lacks: converted as its own are, and put behind them."""
from pathlib import Path
import struct
import tempfile

import bake
import exposure
import megafx
import particles
import pica
import spbd

import joints
from zbank import pad, pieces_of

LAST = megafx.STAGE_REGS[5]                      # (registers of a material's last stage)
RGBA8 = 6
spbd.read_matc = particles.read_matc             # (the materials of these sets have lists of two lengths)


def four_constants(model, moves):
    """GX has four constants a material.  Where the fifth is only the last stage's alpha, which is one and never moves, that stage leaves
    the alpha alone."""
    def stages(regs, constant_of, *more):
        try:
            return pica.stages_plain(regs, constant_of, *more)
        except ValueError:
            number, (source, operand, combine) = constant_of[5], [regs.get(LAST + k, 0) for k in range(3)]
            one = all(m['constants'][number][3] == 1. and number not in moves.get(m['name'], {}) for m in model['materials'])
            if not one or combine >> 16 & 15 != 1 or source >> 16 & 255 != 0xEF or operand >> 12 & 0x77:
                raise
            return pica.stages_plain({**regs, LAST + 2: combine & ~(15 << 16)}, constant_of, *more)
    return stages


def models(cartridge, block, wanted):
    """-> the parts of these (model, motion), and the pictures the block does not have yet: [(head without its place, pixels)]"""
    count, table = struct.unpack_from('>2I', block, 16)
    _, places, _, ends = pieces_of(block)
    known, parts, pictures = {}, [], []
    for k, o in enumerate(places):
        known.setdefault((bytes(block[table + 16*k:table + 16*k + 12]), bytes(block[o:ends[ends.index(o) + 1]])), k)
    for model, motion in wanted:
        pack, own, moves = cartridge.effect(model), {}, joints.movement(cartridge, motion)
        with pica.extended(pica_to_tev=four_constants(cartridge.model(model), moves.get('constants', {}))):
            part = megafx.bake_part(megafx.model_pack(pack)[0][0][0], pack, cartridge.effect(motion) if motion else None, own, [])
        numbers = []
        for (_, wrap_s, wrap_t), (width, height, pixels) in own.items():
            picture = struct.pack('>HHIBBH', width, height, RGBA8, wrap_s, wrap_t, 0), bytes(pixels)
            if picture not in known:
                known[picture] = count + len(pictures)
                pictures.append(picture)
            numbers.append(known[picture])
        for material in part['mats']:
            material['units'] = [(numbers[k], unit) for k, unit in material['units']]
        parts.append(megafx.write_part(part, 0, 0, 0))
    return parts, pictures


def particle_file(cartridge, script, numbers):
    """the particles of a script with these sets"""
    with tempfile.TemporaryDirectory() as tmp:
        tools, raw, out = Path(tmp) / 'tools', Path(tmp) / 'work/spbd', Path(tmp) / 'sets.bin'
        tools.mkdir()
        raw.mkdir(parents=True)
        for number in numbers:
            (raw / ('%04d.bin' % number)).write_bytes(cartridge.effect(number))
        bake.HERE, bake.RESOURCES = str(tools), numbers
        bake.bake(str(out))
        return exposure.adapt(out.read_bytes(), script)[0]


def grow(block, parts, pictures, sets):
    """the block (bytearray) with these parts, pictures and this file of particles behind its own"""
    def put(data):
        at = len(pad(block))
        block.extend(data)
        return at
    if parts:
        count, table, many, heads = struct.unpack_from('>4I', block, 8)
        places = [*struct.unpack_from('>%dI' % count, block, table), *(put(p) for p in parts)]
        heads = bytes(block[heads:heads + 16*many]) + b''.join(head + struct.pack('>I', put(pixels)) for head, pixels in pictures)
        table = put(struct.pack('>%dI' % len(places), *places))
        struct.pack_into('>4I', block, 8, len(places), table, many + len(pictures), put(heads))
        struct.pack_into('>H', block, 0x42, len(places))
    if sets:
        struct.pack_into('>2I', block, 0x34, put(sets), len(sets))
    pad(block)
