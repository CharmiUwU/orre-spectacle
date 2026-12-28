"""A hand as fifteen joints: thumb, index, middle, ring and little finger, three joints each.

Every joint has its turn on the one before it, the first ones on the hand, in the left hand's own axes: x along the fingers, y out of
the back of the hand, z to the thumb. A right hand is mirrored onto them."""
import numpy as np

FINGERS = [f'Finger{finger}{joint}' for finger in 'ABCDE' for joint in '123']
MIRROR = np.diag([1., -1, 1])


def turns(world, side):
    """[frame, 15, 3, 3] out of the turns of all joints in the world: world(name) is [frame, 3, 3]"""
    out = []
    for i, finger in enumerate(FINGERS):
        above = world(side + (FINGERS[i - 1] if i % 3 else 'Hand'))
        own = above.swapaxes(1, 2) @ world(side + finger)
        out.append(MIRROR @ own @ MIRROR if side == 'R' else own)
    return np.stack(out, 1)
