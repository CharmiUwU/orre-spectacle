"""Goes through a bank of scenes as the player does before it draws one: every offset, count and number that it would refuse is found here, not by a
move without its effects in the game. The checks are those of host/xd_zfx.inc."""
from pathlib import Path
import struct

import numpy as np

ROWS, TICKS, ACTIONS, BLOCK = 256, 3600, 8192, 64 << 20
TILES = {1: (8, 4, 32), 3: (4, 4, 32), 6: (4, 4, 64)}      # I8, IA8, RGBA8: width, height and bytes of a tile
PLANS, MEASURED = 6, 5                                     # kinds of light; the one that needs three constants


def need(true, what):
    if not true:
        raise ValueError(what)


def inside(data, offset, count, size):
    return offset <= len(data) and count <= (len(data) - offset) // size


def u8(data, at):
    return data[at]


def u16(data, at):
    return struct.unpack_from('>H', data, at)[0]


def u32(data, at):
    return struct.unpack_from('>I', data, at)[0]


def index(data, at):
    """(number, offset of the block, its size) of a row of the index"""
    row, _, ticks, hit, block, size, camera, cameras, way, ways, action, actions, scale, scales, *tall = struct.unpack_from('>14I2f', data, at)
    need(2 <= ticks <= TICKS and hit <= ticks, 'its length')
    need(64 <= size <= BLOCK and inside(data, block, size, 1), 'its block')
    need(cameras <= TICKS + 1 and inside(data, camera, cameras, 32), 'its camera')
    need(actions <= ACTIONS and inside(data, action, actions, 16), 'its actions')
    need(ways in (0, ticks) and inside(data, way, ways, 32), 'its ways')
    need(scales in (0, ticks) and inside(data, scale, scales, 64), 'its sizes')
    need(all(0 <= x < 5000 for x in tall) and (tall[0] == 0) == (tall[1] == 0), 'its heights')
    return row, block, size


def pictures(data, offset, count):
    need(inside(data, offset, count, 16), 'the table of pictures')
    for at in range(offset, offset + 16 * count, 16):
        w, h, kind, _, texels = struct.unpack_from('>HHIII', data, at)
        need(0 < w <= 1024 and 0 < h <= 1024 and texels % 32 == 0 and kind in TILES, 'the form of a picture')
        wide, high, size = TILES[kind]
        need(inside(data, texels, (w + wide - 1) // wide * ((h + high - 1) // high), size), 'the texels of a picture')


def part(data, all_pictures):
    """a model: data begins with it and ends with the block"""
    ticks, bones, materials, batches = struct.unpack_from('>4H', data, 32)
    poses, heads, table = struct.unpack_from('>3I', data, 48)
    need(ticks and inside(data, poses, ticks * bones, 48) and inside(data, heads, materials, 256) and inside(data, table, batches, 16), 'a model')
    for at in range(table, table + 16 * batches, 16):
        material, bone, corners, offset, skin = struct.unpack_from('>HHIII', data, at)
        need(material < materials and bone & 0x3FFF < bones and corners <= 65535 and inside(data, offset, corners, 40), 'a batch')
        if not skin:
            continue
        need(skin % 4 == 0 and inside(data, skin, corners, 16), 'a skin')
        hangs = np.frombuffer(data, np.uint8, 16 * corners, skin).reshape(-1, 16)
        need(not (hangs[:, 8:12][hangs[:, 12:] > 0] >= bones).any(), 'a bone of a skin')
        head = heads + 256 * material
        light = u8(data, head + 0xF4)
        need(light <= PLANS and (not light or inside(data, u32(data, head + 0xF0), 3, 256)), 'a light')
        need(light != MEASURED or u8(data, head + 10) >= 3, 'the constants of a light')
    for head in range(heads, heads + 256 * materials, 256):
        stages, units, constants, has_buffer, buffer = struct.unpack_from('5B', data, head + 8)
        places, step = struct.unpack_from('>II', data, head + 24)
        need(units <= 3 and stages <= 13 and constants <= 4, 'the stages of a material')
        need(step >= 24 + 24 * units and inside(data, places, ticks, step), 'a material')
        need(all(u16(data, head + 32 + 4 * k) < all_pictures for k in range(units)), 'a picture of a material')
        need(all(u8(data, head + 20 + k) <= 5 for k in range(constants)) and (not has_buffer or buffer <= 5), 'a constant of a material')


def particles(data):
    """the pack of the particles: data is this alone"""
    magic, version, sets, set_table, emitters, table, count, picture_table = struct.unpack_from('>4s7I', data)
    need((magic, version) == (b'MPTC', 1) and sets <= 256, 'the head of the particles')
    need(inside(data, set_table, sets, 64) and inside(data, table, emitters, 1024), 'the particles')
    pictures(data, picture_table, count)
    for at in range(set_table, set_table + 64 * sets, 64):
        first, own = struct.unpack_from('>HH', data, at + 4)
        need(first + own <= emitters and own <= 32, 'a set of particles')
    for at in range(table, table + 1024 * emitters, 1024):
        curves(data, at)
        child = u32(data, at + 0x3FC)
        if child:
            need(child % 32 == 0 and inside(data, child, 1, 1024), 'what a particle bears')
            curves(data, child)


def curves(data, emitter):
    count, at = struct.unpack_from('>II', data, emitter + 0x1E8)
    need(count <= 64 and (not count or at), 'the curves of particles')
    for _ in range(count):
        need(inside(data, at, 1, 16) and inside(data, at + 16, u32(data, at + 12), 8), 'a curve of particles')
        at += 16 + 8 * u32(data, at + 12)


def block(data):
    magic, version, parts, table, count, picture_table, scenes, scene_table = struct.unpack_from('>4s7I', data)
    need((magic, version) == (b'MGFX', 5) and scenes and inside(data, scene_table, 1, 16) and inside(data, table, parts, 4), 'the head of its block')
    pictures(data, picture_table, count)
    scene = u32(data, scene_table + 12)
    need(scene and inside(data, scene, 1, 24), 'its scene')
    models, events, first_model, first_event = struct.unpack_from('>HHII', data, scene)
    need(inside(data, first_model, models, 32) and inside(data, first_event, events, 48), 'its lists')
    for at in range(first_model, first_model + 32 * models, 32):
        need(u16(data, at) < parts and inside(data, u32(data, at + 24), u16(data, at + 28), 24), 'the ways of a model')
    for k in range(parts):
        offset = u32(data, table + 4 * k)
        need(inside(data, offset, 1, 64), 'the place of a model')
        part(data[offset:], count)
    offset, size = struct.unpack_from('>II', data, 0x34)
    if offset:
        need(offset % 32 == 0 and size >= 32 and inside(data, offset, size, 1), 'the place of the particles')
        particles(data[offset:offset + size])
    need(models or (offset and events), 'nothing to be seen in it')


def faults(bank):
    """how many rows of a bank (a file) the player would refuse; each is printed with what is wrong"""
    data = memoryview(Path(bank).read_bytes())
    magic, version, count, start, size = struct.unpack_from('>4s4I', data)
    if (magic, version, size) != (b'ZFX1', 1, len(data)) or not 0 < count <= ROWS or start < 32 or not inside(data, start, count, 64):
        raise ValueError('%s is not a whole bank of scenes' % Path(bank).name)
    seen, bad = set(), 0
    for at in range(start, start + 64 * count, 64):
        number = u32(data, at)
        try:
            _, offset, size = index(data, at)
            need(number not in seen, 'it is there twice')
            block(data[offset:offset + size])
        except (ValueError, struct.error) as error:
            bad += 1
            print('row %d would be refused: %s' % (number, error))
        seen.add(number)
    return bad
