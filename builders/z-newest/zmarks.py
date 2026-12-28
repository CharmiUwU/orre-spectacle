"""The joints of the Z-Moves' models that turn to the camera by themselves (facing.py), and the fire of Catastropika's crater."""
import struct

import facing
from zbank import rows, u16, u32

CRATER = 6669


def out_of_the_ground(part):
    """The fire is a closed white bowl that stands half in the ground.  On the 3DS the stage's ground, drawn after it, covers that half; here
    the stage is drawn first.  So the corners below the floor go up onto it (the joints of the fire never tilt or sink)."""
    table = u32(part, 0x38)
    for batch in range(table, table + 16*u16(part, 0x26), 16):
        material, _, corners, offset, _ = struct.unpack_from('>HHIII', part, batch)
        if material == 0:
            for height in range(offset + 4, offset + 4 + facing.CORNER*corners, facing.CORNER):
                if struct.unpack_from('>f', part, height)[0] < 0:
                    struct.pack_into('>f', part, height, 0.)


def on_skins(part):
    """the joints that corners of whole skins hang on"""
    table, found = u32(part, 0x38), set()
    for batch in range(table, table + 16*u16(part, 0x26), 16):
        _, _, corners, _, skin = struct.unpack_from('>HHIII', part, batch)
        for at in range(skin, skin + 16*corners if skin else skin, 16):
            found |= {joint for joint, share in zip(part[at + 8:at + 12], part[at + 12:at + 16]) if share}
    return found


def marked(cartridge, bank, models):
    """in place.  models: {row: [(model, motion) of its first parts]}; what comes after these stays as it is"""
    done = set()
    for r in rows(bank):
        if not r[0] or r[4] in done:
            continue
        done.add(r[4])
        block = memoryview(bank)[r[4]:r[4] + r[5]]
        for k, (model, motion) in enumerate(models[r[0]]):
            part = block[u32(block, u32(block, 12) + 4*k):]
            if model == CRATER:
                out_of_the_ground(part)
            joints = facing.turning(cartridge, model, motion)
            if joints:
                skins = on_skins(part)
                facing.mark(part, [j for j in joints if j[0] not in skins])
