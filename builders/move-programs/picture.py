"""dmxpicdata.inc: what the moves' own scripts do to the whole picture.

Sword's commands, by their numbers:
  334 on        335 centre x, centre y (-1..1, up and right are +), length, amount, -, ease      the streaks towards a point at a blow
  336 on        337 strength, turn (degrees), zoom, -, red, green, blue, ease                     the last picture laid over the new one
  347 on        348 gain rgb, offset rgb, saturation, contrast, exposure, kelvin, tint, negative, ease      the colours of all of it
  349 on        350 x, y, ease                                                                    red and blue drawn apart
  341           the end of them all
The rows stay in the script's order and ticks; a row leads from what is there at its start to its own numbers at its end."""
from scripts import name_hash, near

SWITCHES = {334: 1, 336: 3, 347: 5, 349: 8}
END = 10


def rows(records):
    """rows (from, to, kind, target size, ease, numbers); a tick takes its switches first (they clear the values), then the rest"""
    out = []

    def put(r, kind, ease, *numbers):
        out.append((r.a, r.b, kind, r.cond.get('target_size', 0), ease, list(numbers) + [0.0] * (6 - len(numbers))))
    for r in records:
        if r.c in SWITCHES:
            put(r, SWITCHES[r.c], 0, float(r.whole(0) != 0))
        elif r.c == 335:
            put(r, 2, r.whole(5), *(r.number(i) for i in range(4)), float(max(r.whole(4), 0)))
        elif r.c == 337:
            put(r, 4, r.whole(7), *(r.number(i) for i in (0, 1, 2, 4, 5, 6)))
        elif r.c == 348:
            put(r, 6, r.whole(12), *(r.number(i) for i in range(6)))
            put(r, 7, r.whole(12), *(r.number(i) for i in range(6, 11)), float(r.whole(11) != 0))
        elif r.c == 350:
            put(r, 9, r.whole(2), r.number(0), r.number(1))
        elif r.c == 341:
            put(r, END, 0)
    switches = {*SWITCHES.values()}
    kinds = {row[2] for row in out}
    if not kinds & switches or kinds <= switches | {END}:       # (never on, or on and at rest: nothing to see)
        return []
    return sorted(out, key=lambda row: (row[0], row[2] not in switches | {END}))


def number(x):
    text = '%.6g' % x
    return text + ('f' if '.' in text or 'e' in text else '.0f')


def table(scripts):
    """the header's text and how many keys and rows it has"""
    data = {key: rows(filter(near, scripts.move(key))) for key in scripts.moves()}
    data.update((key, rows(scripts.giant(key))) for key in scripts.maxes)
    lines = ["/* What the moves do to the whole picture, read from their scripts.",
             ' * key (FNV-1a of its name), first row, rows; a row: from, to, kind, target size, ease, its numbers. */',
             'static const DxpRow dxp_rows[] = {']
    keys, count = [], 0
    for key in sorted((k for k in data if data[k]), key=name_hash):
        keys.append('    { 0x%08Xu, %d, %d },   /* %s */' % (name_hash(key), count, len(data[key]), key))
        for a, b, kind, size, ease, numbers in data[key]:
            lines.append('    { %d, %d, %d, %d, %d, 0, { %s } },' % (a, b, kind, size, ease & 255, ', '.join(map(number, numbers))))
        count += len(data[key])
    lines += ['};', 'static const DxpKey dxp_keys[] = {', *keys, '};', '']
    return '\n'.join(lines), len(keys), count
