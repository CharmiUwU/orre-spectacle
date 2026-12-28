"""Which records of Sword's battle scripts play in an ordinary single battle seen from the user's side, for every key of the effect pack.

A record carries conditions, and a script often holds a version for each case. c0: 1 one target and 7 no raid hold, 2 doubles, 4 several
targets, 6 raid. side: 1 the user stands near and 4 the target far; 2 and 3 are the mirror image. c5: 65 a plain target, 64 one behind Max
Guard. c6: 67 the battle's own view, 66 giants on the field; 69 one giant, for some sets of the G-Max Moves. c8: 101 and 103 bodies of
ordinary size. c12 61, c23 173 the normal version. target_size (63 normal, 62 a giant) is kept: the player decides it."""
from pathlib import Path
import struct

from bseq import Bseq
from choice import ok, rest

NAMES = {1: 'side', 4: 'target_size', 9: 'land', 25: 'stadium', 27: 'variant', 30: 'trainer'}
# moves whose scripts need no choice, or only this one
RESERVE = {742: {}, 747: {}, 748: {}, 750: {}, 752: {}, 753: {}, 756: {'c6': 67}, 775: {}, 777: {}, 810: {}, 811: {'c0': 7}}
MAX = {'side': (1, 4), 'c5': (65,), 'c23': (173,), 'c0': (1, 7), 'c12': (61,)}
ONE_GIANT = ('gmax-stunshock-shock', 'gmax-resonance-only', 'gmax-gravitas-only')
# what a giant does besides its moves, and the parts of moves with a script of their own
APART = {'max-guard': 'eg743', 'entrance': 'eg_ball01', 'entrance-gmax': 'eg_ball01', 'return': 'eg_down_timeout', 'return-switch': 'eg_down_switch',
         'return-faint': 'eg_down_ball', 'gmax-cannonade-turn': 'eg765_0009_turn', 'gmax-volcalith-turn': 'eg770_0839_turn',
         'gmax-vinelash-turn': 'eg773_0003_turn', 'gmax-resonance-only': 'eg763_0131_only', 'gmax-gravitas-only': 'eg769_0826_only'}
# the Max Moves by type, then the wall, then the G-Max Moves
MAX_ORDER = ['max-' + n for n in ('fire bug electric normal fighting ghost ice poison water flying fairy dragon psychic rock ground dark grass '
                                  'steel guard').split()]
MAX_ORDER += ['gmax-' + n for n in ('wildfire befuddle voltcrash goldrush chistrike terror resonance cuddle replenish malodor stonesurge '
                                    'windrage stunshock finale depletion gravitas volcalith sandblast snooze tartness sweetness smite '
                                    'steelsurge meltdown foamburst centiferno vinelash cannonade drumsolo fireball hydrosnipe oneblow '
                                    'rapidflow').split()]


def giant_scripts(moves):
    """{key: script} of all that giants do; moves: {key: script} of the Max Moves alone, whose blow has a script beside theirs"""
    return {**moves, **{key + '-shock': script + '_shock' for key, script in moves.items()}, **APART}


class Record:
    """a command of a script: from tick a to b, its number c, its conditions and its words"""
    __slots__ = ('a', 'b', 'c', 'group', 'cond', 'raw')

    def __init__(self, a, b, c, group, cond, raw):
        self.a, self.b, self.c, self.group, self.cond, self.raw = a, b, c, group, cond, raw

    def number(self, i):
        return struct.unpack_from('<f', self.raw, 4 * i)[0]

    def whole(self, i):
        return struct.unpack_from('<i', self.raw, 4 * i)[0]


class Scripts:
    def __init__(self, sword, older, newer, maxes):
        """older: the rows of attack-classic's keys.json; newer: national numbers from 355 on; maxes: giant_scripts(..)"""
        self.folder = Path(sword) / 'bin/battle/waza/sequence'
        self.older = {row['key']: row for row in older}
        self.newer = {'move-%d' % n: 'ew%d' % (n % 10000) + ('_attack' if n + 10000 in newer else '') for n in newer}
        self.maxes = maxes
        self.read = {}

    def load(self, name):
        if name not in self.read:
            script = Bseq((self.folder / (name + '.bseq')).read_bytes(), name)
            self.read[name] = [Record(r.start, r.end, r.idx, r.group,
                                      {NAMES.get(i, 'c%d' % i): v for i, v in enumerate(r.opts) if v}, bytes(r.params))
                               for r in script.records]
        return self.read[name]

    def moves(self):
        names = {*self.newer, *self.older, *('move-%d' % n for n in RESERVE)}
        return sorted((k for k in names if k.startswith('move-')), key=lambda k: (len(k), k))

    def move(self, key):
        """the records of a move that play; of their conditions only the side and the target's size are left to look at"""
        if key in self.older:
            return [Record(r.a + at, r.b + at, r.c, r.group, rest(r.cond), r.raw)
                    for name, at in self.older[key]['parts'] for r in self.load(name) if ok(r.cond, name)]
        if key in self.newer:
            return self.chosen(self.load(self.newer[key]))
        n = int(key[5:])
        return [r for r in self.load('ew%d' % n) if all(RESERVE[n].get(k) == v for k, v in r.cond.items())]

    @staticmethod
    def chosen(records):
        """a newer move's: where several numbers of a condition stand in one script, the first of these that does"""
        seen = {}
        for r in records:
            for k, v in r.cond.items():
                seen.setdefault(k, set()).add(v)

        def first(name, *order):
            return next((v for v in order if v in seen.get(name, ())), None)
        want = {'side': (1,), 'target_size': (62, 63), 'c6': (67,), 'c5': (65,), 'c8': (101, 103), 'c12': (61,),
                'c0': (first('c0', 1, 7, 6, 4, 2),), 'c23': (first('c23', 173, 170, 172),)}
        return [r for r in records if all(k in ('land', 'variant') or v in want.get(k, (None,)) for k, v in r.cond.items())]

    def giant(self, key):
        """the records of a Max Move, an entrance or a return that play"""
        want = dict(MAX, c6=(69,)) if key in ONE_GIANT else MAX
        return [r for r in self.load(self.maxes[key]) if all(k not in want or v in want[k] for k, v in r.cond.items())]


def near(record):
    """does a record that was chosen hold for the user on the near side"""
    return record.cond.get('side', 1) == 1


def name_hash(text):
    """FNV-1a, 32 bits: how the player finds a key"""
    h = 0x811C9DC5
    for c in text.encode():
        h = ((h ^ c) * 0x01000193) & 0xFFFFFFFF
    return h
