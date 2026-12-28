"""The fingers of Ultra Sun's trainer in the dances of the Z-Moves and in the throws that go with their attacks, tick by tick.

Clips, ticks and timing are those of the trainers' file (builders/z), so the fingers fit the bodies of the dances."""
import dance
import guest
import numpy as np
import zsource

import hand

THROW = 658, 0, 166, 1269                  # the throw of Catastropika runs to its end, as in the trainers' file (z-newest)
HALF_ROUND = np.diag([-1., -1, 1])


def named(name):
    """zsource leaves the fingers out by their names; with a dot before it none is left out"""
    return '.' + name if name else name


def clip(archive, number):
    motion = zsource.clip(archive, number)
    motion['bones'] = {named(name): track for name, track in motion['bones'].items()}
    return motion


dance.clip = clip                          # (dance.take joins the parts of a dance and gives them the timing of the trainers' file)


def arms(skeleton):
    """the bones of both hands and those above them"""
    above = {bone['name']: bone['parent'] for bone in skeleton}
    wanted = set()
    for side in 'LR':
        for finger in hand.FINGERS:
            name = side + finger
            while name in above:
                wanted.add(name)
                name = above[name]
    return [dict(bone, name=named(bone['name']), parent=named(bone['parent'])) for bone in skeleton if bone['name'] in wanted]


def table():
    """(motion, ticks) of all 51 clips in the order of the trainers' file"""
    throws = [THROW if row[:2] == THROW[:2] else row for row in guest.GUESTS]
    return [(dance.motion_id(script), 2 * cut) for _, (script, _, cut, _) in dance.DANCE] + [(motion, end - start) for _, start, end, motion in throws]


def clips():
    """[tick, hand, 15, 3, 3] for each of them"""
    skeleton, motions = zsource.data()
    bones = arms(skeleton)
    for motion, ticks in table():
        _, turned = dance.take(bones, motions, motion, ticks)
        both = np.stack([hand.turns(lambda name: turned[named(name)], side) for side in 'LR'], 1)
        # the motions' own rig has the right little finger turned half round about its length
        both[:, 1, 12] = both[:, 1, 12] @ HALF_ROUND
        both[:, 1, 13:] = HALF_ROUND @ both[:, 1, 13:] @ HALF_ROUND
        yield both.astype('f4')
