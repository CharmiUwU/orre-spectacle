"""The body motions of the signature Z-Moves on the newest looks' own skeletons.

z-body-4 moves the rigs of Ultra Sun.  The newer games kept the rest poses of these rigs, under other names and in another order, and put
joints in for the faces.  A joint of a look that stands where one of the rig does moves as that one: new = old pose x inverse old rest x new
rest.  Any other (eyelids, jaws, eyebrows, places for effects) stays to its parent as in the first picture of the look's own idle, so eyes
stay open and mouths as they are."""
import json
from pathlib import Path
import struct

import numpy as np

import battle
import hsd_read
import hsdpose
import measure
import zbody

# {look: a folder of the newest tree, move, species and form of the rig, mark of the row (2: the torn disguise)}.  What has the same joints
# plays the same row: the females of Pikachu and Eevee, and all of Pikachu's caps
USERS = json.loads((Path(__file__).resolve().parent / 'users.json').read_text())
KEPT = 9, 26, 27, 28, 29                         # rows of z-body-4: Ultra Necrozma, and XD's own Pikachu, Eevee, Snorlax and Mew

# Midnight Lycanroc's own script ends its leap after 16 of the motion's 20 frames, Midday's plays them all.  The player has one camera and
# one way for a move, Midday's: so the first frames of its shots, and the end, are Midday's too
MIDNIGHT, SHOTS = (745, 1), [0, 140, 204, 240, 260, 345, 390, 419, 484, 511, 551, 700]
NO_JOINTS = 'lod_group', 'lod0', 'lod1', 'lod2', 'lod3', 'sorting_group', 'var_'
MIMIKYU, FLAT, DROP, RIM_DROP = 778, .3, -.27, -.12        # (its cloth: the hips' height against their width; the rest as shares of their size)


def full(a):
    """3 x 4 matrices as 4 x 4"""
    out = np.zeros((*a.shape[:-2], 4, 4))
    out[..., :3, :], out[..., 3, 3] = a, 1
    return out


class Rig:
    """a skeleton of Ultra Sun in the order of the file's rows"""

    def __init__(self, species, form):
        skeleton = battle.gfmodel.read_gfmodel(battle.rom.read_pokemon_slot(species, form)['model_pc'][0])['skeleton']
        self.bones, self.parents = zbody.order_bones(skeleton)
        self.names = [b['name'] for b in self.bones]
        rest = zbody.sample(self.bones, self.parents, dict(frames=1, bones={}), 1)[0]
        self.rest = full(rest.astype(float).round(6))

    def midnight(self, move):
        """the retimed motion"""
        shots = [r.i(1) for r in battle.selected(zbody.alternate[move, *MIDNIGHT])[1] if r.command == 15 and r.i(0) == 0]
        return np.concatenate([zbody.sample(self.bones, self.parents, battle.gfmotion.read_gfmotion(battle.asset(shot)), end - first)
                               for first, end, shot in zip(SHOTS[:-1], SHOTS[1:], shots, strict=True)])


class Look:
    """the joints of a finished look"""

    def __init__(self, path):
        archive, _, idle = measure.split(path.read_bytes())
        model = hsd_read.Reader(archive).read(True)
        self.names, self.parents = [j.name or '' for j in model.joints], np.array([j.parent for j in model.joints], '<i4')
        self.rest, self.idle = (full(hsdpose.pose(model, motion, 0)) for motion in (None, model.animations[idle]))


def no_joint(name):
    return name.startswith(NO_JOINTS) or 'mesh' in name or name.lower().endswith('skin') or 'vrivis' in name.lower()


def side(name):
    """1 left, -1 right, 0 neither"""
    return next((way for way, word in ((1, 'left_'), (-1, 'right_')) if name.startswith(word) or name[:1] == word[0].upper() and name[1:2].isupper()), 0)


def pairs(rig, look):
    """for each joint of the look the one of the rig that stands there, or None: at most .3 % of the rig's size away, and under the same parent
    where there are several"""
    old, new = rig.rest[:, :3, 3], look.rest[:, :3, 3]
    near = .003*float((old.max(0) - old.min(0)).max())
    apart = np.linalg.norm(old[:, None] - new[None], axis=2)
    left, out = [i for i, name in enumerate(rig.names) if i and not no_joint(name)], [0] + [None]*(len(new) - 1)
    for j in range(1, len(new)):
        parent = out[look.parents[j]]
        if no_joint(look.names[j]) or parent is None:
            continue
        there = [i for i in left if apart[i, j] <= near and side(rig.names[i])*side(look.names[j]) >= 0]
        there = [i for i in there if rig.parents[i] == parent] or there
        if there:
            out[j] = min(there, key=lambda i: (round(apart[i, j]/near, 1), i))
            left.remove(out[j])
    return out


def cloth(pose, look):
    """Let's Snuggle Forever stretches Mimikyu's hips 17 times.  The newer skin's black lining hangs on them otherwise than the cloth over it
    and came up through the cloth.  While they are more than 2 to 4 times their size (never else) the hips are flatter and lower and the
    cloth's rim a little lower."""
    hips, rim = look.names.index('hips'), [i for i, name in enumerate(look.names) if name.startswith('skirt_')]
    out, back = pose.copy(), np.linalg.inv(look.rest[hips])
    for f in range(len(pose)):
        moved = pose[f, hips] @ back
        size = np.linalg.norm(moved[:3, :3], axis=0).min()
        share = np.clip((size - 2)/2, 0, 1)
        share = share*share*(3 - 2*share)
        if share <= 0:
            continue
        u, _, v = np.linalg.svd(moved[:3, :3])
        up = (u @ v)[:, 1]*size*share
        flat = np.eye(4)
        flat[:3, :3] = moved[:3, :3] @ np.diag([1, 1 - (1 - FLAT)*share, 1])
        flat[:3, 3] = pose[f, hips, :3, 3] + up*DROP - flat[:3, :3] @ look.rest[hips][:3, 3]
        out[f, hips] = flat @ look.rest[hips]
        out[f, rim, :3, 3] += up*RIM_DROP
    return out


def carried(old, rig, look):
    """the rig's poses (frames, joints, 3, 4) on the look's joints"""
    old, back, on = full(old.astype(float)), np.linalg.inv(rig.rest), pairs(rig, look)
    out = np.empty((len(old), len(on), 4, 4))
    for j, parent in enumerate(look.parents):
        if parent < 0:
            out[:, j] = np.eye(4)
        elif on[j] is not None:
            out[:, j] = old[:, on[j]] @ (back[on[j]] @ look.rest[j])
        else:
            above, own = (look.idle[parent], look.idle[j]) if abs(np.linalg.det(look.idle[parent])) > 1e-9 else (look.rest[parent], look.rest[j])
            out[:, j] = out[:, parent] @ (np.linalg.inv(above) @ own if abs(np.linalg.det(above)) > 1e-9 else np.eye(4))
    return out


def rows(base, looks):
    """[(move, species, parents, poses, mark)] of the new file.  base: z-body-4;  looks: the folder of the looks"""
    old = zbody.read(base)
    out = [old[i] for i in KEPT]
    for user in USERS:
        move, species, form = user['move'], user['species'], user['form']
        rig, look = Rig(species, form), Look(looks / user['look'] / 'model.pkx')
        pose = next(r[3] for r in old if r[:2] == (move, species) and np.array_equal(r[2], rig.parents))
        if (species, form) == MIDNIGHT:
            pose = rig.midnight(move)
        pose = carried(pose, rig, look)
        if species == MIMIKYU:
            pose = cloth(pose, look)
        out.append((move, species, look.parents, pose[:, :, :3].astype('<f4'), user.get('mark', 0)))
    return out


def file(table):
    """such rows as a file; what is the same is there once"""
    at = 32 + 32*len(table)
    head, body, places = bytearray(struct.pack('<4s7I', b'ZBP1', 1, len(table), 32, 0, 0, 0, 0)), [], {}
    for move, species, parents, pose, mark in table:
        data = parents.astype('<i4').tobytes() + pose.astype('<f4').tobytes()
        if data not in places:
            places[data] = at
            at += len(data)
            body.append(data)
        head += struct.pack('<8I', move, len(parents), len(pose), places[data], places[data] + 4*len(parents), species, mark, 0)
    struct.pack_into('<I', head, 16, at)
    return b''.join([head, *body])
