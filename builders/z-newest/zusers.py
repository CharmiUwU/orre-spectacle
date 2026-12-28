"""The users of the signature Z-Moves as they stand at rest.  The motions made for these moves carry the body about by its joints Origin and
Waist; the body's own clips have the two at rest and leave the way to the bank."""
import numpy as np

import gfmodel
import joints

# Z-Move: (species, form) of its users, in the order in which its script names their motions.
USERS = {658: [(25, 0)], 695: [(724, 0)], 696: [(727, 0)], 697: [(730, 0)], 698: [(785, 0), (786, 0), (787, 0), (788, 0)], 699: [(802, 0)],
         700: [(26, 1)], 701: [(143, 0)], 702: [(133, 0)], 703: [(151, 0)], 719: [(25, 1)], 723: [(800, 3)], 724: [(791, 0)],
         725: [(792, 0)], 726: [(778, 0)], 727: [(745, 0)], 728: [(784, 0)]}


def at_rest(rom, species, form):
    """the span of the heights of its joints (cm), and how its joints Origin and Waist stand"""
    bones = {b['name']: b for b in gfmodel.read_gfmodel(rom.read_pokemon_slot(species, form)['model_pc'][0])['skeleton']}
    world = {}

    def stand(name):
        if name not in bones:
            return np.eye(3), np.zeros(3)
        if name not in world:
            bone = bones[name]
            turn, place = stand(bone['parent'])
            own = joints.euler(np.array([bone['rotation']]))[0]
            world[name] = turn @ own * np.array(bone['scale']), place + turn @ np.array(bone['translation'])
        return world[name]
    heights = [stand(name)[1][1] for name in bones]
    return dict(span=(min(heights), max(heights)), joints={name: bones[name] for name in ('Origin', 'Waist') if name in bones})


def users(rom, move):
    return [at_rest(rom, *who) for who in USERS.get(move, ())]
