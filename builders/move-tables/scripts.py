"""Which battle script plays for which move, and its records.

Sword names its scripts after the moves: ew585. A move of two turns has ew467_attack for the strike and ew467 for the turn before it, which
counts as move 10467 here. The older moves (up to 354, and what belongs to them) are the stage attack-classic's: it has decided their
scripts, one or several one after the other. Scarlet's timelines are the moves that Sword does not have."""
import json
import os
from pathlib import Path
import sys
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path[1:1] = [str(HERE.parent / name) for name in ('attack-classic', 'motion', 'gmax-models')]
import choice  # noqa: E402
import script  # noqa: E402

# Scarlet's file of a move that has more than one: the strike of 905, and the types of 873 and 904 (numbered from 20000 on)
SUFFIX = {905: 'attack', 20873: 'fire', 30873: 'water', 40873: 'fighting', 20904: 'fire', 30904: 'water', 40904: 'grass', 50904: 'rock'}


def numbers(record):
    """the parameters of a record as numbers, to six digits"""
    return [float(x) for x in script.words(record.params)]


def decided(opts, name, leave, field):
    """whether the conditions of a record hold, but for those in `leave`, which are decided later. field: 66 is the version for the whole
    field, 67 the one for the battle's own view"""
    allow = {**choice.ALLOW, 6: (field,)}
    also = choice.ALSO.get(name, {})
    return all(not v or i in leave or v in allow.get(i, ()) or v in also.get(i, ()) for i, v in enumerate(opts))


class Scripts:
    def __init__(self, ctx):
        os.environ['ORRE_SWORD'] = ctx['sword']
        plan = json.loads((HERE.parent / 'motion/selectors.json').read_text())
        self.newer = {n: 'ew%03d' % (n % 10000) + ('_attack' if n + 10000 in plan['sword'] else '') for n in plan['sword']}
        self.reserve = {n: 'ew%d' % n for n in plan['reserve'] if n < 829}
        self.scarlet = {n: 'ew%04d' % (n % 10000) + ('_' + SUFFIX[n] if n in SUFFIX else '')
                        for n in plan['scarlet'] + plan['reserve'] if n not in self.reserve}
        moves = json.loads((Path(ctx['stages']['attack-classic']) / 'work/moves.json').read_text())
        self.older = {m['key']: m for m in sorted(moves, key=lambda m: m['national'])}
        self.keys = {m['national']: m['key'] for m in self.older.values()}

    def of(self, move):
        """the name of a move's script for `records`; None: Sword has none"""
        return self.keys.get(move) or self.newer.get(move) or self.reserve.get(move)

    def records(self, name, leave=(4,), field=66):
        """The records of a move. Those of an older move have their conditions decided, but for the ones in `leave`: 0 the kind of battle,
        1 the side, 4 the target's size."""
        if name not in self.older:
            return script.load(name).records
        out = []
        for i, (part, at) in enumerate(self.older[name]['parts']):
            also = choice.ALSO.get(part, {})
            for r in script.load(part).records:
                if decided(r.opts, part, leave, field):
                    opts = [v if k in leave and v not in also.get(k, ()) else 0 for k, v in enumerate(r.opts)]
                    out.append(SimpleNamespace(start=r.start + at, end=r.end + at, idx=r.idx, group=r.group + 200 * i,
                                               opts=opts, params=r.params))
        return out
