"""What a face does, as ten numbers a tick. Ultra Sun and Sword give the joints of their trainers' faces the same names.

Places are against the head, its own motion taken out; lengths are in widths of this trainer's mouth at rest; sideways is outwards on both sides."""
import numpy as np

GAP, UPPER, CORNERS_OUT, CORNERS_UP, BROWS, LIDS = 0, 1, [2, 4], [3, 5], [6, 7], [8, 9]      # the columns


def measure(names, rest, worlds):
    """names of the joints, rest [joint, 4, 4] and worlds [tick, joint, 4, 4] -> [tick, 10]"""
    at = {name: i for i, name in enumerate(names)}
    out = np.zeros((len(worlds), 10))

    def still(joint):
        """what takes the motion of a joint out of all that hangs on it"""
        return rest[at[joint]] @ np.linalg.inv(worlds[:, at[joint]])

    def calm(joint):
        return rest[at[joint], :3, 3]

    def moved(free, joint):
        return (free @ worlds[:, at[joint]])[:, :3, 3]

    lower, upper = (still(name if name in at else 'Head') for name in ('LowerHead', 'UpperHead'))
    wide = np.linalg.norm(calm('LSideLip') - calm('RSideLip'))
    lip = moved(lower, 'UpperLip')
    out[:, GAP] = ((lip - moved(lower, 'LowerLip'))[:, 1] - (calm('UpperLip') - calm('LowerLip'))[1]) / wide
    out[:, UPPER] = (lip - calm('UpperLip'))[:, 1] / wide
    left = np.sign(calm('LSideLip')[0] - calm('RSideLip')[0])
    for k, (side, outwards) in enumerate((('L', left), ('R', -left))):
        way = (moved(lower, side + 'SideLip') - calm(side + 'SideLip')) / wide
        out[:, CORNERS_OUT[k]], out[:, CORNERS_UP[k]] = way[:, 0] * outwards, way[:, 1]
        out[:, LIDS[k]] = 1
        lids = side + 'UpperEyelidB', side + 'LowerEyelidB'
        if lids[0] in at:
            eye = still(side + 'Eye')
            out[:, LIDS[k]] = np.linalg.norm(moved(eye, lids[0]) - moved(eye, lids[1]), axis=-1) / np.linalg.norm(calm(lids[0]) - calm(lids[1]))
    brows = sorted((name for name in at if 'Eyebrow' in name), key=lambda name: abs(calm(name)[0]))
    if brows:
        up, half = [(moved(upper, name) - calm(name))[:, 1] / wide for name in brows], len(brows) // 2
        out[:, BROWS[0]], out[:, BROWS[1]] = np.mean(up[:half], 0), np.mean(up[half:], 0)
    return out.astype('f4')
