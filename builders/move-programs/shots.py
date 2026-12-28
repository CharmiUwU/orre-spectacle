"""dmxshotdata.inc: the lens and the distance of the games' own camera through every move.

What hangs on the camera is laid out for the script's lens, and what is measured from the eye (the push of a bent picture, the fades near
the lens) for the script's distance; our own shots frame other bodies with other lenses.
Sword: commands 47, 48, 50 and 51 name a place, an aim and a lens; 52 and 53 lead back to the battle's own shot. Scarlet's timelines name a
distance in metres and no lens."""
import math

from scripts import name_hash, near
from timelines import timeline

# the battle's own shot (default_placement), by the user (a giant or not), then by the target's size: lens in degrees, cm from eye to aim
BATTLE = {False: ((63, 30.0, 509.0), (62, 54.0, 329.0)), True: ((63, 30.0, 5465.0), (62, 60.0, 2664.0))}
USUAL = 35.0            # the lens of a shot that names none
FAR = 900.0             # Scarlet's battle camera: not in its timelines
WORDS = {47: (0, 3, 6, 7), 48: (1, 4, 7, 8), 50: (2, 5, 8, 14), 51: (1, 4, 7, 10)}      # eye, aim, lens, ease
# moves that play in Scarlet's way: 905's blow, and the forms of 873 and 904 with a key of their own
SCARLET = [*range(827, 921), 10905, 20873, 30873, 40873, 20904, 30904, 40904, 50904]


def sword(records, giant=False):
    """rows (from, to, target size, ease, lens, distance)"""
    rows = []
    for r in records:
        size = r.cond.get('target_size', 0)
        if r.c in (52, 53):
            ease = r.whole(0) if len(r.raw) >= 4 else 0
            rows += [(r.a, r.b, s, ease, lens, far) for s, lens, far in BATTLE[giant] if size in (0, s)]
        elif r.c in WORDS:
            eye, aim, at, ease = WORDS[r.c]
            lens = r.number(at) if 1.0 < r.number(at) < 170.0 else USUAL
            far = math.dist([r.number(eye + i) for i in range(3)], [r.number(aim + i) for i in range(3)])
            if r.c == 47 and r.whole(8):        # a push from where the camera stands: only its lens is new
                far = 0.0
            rows.append((r.a, r.b, size, r.whole(ease), lens, far))
    return rows


def scarlet(events):
    rows = []
    for e in events:
        words = e['args']
        name = e['command'].removeprefix('Title/Battle/')
        if name == 'ResetBattleCamera':
            far = FAR
        elif name == 'CompositionCamera':
            far = 100.0 * words['Length']
        elif name in ('CompositionCameraOffset', 'CompositionCameraTarget'):
            far = 50.0 * (words['MinLength'] + words['MaxLength'])
        else:
            continue
        rows.append((e['start'], e['end'], 0, words.get('EasingType', 0), 0.0, far))
    return rows


def table(scripts, archive):
    """the header's text and how many keys and rows it has"""
    data = {key: sword(filter(near, scripts.move(key))) for key in scripts.moves()}
    data.update((key, sword(scripts.giant(key), True)) for key in scripts.maxes)
    data.update(('move-%d' % n, rows) for n in SCARLET if (rows := scarlet(timeline(archive, n % 10000))))
    lines = ["/* The lens and the distance of the games' own camera, read from the moves' scripts.",
             ' * key (FNV-1a of its name), first row, rows; a row: from, to, distance (cm; 0: as it was), lens (tenths of a degree;',
             ' * 0: not known), target size, ease. */',
             'static const DxcRow dxc_rows[] = {']
    keys, count = [], 0
    for key in sorted((k for k in data if data[k]), key=name_hash):
        keys.append('    { 0x%08Xu, %d, %d },   /* %s */' % (name_hash(key), count, len(data[key]), key))
        for a, b, size, ease, lens, far in sorted(data[key], key=lambda row: row[0]):
            lines.append('    { %d, %d, %d, %d, %d, %d },' % (a, b, min(round(far), 30000), round(10 * lens), size, ease & 255))
        count += len(data[key])
    lines += ['};', 'static const DxcKey dxc_keys[] = {', *keys, '};', '']
    return '\n'.join(lines), len(keys), count
