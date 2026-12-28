"""The older moves (1 to 354) as Sword knows them: name, category and target."""
import os
from pathlib import Path
import struct

CATEGORY = ('status', 'physical', 'special')
LATER = 'one target (chosen; Curse-like)'    # the move finds its target while it is used
TARGET = {0: 'one target (chosen)', 2: 'ally', 4: 'all others', 5: 'both foes', 6: "user's side", 7: 'self',
          8: 'the field', 9: 'random foe', 10: 'the field', 11: "foes' side", 12: "user's side", 13: LATER}
# the moves that aim otherwise in the older game: Metronome, Mirror Move, Struggle, Curse, Conversion 2, Sleep Talk,
# Nature Power, Assist, Magic Coat, Snatch, Howl
OLDER = {118: LATER, 119: LATER, 165: 'one target (chosen)', 174: 'one target (chosen)', 176: 'self', 214: LATER,
         267: LATER, 274: LATER, 277: LATER, 289: LATER, 336: 'self'}


def names():
    """the English names of the game's moves by number"""
    d = (Path(os.environ['ORRE_SWORD']) / 'bin/message/English/common/wazaname.dat').read_bytes()
    count, start = struct.unpack_from('<H', d, 2)[0], struct.unpack_from('<I', d, 12)[0]
    out = []
    for i in range(count):
        at, length = struct.unpack_from('<IH', d, start + 4 + 8 * i)
        key, name = (0x7C89 + i * 0x2983) & 0xFFFF, ''
        for c in struct.unpack_from('<%dH' % length, d, start + at):
            if c == key:
                break
            name += chr(c ^ key)
            key = (key << 3 | key >> 13) & 0xFFFF
        out.append(name)
    return out


def row(n):
    """(category, target) of a move, from its table: field 5 and field 22, 0 where a table is shorter or leaves it out"""
    d = (Path(os.environ['ORRE_SWORD']) / ('bin/pml/waza/waza%04d.wazabin' % n)).read_bytes()
    table = struct.unpack_from('<I', d)[0]
    fields = table - struct.unpack_from('<i', d, table)[0]

    def field(i):
        at = struct.unpack_from('<H', d, fields + 4 + 2 * i)[0] if 4 + 2 * i < struct.unpack_from('<H', d, fields)[0] else 0
        return d[table + at] if at else 0
    return CATEGORY[field(5)], OLDER.get(n) or TARGET[field(22)]


def load():
    """{number: {name, category, target}} of the moves 1 to 354"""
    name = names()
    out = {}
    for n in range(1, 355):
        category, target = row(n)
        out[n] = dict(name=name[n], category=category, target=target)
    return out
