"""The sound of a blow. Sword's scripts hold none: its battle plays one of three as the HP bar begins to fall, by how effective the move is."""
from pathlib import Path
import struct

import numpy as np

from movefiles import HEADER, RATE, SOUND, read_list
import sword_mix
from tools.common import clone, require

EVENTS = {'hit-l': 'Play_Ba_sys_hit_l', 'hit-m': 'Play_Ba_sys_hit_m', 'hit-h': 'Play_Ba_sys_hit_h'}     # not very effective, normal, very effective


def render():
    """the three sounds at Sword's own level (the game makes them as loud as the moves); in a process that sword_mix.start() has prepared"""
    mixer = sword_mix.Mixer([sword_mix.ALWAYS])
    return {key: np.clip(np.rint(mixer.sound(event) * 32768), -32768, 32767).astype('<i2').tobytes() for key, event in EVENTS.items()}


def write(path, sounds):
    """a small sound file with the three, each for both sides"""
    body, rows = bytearray(), []
    for key, samples in sounds.items():
        count = len(samples) // 4
        rows += [SOUND.pack(key.encode('ascii'), side, 2, -(-count * 60 // RATE), RATE, 32 + len(body), count, 0, 0, 0) for side in (0, 1)]
        body += samples
        body += bytes(-len(body) % 32)
    Path(path).write_bytes(HEADER.pack(b'DMFX', 1, len(rows), 32 + len(body), 0) + bytes(12) + body + b''.join(rows))


def add(source, out, blows):
    """a copy of a sound file with the three in it: they lie where its list was, the list behind them"""
    clone(Path(source), Path(out))
    with open(blows, 'rb') as small, open(out, 'r+b') as stream:
        new, (old, start) = read_list(small)[0], read_list(stream)
        require(stream.seek(0, 2) == start + SOUND.size * len(old) and start % 32 == 0, 'The list of sounds is not at the end')
        require(not {row[:24] for row in new} & {row[:24] for row in old}, 'The sounds of a blow are there already')
        samples, places = bytearray(), {}
        for i, row in enumerate(new):
            offset, count = struct.unpack_from('>II', row, 32)
            if offset not in places:
                small.seek(offset)
                places[offset] = start + len(samples)
                samples += small.read(4 * count)
                samples += bytes(-len(samples) % 32)
            new[i] = row[:32] + struct.pack('>I', places[offset]) + row[36:]
        stream.seek(start)
        stream.write(bytes(samples) + b''.join(old + new))
        stream.seek(8)
        stream.write(struct.pack('>II', len(old) + len(new), start + len(samples)))
