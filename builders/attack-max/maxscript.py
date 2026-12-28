"""The battle scripts of the Max and G-Max Moves, of the entrance and of the returns, and which of their rows play.

A row plays when its conditions hold for an ordinary single battle seen from the user's side:
    side         1 the user is near, 4 the target is far (2 and 3 are the mirror image)
    target_size  62 a giant, 63 a normal Pokemon: both are kept, the player chooses
    c5           65 a target without Max Guard (64: the guard's wall)
    c23          173 the full version (172: the short one)
    c0           1 and 7 (6: a raid)
    c12          61
    c6           68 no giant on the field, 69 one, 70 two; only asked where a script has a version for each"""
import json
from pathlib import Path

import script

GIANT, NORMAL = 62, 63
ALLOWED = {'side': (1, 4), 'c5': (65,), 'c23': (173,), 'c0': (1, 7), 'c12': (61,)}
ONE_GIANT = ('gmax-stunshock-shock', 'gmax-resonance-only', 'gmax-gravitas-only')
EFFECT, OBJECT = 95, 120                        # the commands that start a set of particles and a model


def _keys():
    """{key in the pack: script}, in the order of the pack"""
    moves = json.loads((Path(__file__).resolve().parents[1] / 'sword-data/keys.json').read_text())
    plain = {k: v for k, v in moves.items() if k.startswith('max-')}
    out = {'entrance': 'eg_ball01', 'entrance-gmax': 'eg_ball01', 'return': 'eg_down_timeout', 'return-switch': 'eg_down_switch',
           'return-faint': 'eg_down_ball', 'max-guard': 'eg743', **plain}
    out.update({k + '-shock': v + '_shock' for k, v in plain.items()})
    for key, name in moves.items():
        if key not in plain:
            out.update({key: name, key + '-shock': name + '_shock'})
    for part in ('cannonade-turn', 'volcalith-turn', 'vinelash-turn', 'resonance-only', 'gravitas-only'):
        move, which = part.split('-')
        out['gmax-' + part] = moves['gmax-' + move] + '_' + which
    return out


KEYS = _keys()


def rows(key):
    """every row of a key's script"""
    return script.load(KEYS[key]).records


def plays(row, key):
    allowed = dict(ALLOWED, c6=(69,)) if key in ONE_GIANT else ALLOWED
    return all(k not in allowed or v in allowed[k] for k, v in script.cond(row).items())


def size(row):
    """the size of the target a row asks for, 0 for any"""
    return script.cond(row).get('target_size', 0)
