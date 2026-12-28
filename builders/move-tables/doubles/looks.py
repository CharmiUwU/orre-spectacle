"""When a script of Ultra Sun turns the user or the target to the other one, and when it turns it home again (host/move_doubles_looks.inc).

One against one they face each other anyway; two against two the one attacked may stand diagonally opposite."""
TURN, HOME, ALL_HOME = 0x07, 0x03, 0x04         # commands: this one looks at that one, back to its place and way, both back
OTHERS = (13, 21, 60, 80)                       # upper half of a record's group: branches that the battle here does not take
TICKS = 2                                       # a script counts thirtieths of a second, the game sixtieths


def steps(records, who, goes_on):
    """[(first tick, last tick, 1 to the other one or 0 home)], only what changes something. A way home that begins as the turn does takes
    the turn away again; goes_on: the turn goes on after it"""
    out = []
    for r in sorted((r for r in records if r.group >> 16 not in OTHERS), key=lambda r: r.first):
        if r.command == TURN and (r.i(0), r.i(1)) == (who, 1 - who):
            to = 1
        elif r.command == ALL_HOME or r.command == HOME and r.i(0) == who:
            to = 0
        else:
            continue
        first, last = TICKS * r.first, TICKS * max(r.first, r.last)
        if to == (out[-1][2] if out else 0):
            continue
        if not to and out[-1][0] == first:
            if not goes_on:
                out.pop()
            continue
        out.append((first, last, to))
    return out


def piece(rows, first, end):
    """the part of the steps that a row of the move table plays, on its own clock; one that is turned by then stays so"""
    turned = [to for _, last, to in rows if last < first][-1:] == [1]
    part = [(max(a, first), b, to) for a, b, to in rows if b >= first and a < end]
    return [(a - first, b - first, to) for a, b, to in [(first, first, 1)] * turned + part]


def read(cartridge, parse, rows, goes_on):
    """[(row of the move table, who, 1 to the other one or 0 home, first tick, last tick)]

    rows: {row: (script, None or (first frame, frame after the last))}"""
    out = []
    for row, (number, part) in rows.items():
        records = parse(cartridge.script(number))[1]
        for who in (0, 1):
            found = steps(records, who, row in goes_on)
            if part:
                found = piece(found, *(TICKS * frame for frame in part))
            out += [(row, who, to, first, last) for first, last, to in found]
    return out
