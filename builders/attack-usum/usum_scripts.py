"""Ultra Sun's battle scripts of the old moves: which one each row plays, and its commands.

moves.json holds the choices. A row is a move, or the part of a move that plays apart from it: 10000 + move the turn of preparation,
20000 to 40000 + move the further hits, 50000 + move the hurt at the end of a turn.
  scripts    where the script has another number than the move (Razor Wind's and Bide's own numbers are their first turns; Clamp and
             Nightmare hurt with a script of their own)
  pieces     [script, first frame, frame after the last]: Double Slap's script holds its two slaps one after the other and says itself
             which frames belong to which hit; each piece keeps the ten frames that the effect of its hit still lives
  self       the user alone is there; what the script calls the target is the user
  spread     one picture for all targets
  all_hits   all hits in one picture"""
from functools import lru_cache
import json
from pathlib import Path

import commands
import megafx
import pica
import rom3ds
import sesd

CHOICES = json.loads((Path(__file__).resolve().parent / 'moves.json').read_text())
KINDS = {move: kind for kind in ('physical', 'special', 'status') for move in CHOICES[kind]}
SCRIPTS, EFFECTS = '/a/0/8/8', '/a/0/8/7'
OTHER_BATTLES = 13       # records of a battle with more Pokemon (branch, the upper half of a record's group): the same shots with another lens

sesd.SIZES.update({**commands.sz(), 0x08: 32})      # (command 08 is longer here than in the scripts of the Z-Moves)


class Cartridge:
    """the player's Ultra Sun: its battle scripts, and the models, motions and particles they name"""

    def __init__(self, path):
        self.path, self.rom = path, rom3ds.Rom3DS(path)

    @lru_cache(None)
    def script(self, number):
        return self.rom.garc(SCRIPTS).get_entry(number)

    @lru_cache(None)
    def effect(self, number):
        return self.rom.garc(EFFECTS).get_entry(number)

    @lru_cache(None)
    def model(self, number):
        """a model pack's model: skeleton, materials, meshes"""
        data = self.effect(number)
        return pica.read_model(data[megafx.model_pack(data)[0][0][1]:])


class Scene:
    """A script, or a piece of it, as the bank holds it once; `row` is the first row that plays it."""

    def __init__(self, cartridge, row, script, piece):
        self.row, self.script, self.piece = row, script, piece
        self.kind = KINDS[row % 10000]
        self.alone = row in CHOICES['self']
        length, records = sesd.parse(cartridge.script(script))
        records = [r for r in records if r.group >> 16 != OTHER_BATTLES]
        self.length, self.records = cut(script, piece, records) if piece else (length, records)


def cut(script, piece, records):
    """What the hit of a piece starts, on the piece's own clock; what another hit starts belongs to that one."""
    first, end = piece
    others = [p[1] for p in CHOICES['pieces'].values() if p[0] == script and p[1] > first + 10]
    following = min(others + [end])
    out = []
    for r in records:
        if not first <= r.first < following and not (r.first < first and r.first < 2 and r.command == 0x24):
            continue
        r.first = max(0, r.first - first)
        r.last = min(end - first - (r.command in (0x32, 0x45)), max(r.first, r.last - first))
        out.append(r)
    return end - first, out


def rows():
    """{row: (script, None or (first frame, frame after the last))}"""
    out = {move: (move, None) for move in KINDS}
    out.update({int(row): (script, None) for row, script in CHOICES['scripts'].items()})
    out.update({int(row): (p[0], tuple(p[1:])) for row, p in CHOICES['pieces'].items()})
    return dict(sorted(out.items()))


def scenes(cartridge):
    """{row: Scene}; rows that play the same share one"""
    seen, out = {}, {}
    for row, key in rows().items():
        if key not in seen:
            seen[key] = Scene(cartridge, row, *key)
        out[row] = seen[key]
    return out


def of_group(records, k):
    """the records that belong to the model (45) or the particles (32) of record k, until it is taken away or replaced"""
    r = records[k]
    stop = (0x32, 0x34) if r.command == 0x32 else (0x45, 0x47)
    for q in records[k + 1:]:
        if q.group & 0xFFFF != r.group & 0xFFFF:
            continue
        if q.first > r.last or q.command in stop:
            break
        yield q


def named(records):
    """[(model, motion or None)] of all models the records show, each once. (Of kind 6 are pictures of names, 11 is not shown.)"""
    out = {}
    for k, r in enumerate(records):
        if r.command == 0x85:
            out[r.i(0), r.i(1)] = None
        elif r.command == 0x45 and r.i(2) not in (6, 11):
            for motion in [q.i(0) for q in of_group(records, k) if q.command == 0x58] or [None]:
                out[r.i(0), motion] = None
    return list(out)
