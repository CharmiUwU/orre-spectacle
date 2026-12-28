"""One row for every key of the older moves: its length, when it hits, whom it reaches, what the two Pokemon do and when
one of them is out of sight. All of it is read from the scripts."""
import script

ONE_TIMELINE = (154, 167, 198)    # the script itself holds every hit of a move that hits more than once
CALLED = (120, 153)               # the battle calls once more for every target: a reaction, but no time


def records(parts, choice):
    """[(start, end, record)] of the scripts of a key, one after the other"""
    out = [(r.start + at, r.end + at, r) for name, at in parts for r in script.load(name).records
           if choice.want(r, 63, name)]
    return sorted(out, key=lambda x: x[0])


def row(k, move, choice):
    """k: a row of keys.json; move: its row of dex.load()"""
    played, frames, role, category, target = records(k['parts'], choice), k['frames'], k['role'], move['category'], move['target']

    def times(command, test=lambda r: True):
        return sorted({a for a, _, r in played if r.idx == command and test(r)})

    def two(r):
        return list(script.ints(r, 0, 2))
    reaction = times(18, lambda r: two(r) == [1, 16])
    picture = times(95, lambda r: 'hit' in script.cstr(r.params).split('/')[-1].lower())
    damage, impact = times(183), times(185)
    motion = times(10, lambda r: two(r)[0] == 0 and two(r)[1] != 0)
    hide = [[a, two(r)] for a, _, r in played if r.idx == 14 and two(r)[0] in (0, 1) and two(r)[1] in (0, 1)]
    charge = role in ('charge', 'focus')
    status = not (reaction or impact) if role == 'turn' else category == 'status' or charge
    own = target in ('self', "user's side") or charge
    if charge:
        rule, hits = 'preparation', []
    elif status:
        rule, hits = 'status', [frames - 1]
    else:
        rule, hits = next(((name, x) for name, x in (('target reaction', reaction), ('hit emitter', picture),
                                                     ('c185', impact), ('c183', damage)) if x), ('end', [frames - 1]))
    if role == 'turn':
        motion = []
    elif not motion and not own and not status:
        motion = [0]
    hit = min(frames - 1, max(0, hits[0])) if hits else frames - 1
    hurt = not status and not own and rule != 'end'
    return dict(national=k['row'], key=k['key'], script=k['script'], parts=k['parts'], name=k['what'], frames=frames, hit=hit,
                hits=hits, hit_particle=picture, c183=damage, c185=impact, source='sword',
                spread=target in ('both foes', 'all others') and not charge and role != 'turn', self=own, status=status,
                category=category, target=target, c0=1,
                user_motion=dict(frame=motion[0] if motion else None, kind=category if motion else None),
                target_motion=dict(frame=hit if hurt and k['national'] not in CALLED else None,
                                   kind='damage' if hurt else None),
                hide=hide, rule=rule, role=role, when=k['when'],
                one_timeline=k['national'] in ONE_TIMELINE and role == 'whole', **({'charge': True} if charge else {}))


def make(keys, dex, choice):
    return [row(k, dex[k['national']], choice) for k in keys]
