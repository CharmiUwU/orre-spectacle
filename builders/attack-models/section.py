"""The section of the move models (DMMD, big-endian) in an effect pack: read it, change it, write it, put it into a pack.

    head    'DMMD', 1, models, place of their table, keys, place of their table, size of the low part, 0
    model   name, vertices, matrices a frame, frames, records, low part, GX part, its size, flags (1: only joints), joint, buffer, 0, 0
    key     name, objects and their place, screen rows and theirs, camera rows and theirs, 0, 0
    object  group, model (-1: a place without one), first and last tick, target size, 0, rows, their place, speed, first tick of the motion, 0
    row     first and last tick, command of the script, target size, ease, mode, axes, two small numbers, five values

Equal parts are written once."""
import os
import struct
import subprocess

HEAD = struct.Struct('>4s7I')
MODEL = struct.Struct('>32s12I')
KEY = struct.Struct('>32s8I')
OBJECT = struct.Struct('>hhhhBBHIfhh')
EVENT = struct.Struct('>hhH6B5f')
CAMERA = 0x28


def pad(data, size=32):
    data += bytes(-len(data) % size)


def text(field):
    return bytes(field).split(b'\0')[0].decode()


class Sec:
    """models (rows of the table), lowpart, gxpart, keys: name, objs (their rows as the 12th value), scr, cam, rest"""
    def __init__(self, data):
        self.d = data
        magic, version, self.nm, self.mo, self.nk, self.ko, self.low, _ = HEAD.unpack_from(data, 0)
        assert magic == b'DMMD' and version == 1, 'not a section of move models'
        self.models = [list(MODEL.unpack_from(data, self.mo + MODEL.size * i)) for i in range(self.nm)]
        ends = sorted({m[5] for m in self.models} | {self.low})
        self.lowpart = [data[m[5]:ends[ends.index(m[5]) + 1]] for m in self.models]
        self.gxpart = [data[m[6]:m[6] + m[7]] for m in self.models]
        self.keys = []
        for i in range(self.nk):
            row = KEY.unpack_from(data, self.ko + KEY.size * i)
            objects = []
            for j in range(row[1]):
                item = list(OBJECT.unpack_from(data, row[2] + OBJECT.size * j))
                item.append([list(EVENT.unpack_from(data, item[7] + EVENT.size * k)) for k in range(item[6])])
                objects.append(item)
            self.keys.append(dict(name=text(row[0]), rest=row[7:], objs=objects,
                                  scr=data[row[4]:row[4] + EVENT.size * row[3]], cam=data[row[6]:row[6] + CAMERA * row[5]]))

    def name(self, i):
        return text(self.models[i][0])


def load_section(path):
    """the bytes of a section, from its own file or from a pack"""
    with open(path, 'rb') as f:
        head = f.read(64)
        if head[:4] == b'DMMD':
            f.seek(0)
            return f.read()
        assert head[:4] == b'DMXK', 'not an effect pack'
        at, size = struct.unpack_from('>II', head, 0x2C)
        f.seek(at)
        return f.read(size)


def write_section(sec):
    out = bytearray(HEAD.pack(b'DMMD', 1, sec.nm, HEAD.size, sec.nk, HEAD.size + MODEL.size * sec.nm, 0, 0))
    out += bytes(MODEL.size * sec.nm)
    table = len(out)
    out += bytes(KEY.size * sec.nk)
    seen = {}

    def share(part):
        if not part:
            return len(out)
        if part not in seen:
            seen[part] = len(out)
            out.extend(part)
        return seen[part]
    for i, key in enumerate(sec.keys):
        rows = [share(b''.join(EVENT.pack(*e) for e in o[11])) for o in key['objs']]
        at = len(out)
        for o, place in zip(key['objs'], rows):
            out += OBJECT.pack(*o[:6], len(o[11]), place, *o[8:11])
        screen, camera = share(key['scr']), share(key['cam'])
        KEY.pack_into(out, table + KEY.size * i, key['name'].encode(), len(key['objs']), at, len(key['scr']) // EVENT.size, screen,
                      len(key['cam']) // CAMERA, camera, *key['rest'])
    for model, part in zip(sec.models, sec.lowpart):
        pad(out, 16)
        model[5] = share(bytes(part))
    pad(out)
    low = len(out)
    for model, part in zip(sec.models, sec.gxpart):
        pad(out)
        model[6] = share(bytes(part))
        model[7] = len(part)
    pad(out)
    struct.pack_into('>I', out, 24, low)
    for i, model in enumerate(sec.models):
        MODEL.pack_into(out, HEAD.size + MODEL.size * i, *model)
    return bytes(out)


def put(pack, section, out, start=None, changes=()):
    """A copy of a pack with this section (bytes), its head's three words with it. start: the section's place, else the old one's where that ends the file and
    behind it where not; changes: other bytes to write, (place, bytes)"""
    size = os.path.getsize(pack)
    part = str(out) + '.part'
    if os.path.exists(part):
        os.remove(part)
    subprocess.run(['cp', '-c', str(pack), part], check=True)
    os.chmod(part, 0o644)
    with open(part, 'r+b') as f:
        head = f.read(64)
        assert head[:4] == b'DMXK' and section[:4] == b'DMMD' and struct.unpack_from('>I', head, 0x28)[0] == size
        at, old = struct.unpack_from('>II', head, 0x2C)
        if start is None:
            start = at if at % 32 == 0 and 0 <= size - (at + old) < 32 else -(-size // 32) * 32
        f.truncate(min(start, size))
        f.seek(0, 2)
        f.write(bytes(start - f.tell()) + section)
        end = f.tell()
        for place, data in (*changes, (0x28, struct.pack('>III', end, start, len(section)))):
            f.seek(place)
            f.write(data)
    os.replace(part, out)
