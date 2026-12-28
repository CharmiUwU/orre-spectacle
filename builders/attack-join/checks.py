"""Reads the finished files as the game does: is each one whole, and do they belong together?"""
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), *(str(HERE.parent / name) for name in ('attack-usum', 'attack-bake', 'attack-sound'))]
import check_pack
import hostcheck
from movefiles import read_sounds, read_table, text
from tools.common import require

ULTRA_SUN = 3                                       # a move whose effect lies in the bank, under its number + 20000
OLDER = 20000
SILENT = {'move-144', 'move-164', 'move-267'}       # Transform, Substitute, Nature Power: their scripts play nothing
COUNTS = {'moves': 907, 'steps of hiding': 923, 'sounds': 2126, 'effects': 985, "Ultra Sun's effects": 169}


def table_of(path, form):
    """the names in the list of a pack or the numbers in the list of a bank"""
    with open(path, 'rb') as stream:
        head = stream.read(32)
        count, start = struct.unpack_from('>II', head, 8)
        stream.seek(start)
        return [struct.unpack(form, stream.read(64))[0] for _ in range(count)]


def check(folder):
    """stops with a sentence when something is missing or broken"""
    rows, hides = read_table(folder / 'moves-table.bin')
    sounds = read_sounds(folder / 'moves-fx.bin')
    effects = {text(name) for name in table_of(folder / 'moves-ptcl.bin', '>32s32x')}
    bank = table_of(folder / 'zfx-ordinary.bin', '>I60x')

    counts = dict(zip(COUNTS, map(len, (rows, hides, sounds, effects, bank))))
    require(counts == COUNTS, f'There should be {COUNTS}, there are {counts}')
    moves = {text(row[2]): row for row in rows}
    require(len(moves) == len({row[0] for row in rows}) == len(rows), 'A move is in the table twice')
    require({row[0] for row in hides} <= {row[0] for row in rows}, 'A step of hiding belongs to no move')

    size = (folder / 'moves-fx.bin').stat().st_size
    require(all(32 <= row[5] and row[5] + 4 * row[6] <= size for row in sounds), 'A sound lies outside its file')
    heard = {(text(row[0]), row[1]) for row in sounds}
    silent = {name for name in moves if not {(name, 0), (name, 1)} <= heard}
    require(silent == SILENT, f'Moves without a sound: {sorted(silent - SILENT)}, with one that should have none: {sorted(SILENT - silent)}')

    older = {row[0] + OLDER for row in rows if row[7] == ULTRA_SUN}
    require(older == {number for number in bank if number >= OLDER}, "The table and the bank name other moves of Ultra Sun")
    missing = [name for name, row in moves.items() if row[7] != ULTRA_SUN and name not in effects]
    require(not missing, f'Moves without an effect: {missing}')
    faults = hostcheck.faults(folder / 'zfx-ordinary.bin')
    require(faults == 0, f"The game would refuse {faults} of Ultra Sun's effects")
    check_pack.check(folder / 'moves-ptcl.bin')
    print(', '.join(f'{count} {name}' for name, count in counts.items()), flush=True)
