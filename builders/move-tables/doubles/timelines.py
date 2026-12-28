"""What Scarlet's battle timelines do otherwise in a double battle: the same rows as in sword.py."""
from types import SimpleNamespace

import scarlet

from .sword import REST


def plays(conditions):
    """whether the commands of a group play in a double battle: the choice of a single one, but for the rule of the battle"""
    return conditions.get('Rule') in (None, 'Double', 'NoSingle') and scarlet.select({k: v for k, v in conditions.items() if k != 'Rule'})


def changes(commands, end):
    """[(tick, who, shown)] of the commands (tick, who, shown) that change something; at the end everybody is in sight again"""
    away, out = {}, []
    for a, who, shown in sorted(commands, key=lambda c: c[0]):
        if not shown:
            away.setdefault(who, a)
        elif who in away and away[who] < a:
            out += [(away.pop(who), who, 0), (a, who, 1)]
        else:
            away.pop(who, None)
    return out + [q for who, a in away.items() if a < end for q in ((a, who, 0), (end, who, 1))]


def read(archive, stems):
    """the rows of every move; stems: {move: the name of its timeline}"""
    out = SimpleNamespace(hides=set(), turns=set(), each=set())
    for move, stem in sorted(stems.items()):
        timeline = scarlet.read(archive, move, stem)
        here = [plays(g['conditions']) for g in timeline['groups']]
        sight = []
        for e in timeline['events']:
            if not here[e['group']]:
                continue
            a, b, args = e['start'], e['end'], e['args']
            who = scarlet.who(e['target'] or e['owner'])
            if e['command'] == 'Model/SetAllOtherVisibility':
                out.hides.add((move, a, REST, int(args['Visibility']), 0))
            elif e['command'] == 'Model/SetVisibility' and who is not None:
                sight.append((a, who, int(args['Visibility'])))
            elif e['command'] == 'GameObject/SetRotationtoTarget':
                goal = scarlet.who(args.get('Target') or '')
                if who is not None and goal is not None:        # (else it is an effect that turns)
                    out.turns.add((move, a, b if b - a > 1 else a, who, goal, args.get('EasingType', 0), 0, 0))
        out.hides |= {(move, *q, 0) for q in changes(sight, timeline['frames'])}
        for g, on in zip(timeline['groups'], here):
            if on and 'TargetMulti' in g['conditions'] and not g['name'].startswith('DEF'):     # once at every target
                out.each.add((move, -1, g['index']))
    return out
