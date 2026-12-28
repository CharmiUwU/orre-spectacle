"""Ultra Sun's battle scripts and their resources, straight from the cartridge."""
import json
from pathlib import Path

import numpy as np

import sesd

RESOURCES = '/a/0/8/7'
EFFECTS = Path(__file__).resolve().parents[1] / 'z-effects'
# Lengths of the parameters of the commands that the Z-Moves use, beyond those of the Mega Evolutions.
WIDTHS = {int(c, 16): n for c, n in json.loads((EFFECTS / 'extra/widths.json').read_text()).items()}
WIDTHS.update({0x2b: 72, 0x80: 20, 0x83: 20, 0x50: 72, 0x3f: 76, 0x1b: 4, 0x10: 28, 0x18: 76, 0x93: 80, 0x9a: 20, 0x52: 84,
               0xa2: 8, 0x70: 16, 0x57: 20, 0x88: 44})
SKIPPED = 21, 80, 60               # branches of a script that are not played: other side, other build, rare colours


class Record(sesd.Record):
    """A command as it is played.  stays: it makes a thing in one frame, which then stays until it is ended."""
    stays = False


def number(record, word):
    """A word that is a whole number or a decimal one."""
    return record.f(word) if abs(record.i(word)) > 4096 else float(record.i(word))


def vector(record, word):
    return np.array([number(record, k) for k in range(word, word + 3)])


def resource(rom, number):
    return rom.garc(RESOURCES).get_entry(number)


def records(rom, number):
    sesd.SIZES.update(WIDTHS)
    return sesd.script(rom, number)


def selected(rom, number):
    """(length in frames, records) of a script as it is played"""
    length, recs = records(rom, number)
    recs = [Record(r.first, r.last, r.group, r.flag, r.command, r.params, r.at) for r in recs if r.group >> 16 not in SKIPPED]
    for k, r in enumerate(recs):
        r.stays = r.command in (0x32, 0x45) and r.first == r.last
        if not r.stays:
            continue
        stop = (0x32, 0x34) if r.command == 0x32 else (0x45, 0x47)
        end = next((q.first for q in recs[k + 1:] if q.command in stop and q.group & 65535 == r.group & 65535), length)
        if end > r.first:
            r.last = end - 1
    return length, recs
