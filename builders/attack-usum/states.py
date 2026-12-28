"""What the model reader leaves out of a material: the faces that are not drawn, the blend equation and the depth test, from its command list.

  head byte 0   + 2 the picture is taken away from what is there, + 4 no depth test
  head byte 6   the faces left out, as GX counts them, + 4: these states are in"""
import struct

import gfmodel

CULL = {0: 0, 1: 2, 2: 1, 3: 0}        # the 3DS's (2: those that look away) -> GX's
BLEND, DEPTH, FACES = 0x101, 0x107, 0x40


def command_list(data, start, end):
    """the registers of a material: its list lies behind its texture units, after four words and four names of tables"""
    found = None
    for p in range(start + 31 & ~15, end - 32, 16):
        size, priority, _, layer = struct.unpack_from('<4I', data, p)
        if 64 <= size <= end - p - 32 and size % 4 == 0 and priority < 256 and layer < 256:
            regs = {}
            try:
                for reg, value, _ in gfmodel._read_pica_commands(data, p + 32, size // 4):
                    regs.setdefault(reg, value)
            except (struct.error, IndexError):
                continue
            if BLEND in regs and DEPTH in regs:
                found = regs
    return found


def materials(model):
    """the registers of each material of a model"""
    p = 16
    while p + 16 <= len(model):
        tag, size = model[p:p + 8].split(b'\0')[0], struct.unpack_from('<I', model, p + 8)[0]
        if not tag and not size:
            return
        if tag == b'material':
            yield command_list(model, p, p + 16 + size)
        p = p + size + 31 & ~15


def put(part, model):
    """into the material heads of a part (bytearray)"""
    count, first = struct.unpack_from('>H', part, 0x24)[0], struct.unpack_from('>I', part, 0x34)[0]
    found = list(materials(model))
    if len(found) != count:
        raise ValueError('a model with %d materials, not %d' % (len(found), count))
    for head, regs in zip(range(first, first + 256 * count, 256), found):
        equation, depth = regs[BLEND] & 7, regs[DEPTH]
        if equation not in (0, 2) or equation and not part[head]:
            raise ValueError('a material that blends in a way not known')
        always = not depth & 1 or depth >> 4 & 7 == 1
        part[head] |= equation | (4 if always and part[head] else 0)
        part[head + 6] = CULL[regs.get(FACES, 0) & 3] | 4
