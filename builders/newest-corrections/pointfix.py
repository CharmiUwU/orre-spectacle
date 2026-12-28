"""Two points of a finished model put right: where the body is struck (its front) and where a shot or a breath leaves (its muzzle).

points.json: `front` hangs the small joint of the front on another bone with a new turn and place; `muzzle` names, for the section of the second special (12) and
for the others (1), the entry of the section's map whose joint the muzzle takes; `moved` gives a point another place on the bone it has."""
import json
import struct
from pathlib import Path
from archive import MAP, SECTIONS, Model

TABLE = json.loads((Path(__file__).resolve().parent / 'points.json').read_text())
FRONT = ('chest', 'additional_2')
MUZZLE = 'additional_3'
LOOKS = set().union(*TABLE.values())


def muzzle(m, row):
    """the muzzle of each section takes the joint of another entry; a section whose muzzle differs from the first attack's keeps its own"""
    was = [m.joint(i, MUZZLE) for i in range(SECTIONS)]
    to = {s: m.joint(int(s), e) for s, e in row.items()}
    for i, j in enumerate(was):
        if i == 12:
            j = to.get('12', j)
        elif '1' in to and j == was[1]:
            j = to['1']
        m.set_joint(i, MUZZLE, j)


def front(m, row):
    """the front's joint hangs on another bone"""
    j = {m.joint(i, e) for i in range(SECTIONS) for e in FRONT}
    if len(j) != 1:
        raise ValueError('its sections name several front points')
    j = j.pop()
    numbers = struct.pack('>9f', *row['turn'], 1, 1, 1, *row['place'])
    if m.names[m.joints[j][2]] == row['bone'] and m.numbers(j) == numbers:
        return m
    if not m.names[j].startswith('pt_'):
        raise ValueError('its front point is the joint ' + m.names[j])
    if any(m.joint(i, e) == j for i in range(SECTIONS) for e in MAP if e not in FRONT + (MUZZLE,)):
        raise ValueError('its front point serves another entry too')
    return m.hang(j, row['bone'], row.get('behind'), numbers)


def correct(data, look):
    """a model file's bytes with its points put right; what is right already stays"""
    m = Model(data)
    if look in TABLE['muzzle']:
        muzzle(m, TABLE['muzzle'][look])
    if look in TABLE['front']:
        m = front(m, TABLE['front'][look])
    if look in TABLE['moved']:
        row = TABLE['moved'][look]
        j = m.names.index(row['point'])
        m.set_numbers(j, m.numbers(j)[:24] + struct.pack('>3f', *row['place']))
    if len(m.b) != len(data):
        raise ValueError('its length changed')
    return bytes(m.b)
