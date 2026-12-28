"""What Sword's battle scripts do otherwise in a double battle: who is in sight, who turns where, what every target gets.

Who: 0 the user, 1 every target, 3 5 the places of the user's side, 4 6 those of the other, 15 whoever takes no part, 16 everyone, 17 the
trainers. 20 and 21 are the user and the targets once more, in a way that outlasts the script: in sight only while both say so."""
from pathlib import Path
from types import SimpleNamespace

from fb import T
import script

# The conditions of a double battle with the player's Pokemon in front: 2 a double battle, 4 more than one target, 7 no raid, and so on as
# in choice.py. A condition that is not named here does not matter for these commands.
DOUBLE = {0: (2, 4, 7), 1: (1, 4), 4: (62, 63), 5: (65,), 6: (67,), 8: (101, 103), 12: (61,), 23: (173,)}
REST, ALL, TRAINERS, LASTING = 15, 16, 17, 20
MIDDLE, HOME = 16, 32           # goals of a turn: from 16 on the middle of the user's side, the target's, the field; 32 back


def plays(record, rule=DOUBLE):
    return all(not v or i not in rule or v in rule[i] for i, v in enumerate(record.opts))


def number(record, word):
    """a whole number, in whichever way the script has it"""
    whole, real = script.ints(record, word, 1)[0], script.floats(record, word, 1)[0]
    return round(real) if 1e-3 < abs(real) < 1e6 and abs(whole) > 1 << 20 else whole


def names(scripts, move):
    """[(name, ticks later, groups higher)]: the scripts that a move plays one after the other"""
    name = scripts.of(move)
    if name in scripts.older:
        return [(part, at, 200 * i) for i, (part, at) in enumerate(scripts.older[name]['parts'])]
    return [(name, 0, 0)]


def aim(sword, move):
    """what a move is aimed at, as the game's own table of moves has it: 0 one, 2 the partner, 4 all others, 5 both foes, 6 the own team,
    7 itself, 8 all, 9 one of the foes, 10 the field, 11 the foes' side, 12 the own side, 13 whoever struck it"""
    return T.root((Path(sword) / ('bin/pml/waza/waza%04d.wazabin' % (move % 10000))).read_bytes()).sc(22, 'B')


def read(scripts):
    """the rows of every move that has a script of Sword's"""
    moves = sorted({*scripts.keys, *scripts.newer, *scripts.reserve})
    out = SimpleNamespace(moves=moves, hides=set(), turns=set(), each=set(), sides=set(), models=set(), ends=[])
    for move in moves:
        shown, views, places = set(), set(), {}
        for name, later, higher in names(scripts, move):
            for r in script.load(name).records:
                group, size = (r.group + higher) & 0xFFFF, r.opts[4]
                if r.idx == 126 and r.opts[0] in (2, 4):        # a model's place in a double battle only
                    places[group] = number(r, 0), [round(v) for v in script.floats(r, 1, 3)]
                if not plays(r):
                    continue
                a, b = r.start + later, r.end + later
                one = lambda k: number(r, k)
                if r.idx in (14, 15, 16):
                    who, shows = (one(0), one(1)) if r.idx == 14 else (r.idx, one(0))
                    out.hides.add((move, a, who, shows, size))
                    if shows == 1 and a > 0:
                        shown.add(a)
                elif r.idx == 235:
                    out.hides.add((move, a, TRAINERS, one(0), size))
                elif r.idx == 234 and one(0) in (0, 1, 2):
                    out.hides.add((move, a, TRAINERS, one(1), size))
                elif r.idx == 262:
                    out.hides.add((move, a, LASTING + one(0), one(1), size))
                    if one(0) == 0 and scripts.of(10000 + move):    # the first turn takes the user away, the strike brings it back
                        out.hides.add((move, -1, LASTING, 0, 0))
                elif r.idx == 53:                               # back to the battle's own view
                    views.add(a)
                elif r.idx == 10:
                    out.turns.add((move, a, b, one(0), one(1), one(4), size, one(3)))
                elif r.idx == 11:
                    out.turns.add((move, a, b, one(0), MIDDLE + one(1), one(8), size, 0))
                elif r.idx == 6:
                    out.turns.add((move, a, b, 2, HOME, one(0), size, 0))
                elif r.idx == 95 and len(r.params) >= 4 * 67 and script.ints(r, 65, 1)[0]:
                    out.each.add((move, a, group))
                elif r.idx == 100:
                    out.sides.add((move, a, group, script.ints(r, 0, 1)[0]))
                elif r.idx == 120 and len(r.params) >= 4 * 65 and script.ints(r, 64, 1)[0]:
                    out.models.add((move, group, 1, 0, 0, 0))
        out.models |= {(move, group, 0, *at) for group, (kind, at) in places.items() if kind == 2}
        ends = [a for a in shown if any(abs(a - b) <= 1 for b in views)]
        if ends:
            out.ends.append((move, max(ends)))
    return out
