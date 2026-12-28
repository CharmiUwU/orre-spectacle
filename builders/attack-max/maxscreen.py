"""The screen commands of the Max and G-Max Moves with the scripts' own numbers: the sheet before the picture (c197 comes, c196 goes) and the
colour of the hall (c333, and its switch c332), changed where limits.json says so.

A row that says the same already keeps its bytes and its place among those of the same tick."""
from maxlimits import rules
from maxscript import GIANT, KEYS, NORMAL, plays, rows, size
from script import floats, ints
from section import EVENT, Sec, write_section

LEAVES, SHEET, SWITCH, HALL = COMMANDS = 196, 197, 332, 333
ALL_AXES = 7


def number(row, word):
    return floats(row, word, 1)[0] if 4 * word + 4 <= len(row.params) else 0.


def scripted(key):
    """the script's rows: [first tick, last, command, size of the target or 0, on, red, green, blue, strength]"""
    out = []
    for r in rows(key):
        if r.idx not in COMMANDS or not plays(r, key):
            continue
        v = [number(r, k) for k in range(5)]
        colour = {LEAVES: [0.] * 4, SHEET: [x / 255. for x in v[:4]], SWITCH: v[1:], HALL: v[:4]}[r.idx]
        on = ints(r, 0, 1)[0] & 1 if r.idx == SWITCH and len(r.params) >= 4 else 0
        out.append([r.start, r.end, r.idx, size(r), on, *colour])
    return out


def limited(key):
    """the script's rows with the changes of limits.json"""
    out = scripted(key)

    def alone(row, target):
        """a row only for one size of the target; for the other one it stays as the script has it"""
        if target and row[3] != target:
            other = list(row)
            row[3], other[3] = target, NORMAL + GIANT - target
            out.insert(out.index(row) + 1, other)
        return row
    for rule in rules('ticks', key):
        for row in [r for r in out if r[:3] == [*rule['row'], rule['command']]]:
            alone(row, rule['target'])[:2] = rule['to']
    for rule in rules('hall', key):
        for ticks, strength in zip(rule['rows'], rule['strength']):
            alone(next(r for r in out if r[:3] == [*ticks, HALL]), rule['target'])[5:] = [*map(float, rule['colour']), strength]
    for rule in rules('sheets', key):
        out.append([*rule['from'], SHEET, rule['target'], 0, *map(float, rule['colour']), rule['strength']])
        if 'until' in rule:
            out.append([*rule['until'], LEAVES, rule['target'], 0, 0., 0., 0., 0.])
    return out


def event(r):
    return (*r[:4], 0, 0, ALL_AXES, r[4], 0, *r[5:], 0.)


def same(old, new):
    if old[:4] != new[:4] or new[2] == SWITCH and old[7] != new[7]:
        return False
    return new[2] == LEAVES or new[2] == SWITCH and not new[7] or all(abs(a - b) < .004 for a, b in zip(old[9:13], new[9:13]))


def in_order(key, old):
    """a key's rows of all commands, by their first tick"""
    out = [(r[0], i, r) for i, r in enumerate(r for r in old if r[2] not in COMMANDS)]
    left = dict(enumerate(r for r in old if r[2] in COMMANDS))
    for new in map(event, limited(key)):
        i = next((i for i, r in left.items() if same(r, new)), None)
        out.append((new[0], 1000 + (len(out) if i is None else i), new if i is None else left.pop(i)))
    return [r for _, _, r in sorted(out, key=lambda x: x[:2])]


def section(data):
    """the section of the move models with these rows for all Max and G-Max Moves that have any"""
    sec = Sec(data)
    for key in sec.keys:
        if key['name'] in KEYS and key['scr']:
            key['scr'] = b''.join(EVENT.pack(*r) for r in in_order(key['name'], list(EVENT.iter_unpack(key['scr']))))
    return write_section(sec)
