"""The models in the finished Pokémon packs, and the sum by which the game finds a model's row in the table of shut eyes."""
import mmap
import struct

import hsd_read
import measure


def looks(path):
    """[(part, species row, form, place of the model, place of the shiny one)] in the pack's order; a place is (offset, size)"""
    def padded(at):
        return at + 3 & ~3
    found = []
    with open(path, 'rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as pack:
        def word(at):
            return struct.unpack_from('>I', pack, at)[0]
        part = 16
        for _ in range(word(8)):
            tag, size = pack[part:part + 4], word(part + 4)
            if tag in (b'SPEC', b'LOOK', b'FORM'):
                at = part + 12
                for _ in range(word(part + 8)):
                    species, second = struct.unpack_from('>2H', pack, at)
                    if tag == b'SPEC':
                        letters = struct.unpack_from('>H', pack, at + 4)[0]
                        at, blobs, form = padded(at + 8 + 0x11C + letters * 2), 6, 0
                    else:
                        at, blobs, form = at + 4, 2, second
                    places = []
                    for _ in range(blobs):
                        places.append((at + 4, word(at)))
                        at = padded(at + 4 + word(at))
                    found.append((tag.decode(), species, form, *places[:2]))
            part = padded(part + 8 + size)
    return found


def blob(path, place):
    with open(path, 'rb') as stream:
        stream.seek(place[0])
        return stream.read(place[1])


def reader(data):
    """a reader that knows the joints of a model file"""
    r = hsd_read.Reader(measure.split(data)[0])
    model_set = r.u32(r.u32(r.arc.public['scene_data']))
    r.read_joints(r.u32(model_set), -1)
    return r


def key(r):
    """FNV-1a (64 bits) over every joint in tree order: its nine words (turn, size, place), then for each of its display objects
    the length of each of its lists and one fixed word; each word as its value, low byte first"""
    words = []
    for joint in r.joint_off:
        words += struct.unpack_from('>9I', r.d, joint + 0x14)
        if r.u32(joint + 4) & (hsd_read.JOBJ_PTCL | hsd_read.JOBJ_SPLINE):
            continue
        display = r.u32(joint + 0x10)
        while display:
            lists = r.u32(display + 12)
            while lists:
                words.append(r.u16(lists + 14))
                lists = r.u32(lists + 4)
            words.append(0xD0B1EC70)
            display = r.u32(display + 4)
    total = 0xCBF29CE484222325
    for byte in struct.pack(f'<{len(words)}I', *words):
        total = (total ^ byte) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return total
