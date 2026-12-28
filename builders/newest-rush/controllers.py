"""Which motion a model shows for a blow with the body (5), the fist or claw (6), the leg (7), the tail (8) or the teeth (9).

Scarlet and Legends: Z-A leave that to each model: its own controller is a tree of states, and conditions lead from one to the
next. A state plays a clip; the number of the attack is among the conditions."""
import re

from fb import T

FOLDERS = {'scarlet': 'pokemon', 'za': 'ik_pokemon'}
NUMBER = 'one_attack_int', 'once_attack_int'
STANCES = 'ground', 'water', 'sky'


def states(node):
    """a state and all below it"""
    yield node
    for below in node.vtables(5):
        yield from states(below)


def attacks(data):
    """{stance: {number of an attack: the clip that is played for it, attack01, attack02 ...}}"""
    clips, ways = {}, []
    for layer in T.root(data).table(0).vtables(0):
        for state in states(layer.table(1)):
            motion = state.table(3)
            played = motion and motion.table(0)
            if played and played.str(0):
                clips[state.str(0)] = played.str(0)
            for way in state.vtables(4):
                for condition in way.vtables(6):
                    if condition.str(0) in NUMBER:
                        value = condition.table(3)
                        # (field 13: a way that is only taken where no other one fits)
                        ways.append((way.sc(13, 'i') > 0, way.str(0), value.sc(0, 'i') if value else 0))
    out = {}
    for _, state, number in sorted(ways, key=lambda way: way[0]):
        stance = re.search('(%s)_state' % '|'.join(STANCES), state)
        clip = re.search(r'_(attack0\d|rangeattack0\d)', clips.get(state, ''))
        if stance and clip:
            out.setdefault(stance[1], {}).setdefault(number, clip[1])
    return out


def read(archive, game, model):
    """a model's attacks in the stance that has a second blow, or else in its first one; {} if the game has no controller for it"""
    data = archive.read(f'{FOLDERS[game]}/data/{model[:6]}/{model}/{model}_base.tracs')
    found = attacks(data) if data else {}
    stances = [found[name] for name in STANCES if 1 in found.get(name, ())]
    return next((row for row in stances if 'attack02' in row.values()), stances[0] if stances else {})
