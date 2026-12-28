"""Reads and writes the table (MVFX) and the sound file (DMFX) of the moves."""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.common import clone, require

# number, flags (1 several targets, 2 on itself, 4 one timeline), key, ticks, hit, user's motion: tick, kind (1 physical, 2 special, 3 status),
# game (1 Sword, 3 Ultra Sun, 4 Scarlet, 5 Z-A, 7 our own), target's motion: tick, is it damage, 0
ROW = struct.Struct('>HH16shhhBBhBB')
SWORD = 1
HIDE = struct.Struct('>HhBBH')              # number, tick, who (0 user, 1 target), shown, 0
SOUND = struct.Struct('>24sBBHIIIHHI')      # key, side, channels, ticks, rate, offset, samples, tick of a cry, its level, 0
HEADER = struct.Struct('>4sIIII')           # name, version, sounds, offset of their list, 0
RATE = 32000
NO_CRY = 0xFFFF


def text(raw):
    return raw.split(b'\0', 1)[0].decode('ascii')


def read_table(path):
    """(rows, steps of hiding) of a table"""
    raw = Path(path).read_bytes()
    name, version, count, _ = struct.unpack_from('>4sIII', raw)
    require((name, version) == (b'MVFX', 2), f'{path} is no table of moves')
    end = 16 + ROW.size * count
    steps = struct.unpack_from('>I', raw, end)[0]
    require(len(raw) == end + 4 + HIDE.size * steps, f'{path} is cut short')
    return [ROW.unpack_from(raw, 16 + ROW.size * i) for i in range(count)], [HIDE.unpack_from(raw, end + 4 + HIDE.size * i) for i in range(steps)]


def write_table(path, rows, hides):
    Path(path).write_bytes(struct.pack('>4sIII', b'MVFX', 2, len(rows), 0) + b''.join(ROW.pack(*r) for r in rows) +
                           struct.pack('>I', len(hides)) + b''.join(HIDE.pack(*h) for h in hides))


def read_list(stream):
    """(the packed rows of a sound file, offset of the list)"""
    stream.seek(0)
    name, version, count, start, _ = HEADER.unpack(stream.read(HEADER.size))
    require((name, version) == (b'DMFX', 1), 'Not a sound file of the moves')
    stream.seek(start)
    raw = stream.read(SOUND.size * count)
    require(len(raw) == SOUND.size * count, 'The sound file is cut short')
    return [raw[i:i + SOUND.size] for i in range(0, len(raw), SOUND.size)], start


def read_sounds(path):
    """the list of a sound file, each row unpacked"""
    with open(path, 'rb') as stream:
        return [SOUND.unpack(row) for row in read_list(stream)[0]]


def append_sounds(source, out, sounds):
    """a copy of a sound file with more sounds behind the old ones; sounds: (key, ticks, (samples of the player's side, of the other side))

    Everything that was there stays where it is; the new list of all sounds lies at the end. Is one object given for both sides, it is stored once."""
    clone(Path(source), Path(out))
    with open(out, 'r+b') as stream:
        rows = read_list(stream)[0]
        have = {row[:24] for row in rows}
        stream.seek(0, 2)
        stream.write(bytes(-stream.tell() % 32))
        for key, ticks, sides in sounds:
            name = key.encode('ascii').ljust(24, b'\0')
            require(name not in have and len(name) == 24, f'{key} is there twice')
            have.add(name)
            for side, samples in enumerate(sides):
                if side == 0 or samples is not sides[0]:
                    offset = stream.tell()
                    stream.write(samples)
                    stream.write(bytes(-stream.tell() % 32))
                rows.append(SOUND.pack(name, side, 2, ticks, RATE, offset, len(samples) // 4, NO_CRY, 0, 0))
        require(len(rows) <= 4096, 'More sounds than the game reads')
        start = stream.tell()
        stream.write(b''.join(rows))
        stream.seek(8)
        stream.write(struct.pack('>II', len(rows), start))
