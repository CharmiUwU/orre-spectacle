"""Where a move's models stand: the placing commands of its script, taken over as they are (mark SCRIPT in a row's mode).

    c125  whose, point, offset, share of the way; mode bits 0-4 are the command's switches (bit 0: along the axes of whose it is), mask: axes that follow
    c126  whose (2: the middle of the field, 3: the world), offset           c130  whose, point, turn: the model's +z is aimed at that point
    c136  whose, turn: the axes of whose it is, turned                       c141  distance, x, y: before the camera
    c155  a swing beside the way: size at its start and end (cm), sine from .. to (turns); mode bits 0-1: 0 x, 1 up, 2 z, 3 sideways

The first conversion made 126, 130, 135 and 136 into other commands or left them out, and moved some models by hand to suit; here the script's own come back.
A row of a model: first tick, last tick, command, target size, ease, mode, axes, two small numbers, five values."""
import gmm

M = gmm.M
SCRIPT = 0x80
PLACES = 125, 126, 130, 136, 141, 155
JOINTS = 24000      # groups from here on are joints that sets of particles hang on
# converted after all others, straight from their scripts: the script, the kind of battle
LATE = {'move-747': ('ew747', {}), 'move-753': ('ew753', {}), 'move-811': ('ew811', {'c0': 7})}
BY_HAND = 'move-587', 'move-616', 'move-508', 'move-674', 'move-447'      # the first conversion gave their models other places and sizes


def ordinary():
    """The reader of the moves' scripts, set to the version for ordinary bodies. Conditions come in pairs, the even one is the special case: c8 100 101 the
    user and 102 103 the target (large, ordinary), c5 64 65 the target behind Max Guard or not, c6 66 67 giants on the field or not. The first conversion took the even ones."""
    import asset
    first = asset.select
    asset.select = lambda rows: dict(first(rows), c8=(101, 103), c5=65, c6=67)
    return asset


def rows_of(asset, key):
    """the rows of a move's script that play, or None: its models are not from Sword"""
    entry = next((e for e in asset.ENTRIES if e['key'] == key), None)
    if entry:
        return asset.records(entry)[2]
    if key in LATE:
        script, choice = LATE[key]
        return [r for r in M.load(script)[1] if all(choice.get(k) == v for k, v in r['cond'].items() if k in ('c0', 'side'))]


def placed(rows, group):
    """an object's commands that say where it is, in the script's order"""
    out = []
    for r in rows:
        if r['g'] != group:
            continue
        c, head = r['c'], [r['a'], r['b'], r['c'], 0]
        w, u = (lambda i: float(M.num(r, i))), (lambda i: int(M.num(r, i)))
        bits = lambda first, n: sum(1 << i for i in range(n) if u(first + i))
        if c == 125:
            out.append([*head, u(11), SCRIPT | bits(6, 5), bits(12, 3), u(0), u(1), w(2), w(3), w(4), w(5) / 100., 0.])
        elif c == 126:
            out.append([*head, u(6), SCRIPT, 7, u(0), 0, w(1), w(2), w(3), 1., 0.])
        elif c == 130:
            out.append([*head, 0, SCRIPT | (1 if u(3) else 0), 7, u(0), u(1), w(2), 0., 0., 0., 0.])
        elif c == 136:
            out.append([*head, 0, SCRIPT, 7, u(1), u(2), w(3), w(4), w(5), 0., 0.])
        elif c == 141:
            out.append([*head, 0, SCRIPT, 7, 0, 0, w(0), w(1), w(2), 0., 0.])
        elif c == 155:
            out.append([*head, 0, SCRIPT | (u(4) & 3), 7, 0, 0, w(0), w(1), w(2), w(3), 0.])
    return out


def world(tick):
    return [tick, tick, 126, 0, 0, SCRIPT, 7, 3, 0, 0., 0., 0., 1., 0.]


def row(e):
    return [e['a'], e['b'], e['c'], e['size'], e['ease'], e['mode'], e['mask'], e['i0'], e['i1'], *e['v']]


def of_size(asset, key, objects, names):
    """an object of the version for large Pokemon: the group and the commands of the ordinary one instead (Bonemerang's bone)"""
    entry = next((e for e in asset.ENTRIES if e['key'] == key), None)
    if not entry:
        return
    loaded = {r['g'] for r in asset.records(entry)[2] if r['c'] == 120}
    gone = [o for o in objects if o[0] < JOINTS and o[1] >= 0 and o[0] not in loaded]
    if gone:
        import conversion
        for o in gone:
            name, there = names[o[1]].split('@')[0], [q[0] for q in objects]
            new, = [q for q in conversion.preprocess(entry)[3] if q['model'] == name and q['group'] not in there]
            o[0], o[2], o[3], o[11] = new['group'], new['a'], new['b'], [row(e) for e in new['events']]


def events(key, objects, names, rows):
    """The placing commands of a move's objects from its script, in the place of what the first conversion made of them. names: the models'"""
    rounded = lambda values: [round(x, 3) for x in values]
    for o in objects:
        group, size = o[0], o[4]
        if group >= JOINTS:
            continue
        mine = [r for r in rows if not size or r['cond'].get('target_size') in (None, size)]
        of = lambda c: [r for r in mine if r['g'] == group and r['c'] == c]
        new = placed(mine, group)
        for r in of(135):      # (it hangs on another object, whose swing is its own)
            new += [e for e in placed(mine, int(M.num(r, 0))) if e[2] != 155]
        if key == 'move-561' and size == 63:      # (Mat Block: Sword plays it on an opponent, XD on the user itself)
            new = [[e[0], e[1], 125, 0, 0, SCRIPT | 1, 7, 0, 0, 0., 0., 0., 1., 0.] if e[2] == 125 else e for e in new]
        if not any(e[2] in (125, 126, 136, 141) for e in new):      # (by c124 alone: from the world's origin, in the field's unit)
            new.insert(0, world(o[2]))
        turns = [(r['a'], r['b'], rounded(float(M.num(r, i)) for i in range(3))) for r in of(129)]
        keep = []
        for e in o[11]:
            giant = e[2] == 124 and not of(124)      # (the version with a giant on the field)
            aimed = e[2] == 129 and (e[0], e[1], rounded(e[9:12])) not in turns      # (what the first conversion made of c130)
            if e[2] not in PLACES and not giant and not aimed:
                keep.append(e)
        for e in keep:
            for r in of(e[2]) if key in BY_HAND and e[2] in (124, 128) else ():
                own = [float(M.num(r, i)) for i in range(3)]
                if (r['a'], r['b']) == (e[0], e[1]) and any(abs(x - y) > 1e-4 for x, y in zip(own, e[9:12])):
                    e[9:12] = own
        far = [e for e in keep if e[2] == 124 and e[5] == 2]      # (Mind Blown's head flies round the field's middle, not round the target)
        if far:
            new.append(world(min(e[0] for e in far)))
            for e in far:
                e[5] = 0
        o[11] = sorted(keep + new, key=lambda e: e[0])
    for o in objects:      # (Jungle Healing's ground lies 2 cm under the stage's, which it stands in for. Ours stays: the forest's lies 1.55 cm above it)
        if o[1] >= 0 and names[o[1]].split('@')[0] == 'fxm_ew816_bg_mori':
            for e in o[11]:
                if e[2] == 125:
                    e[10] = round(e[10] + 3.55, 3)
    for o in objects:      # (a joint for particles is where the object is that it belongs to)
        if o[0] >= JOINTS and o[1] >= 0:
            own = [q for q in objects if q[0] < JOINTS and q[1] >= 0 and names[q[1]].split('@')[0] == names[o[1]].split('/')[0] and q[2:4] == o[2:4]]
            if own:
                o[11] = [list(e) for e in own[0][11]]
