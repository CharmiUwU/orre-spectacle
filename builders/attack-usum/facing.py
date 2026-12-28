"""Joints that turn to the camera by themselves. A joint has a byte of flags in the model's own file:
  8   on glows, flashes and balls: its +z points to the camera, whatever way its parents are turned; a turn of its own comes on top
  4   on beams and pillars: it is turned so about its own y, which stays where it points
The batches on such a joint are marked (8000 or 4000 beside the joint's number), their corners put into the joint's own space, and the joint's own
turn and size, without its parents' turn, written into the table of the bones; the player does the rest. After props3ds.py, once."""
import struct

import numpy as np

import gfmotion
from joints import axis_angle, euler, movement, rig
from zbank import parts, rows, u32

FACES, STANDS = 8, 4
MARK = {FACES: 0x8000, STANDS: 0x4000}
CORNER = 40


def turning(cartridge, model, motion):
    """[(number of the joint, 8 or 4, how it stands at rest (4x4), its own turn at each tick (3x3) or None)]"""
    bones, moves, out = rig(cartridge, model), movement(cartridge, motion), []
    frames = moves.get('frames', 0)
    ticks = np.minimum(np.arange(2 * frames + 3) * .5, float(frames))

    def rest(name):
        m = np.eye(4)
        while name in bones:
            b, own = bones[name], np.eye(4)
            own[:3, :3] = euler(np.array([b['rotation']], float))[0] * np.array(b['scale'], float)
            own[:3, 3] = b['translation']
            m, name = own @ m, b['parent']
        return m
    for k, (name, b) in enumerate(bones.items()):
        flags, turn = b.get('flags', 0), None
        if not flags & (FACES | STANDS):
            continue
        if flags & FACES:
            move = moves.get('bones', {}).get(name)
            tracks = move['tracks'][3:6] if move else [[]] * 3
            half = bool(move and move['is_axis_angle'] and any(tracks))
            turns = np.array([gfmotion.evaluate_timeline(track, ticks, x) for track, x in zip(tracks, (0, 0, 0) if half else b['rotation'])], float).T
            turn = (axis_angle if half else euler)(turns)
            turn = None if np.abs(turn - np.eye(3)).max() < 1e-4 else turn.round(6)
        out.append((k, FACES if flags & FACES else STANDS, rest(name), turn))
    return out


def mark(part, joints):
    """the batches of a part (bytearray, or a view of one) on these joints -> how many"""
    ticks, bones, _, batches = struct.unpack_from('>4H', part, 0x20)
    first, _, table = struct.unpack_from('>3I', part, 0x30)
    poses = np.frombuffer(bytes(part[first:first + 48 * ticks * bones]), '>f4').reshape(ticks, bones, 3, 4).astype(float)
    moved, count = set(), 0
    for bone, way, rest, turn in joints:
        pose = poses[:, bone] @ rest
        if way == FACES:
            size = np.linalg.norm(pose[:, :, :3], axis=1)
            own = np.eye(3)[None] if turn is None else turn[np.minimum(np.arange(ticks), len(turn) - 1)]
            pose[:, :, :3] = own * size[:, None, :]
        poses[:, bone] = pose
        back = np.linalg.inv(rest)
        for batch in range(table, table + 16 * batches, 16):
            _, on, corners, offset, skins = struct.unpack_from('>HHIII', part, batch)
            if on != bone:
                continue
            if skins:
                raise ValueError('a whole skin on a joint that turns to the camera')
            if offset not in moved:
                moved.add(offset)
                for o in range(offset, offset + CORNER * corners, CORNER):
                    struct.pack_into('>3f', part, o, *(back[:3, :3] @ np.array(struct.unpack_from('>3f', part, o)) + back[:3, 3]))
            struct.pack_into('>H', part, batch + 2, bone | MARK[way])
            count += 1
    part[first:first + 48 * ticks * bones] = poses.astype('>f4').tobytes()
    return count


def treat(cartridge, data, models):
    """the bank of this folder (bytes) -> the same with these joints marked, how many batches lie on them
    models: {row: [(model, motion) of its parts]}"""
    out, done, count = bytearray(data), set(), 0
    for r in rows(data):
        if r[4] in done:
            continue
        done.add(r[4])
        block = memoryview(out)[r[4]:r[4] + r[5]]
        for i, (part, key) in enumerate(zip(parts(block), models[r[0]])):
            joints = turning(cartridge, *key)
            if joints:
                start = u32(block, u32(block, 12) + 4 * i)
                count += mark(block[start:start + len(part)], joints)
    return bytes(out), count
