"""The table and the sound file of these moves (builders/attack-sound/movefiles.py says how they are laid out)."""
from pathlib import Path
import sys

sys.path.append(str(Path(__file__).resolve().parents[1] / 'attack-sound'))
from movefiles import HEADER, NO_CRY, RATE, SOUND, write_table

KIND = {'physical': 1, 'special': 2, 'status': 3}
GAME = {'usum': 3, 'scarlet': 4}
SPREAD, SELF, ONE_TIMELINE = 1, 2, 4


def row(game, number, kind, ticks, hit, user, target, alone=False, spread=False, all_hits=False):
    """user, target: the ticks on which their own motions start, None: without one. The target's is always that of a blow"""
    flags = SPREAD * spread | SELF * alone | ONE_TIMELINE * all_hits
    return (number, flags, b'move-%d' % number, ticks, hit, -1 if user is None else user, KIND[kind], GAME[game],
            -1 if target is None else target, int(target is not None), 0)


def table(path, rows):
    """(no steps of hiding: the scenes' own actions hide)"""
    write_table(path, sorted(rows), [])


def sounds(path, ticks, given):
    """ticks: {number: length}, given: {number: samples of the player's side and of the other side}; the same samples are stored once"""
    with open(path, 'wb') as out:
        out.write(bytes(32))
        entries, at = [], {}
        for number, sides in sorted(given.items()):
            for side, samples in enumerate(sides):
                if samples not in at:
                    at[samples] = out.tell()
                    out.write(samples + bytes(-len(samples) % 32))
                entries.append(SOUND.pack(b'move-%d' % number, side, 2, ticks[number], RATE, at[samples], len(samples) // 4, NO_CRY, 0, 0))
        start = out.tell()
        out.write(b''.join(entries))
        out.seek(0)
        out.write(HEADER.pack(b'DMFX', 1, len(entries), start, 0))
