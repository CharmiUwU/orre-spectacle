"""The size table: how large each look is drawn, how high effects take it to be, and what its body is like as a giant.

    ROW FORM FACTOR                  a look that is drawn larger or smaller than its model (sizes.json)
    giant ROW FORM HEIGHT            how high it stands in its own units, or as good as that for long and wide ones (sizes.json; the name
                                     behind the first is the one in its next row, where that is another)
    body ROW FORM TIMES BOTTOM TOP FRONT BACK LEFT RIGHT LOWEST JOINT GAP CENTIMETRES CLOUD X Y Z RADIUS

TIMES: how much larger the giant is. Then its body in its own units from its feet, by the median of its idle motion (front and sides
at their widest), LOWEST the lowest point, JOINT how far the lowest joint that carries a part is over that. For one that flies with
beating wings LOWEST is 1000 + the number of its waist joint and JOINT how low that one may come before the giant is let down less.
GAP: what stays free below the giant. CENTIMETRES: how high Sword's giant of it is, 0 without one. CLOUD: the joint that the red cloud
goes with, then the middle of its ring from there and its radius; a giant with a look of its own carries one in the model: 1000 + the
joint, seen from that joint's own axes."""
import json
from pathlib import Path
from statistics import median

from rows import GIANT

HERE = Path(__file__).resolve().parent
METRE = 4.35                            # units: Sword's giants are 23 m in the middle, here that is 100
IN_THE_FLOOR = {50, 51, 597, 598, 769, 770, 960, 961}       # they stand in it: Diglett, Ferroseed, Sandygast, Wiglett and what they become
HIGHER = {249: 14, 467: 13}             # Lugia and Chatot reach far below their feet when they attack

HEAD = '''# Pokemon scale table 6: table 5 carried over to the newest models (tools/newscale.py).
# Colosseum species, form (32768 female), factor, optional doubles factor, send-out image width, body height and half-depth.
# Set COLO_BATTLE_POLISH=1 for the optional columns. Unlisted models retain their original size.
'''
HEIGHTS = '# How tall each look stands at rest in its own units, or as good as (long and wide ones), for the size of a Dynamax giant.\n'
BODIES = ("# Each look's idle body in its own units: times larger as a giant | bottom top front back left right lowest joint | "
          "the gap it keeps as a giant | Sword's giant, cm | its red cloud: joint x y z radius.\n")


class Stand:
    """a look's body, from what idle.stand measured"""
    def __init__(self, found):
        boxes, cores, trunk = found['frames'], found['core'], found['trunk']
        self.bottom, self.top = median(b[2] for b in boxes), median(b[3] for b in boxes)
        self.low = min(b[2] for b in boxes)
        self.front, self.back = max(b[5] for b in boxes), -min(b[4] for b in boxes)
        self.left, self.right = -min(b[0] for b in boxes), max(b[1] for b in boxes)
        self.joint = median(b[6] - b[2] for b in boxes)
        self.height = self.top - self.bottom
        self.length = median(b[5] for b in boxes) + -median(b[4] for b in boxes)
        self.width = -median(b[0] for b in boxes) + median(b[1] for b in boxes)
        self.trunk_length, self.trunk_width = median(c[5] - c[4] for c in cores), median(c[1] - c[0] for c in cores)
        self.foot = median(c[2] for c in cores)
        self.waist = trunk.get('joint')
        if trunk:
            self.trunk_foot = median(trunk['low'])
            self.trunk_bob = median(trunk['low']) - min(trunk['low'])
            self.waist_bob = median(trunk['y']) - min(trunk['y'])
            self.waist_low = min(trunk['y'])
        self.joints = found['joints']
        places, at = found['map'], found['at']
        near = next((k for k in ('8', '1', '2') if places[int(k)] > 0 and places[int(k)] != places[0] and k in at), None)
        self.head = (places[int(near)], at[near]) if near else (-1, [0, 0, 0])


def times(body, own, factor, most):
    """how much larger the giant is. 100 high, more or less as Sword's own is (at most `most`); then its trunk at most 150 long
    and 160 wide, all of it 190 and 200, somewhat more for a flat one; never less than 1.2 times what it is in a normal battle"""
    high, long, wide = body.height, body.length, body.width
    k = 100 / high * (min(most, max(.85, (high * own['times'] / 10 / 23) ** .35)) if own else 1)
    limit = min(150 / body.trunk_length, 160 / body.trunk_width, 190 / long, 200 / wide)
    if k > limit:
        k = limit
        if k * high < 60:
            k = max(k, min(60 / high, 190 / body.trunk_length, 185 / body.trunk_width, 205 / long, 215 / wide))
    return max(k, 1.2 * factor)


def hangs(body, own, k):
    """how high over the floor Sword hangs its giant; 10 for one that it does not have"""
    if not own:
        return 10
    over = ((own['min'][1] / 100 if own['min'][1] > 3 else body.bottom / 10) * own['times'] + own['down'] / 100) * METRE
    return min(14 if body.height * k >= 60 else 30, over)


def ring(body, own, k, by_name):
    """(joint, x, y, z, radius) of the red cloud. Our models are true to size, a unit is 10 cm, so Sword's own centimetres hold: from the
    joint it hangs on there, or from the head or the waist. One that is not in Sword: 7.7 m over the head and more for what rises
    over that, 6 m wide"""
    joints = body.joints if by_name else {}
    joint, head = body.head
    if 'head' in joints:
        joint, head = joints['head'][0], joints['head'][1:]
    if own:
        size = [own['max'][i] - own['min'][i] for i in range(3)]
        alike = sorted((body.height / size[1], body.length / size[2], body.width / size[0]))[1]
        if .033 < alike < .2:                                               # (else it is another body than ours)
            off, radius = [x / own['times'] * .1 for x in own['off']], 100 * own['cloud'] / own['times']
            at, bone = [x * .1 for x in own['at']], own['bone'].lower()
            if bone in joints:
                return joints[bone][0], *off, radius
            for name in ('head', 'waist'):
                if name in joints and own[name]:
                    return joints[name][0], *(at[i] - own[name][i] * .1 + off[i] for i in range(3)), radius
            at[1] += body.bottom - own['min'][1] * .1
            return joint, *(at[i] + off[i] - (head[i] if joint >= 0 else 0) for i in range(3)), radius
    metre = METRE / k
    top = body.top if joint < 0 else max(body.top, head[1])
    return joint, 0, 7.7 * metre + .82 * (top - head[1]), 0, 6 * metre


def look(found, own, factor, row, national, by_name):
    """the numbers of a `body` row. by_name: may the cloud be hung on joints by their names?"""
    body = Stand(found)
    k = times(body, own, factor, 1.2)
    flies = body.waist is not None and body.bottom * k > 3 and (body.bottom - body.low - body.trunk_bob) * k > 6
    if flies and (body.left + body.right) * k > 230:
        k = max(230 / (body.left + body.right), 1.2 * factor)
    high = gap = body.bottom * k
    bob, low, joint = (body.bottom - body.low) * k, body.low, body.joint
    if flies:                               # as Sword hangs its own: the wing tips about at the floor in the lowest beat
        gap = min(high, max(3, body.trunk_bob * k + 1.5, hangs(body, own, k), min(40, bob + 1.5 - 12),
                            (body.waist_bob - body.trunk_foot + body.bottom) * k + 1.5))
        gap = min(high, gap + HIGHER.get(row, 0))
        low, joint = 1000 + body.waist, body.waist_low - (high - gap + 1.5) / k
    elif high > 3:
        gap = min(high, max(3, bob + 1.5, hangs(body, own, k)))
    elif body.bottom < -.05 * body.height and national not in IN_THE_FLOOR:
        gap = high + min(1 - body.low * k, max(0, 30 - body.foot * k))      # (wings that beat down through the floor)
    return body, k, low, joint, gap, ring(body, own, k, by_name)


def own_look(found, own):
    """the same for a giant with a look of its own"""
    body, cloud = Stand(found), found['cloud']
    k = times(body, own, 1.0, 1.25)
    high = gap = body.bottom * k
    if high > 3:
        gap = min(high, max(3, (body.bottom - body.low) * k + 1.5, min(14, (body.bottom * own['times'] / 10 + own['down'] / 100) * METRE)))
    return body, k, body.low, body.joint, gap, (1000 + cloud[0], *cloud[1:], own['cloud'] * 100 / 13)


def short(x):
    return '%.4g' % (0 if abs(x) < 5e-3 else x)


def line(row, form, name, own, numbers):
    body, k, low, joint, gap, cloud = numbers
    box = (body.bottom, body.top, body.front, body.back, body.left, body.right, low, joint, gap)
    return 'body %d %d %.4g %s %.0f %d %s   # %s\n' % (row, form, k, ' '.join(map(short, box)), body.height * own['times'] * 10 if own else 0,
                                                       cloud[0], ' '.join(map(short, cloud[1:])), name)


def _own_model(models, number):
    """Sword's model of a look, or None. models: a list as giants.catalogue gives it"""
    national, form, female = number
    own = models.get(national, {})
    return own.get((form, female)) or own.get((form, 0))


def table(pool, rows, stands, species):
    """the whole file. stands: {name of a look: what idle.stand found}; species: {number of a row: its name}"""
    import giants                           # (it looks for Sword's files when it is loaded)
    own = json.loads((HERE / 'sizes.json').read_text(encoding='utf8'))
    factor = {(row, form): float(numbers.split()[0]) for row, form, numbers, _ in own['factors']}
    models, special = giants.catalogue('poke_resource_table'), giants.catalogue('gpoke_resource_table')
    found, name = {}, {}
    for number, form, _, *names in own['heights']:
        tag = 'FORM' if form else 'SPEC' if ('SPEC', number, 0) in rows.look else 'LOOK'
        name[number, form] = names[-1]
        found[number, form] = (tag, number, form), _own_model(models, rows.number((tag, number, form)))
    for row in rows.look:
        number, form = row[1:]
        if form == GIANT:
            like = found[number, 0][0]
            national = rows.number(like)[0]
            name[number, form] = f'{species.get(number) or name[number, 0]} Gigantamax'
            found[number, form] = row, _own_model(special, rows.number(like)) or min(special[national].values())
    needed = sorted({model for _, model in found.values() if model})
    numbers = dict(zip(needed, pool.map(giants.giant, needed, chunksize=8)))
    lines = []
    for number, form in sorted(found):
        row, model = found[number, form]
        stand, sword = stands[rows.look[row]], numbers.get(model)
        if form == GIANT:
            body = own_look(stand, sword)
        else:
            body = look(stand, sword, factor.get((number, form), 1.0), number, rows.number(row)[0], row[0] != 'FORM')
        lines.append(line(number, form, name[number, form], sword, body))
    return ''.join([HEAD, *('%d %d %s   # %s\n' % tuple(row) for row in own['factors']),
                    HEIGHTS, *('giant %d %d %.1f   # %s\n' % tuple(row[:4]) for row in own['heights']), BODIES, *lines])
