"""How the eyes of a finished model are when they are shut: where its lids are, which of its parts are seen, and where the pictures of
its eyes are. The lids go where the look's own game has them in the middle of its blink; a look without such a blink has them where the
finished model's wait shuts them, if it does."""
import struct

import numpy as np

import blink
import measure
import model as hsd
import packs
import shapes
import sword

NEAR = .02                  # a joint that moves by this much of the model's length has moved as far as one that turns by .35
SEEN = 10                   # the track that says how much of a part is seen
SIDEWAYS, UP = 2, 3         # the tracks that move a picture
# a joint's tracks, by the place of their number in a pose: size, turn, place
COLUMNS = {first + i: column + i for column, first in ((0, hsd.J_SCAX), (3, hsd.J_ROTX), (6, hsd.J_TRAX)) for i in range(3)}


def values(track, frames, end):
    return np.array([hsd.track_value(track, min(float(f), end)) for f in frames])


class Look:
    """What this needs of a finished model: its joints, its wait, and the first of the motions that only set its eyes' pictures"""

    def __init__(self, data):
        self.data = data
        self.reader = packs.reader(data)
        joints = self.reader.model.joints
        self.names = [j.name or '' for j in joints]
        self.still = np.array([[*j.scale, *j.rot, *j.pos] for j in joints])
        self.wait = self.motion(measure.split(data)[2])
        self.eyes = self.motion(struct.unpack_from('>i', data, 0x18)[0])
        self.lids = [i for i, name in enumerate(self.names) if blink.LID.search(name) and 'mesh' not in name]
        self.unit = NEAR * max(1e-6, float(np.ptp(self.still[:, 6:9], axis=0).max()))

    def motion(self, index):
        """one motion of the file (an empty one when it has none of this number)"""
        r, found = self.reader, hsd.Animation()
        trees = struct.unpack_from('>4I', r.d, r.u32(r.u32(r.arc.public['scene_data'])))
        for tree, read in ((trees[1], r.read_animjoint), (trees[2], r.read_matanimjoint)):
            if index >= 0 and tree and all(r.u32(tree + 4 * i) for i in range(index + 1)):
                read(r.u32(tree + 4 * index), [0], found)
        return found

    def poses(self, motion, joint, frames):
        """(frames, 9): size, turn and place of a joint in a motion"""
        out = np.empty((len(frames), 9))
        out[:] = self.still[joint]
        moved = motion.joints.get(joint)
        for track in moved.tracks if moved else ():
            if track.keys and track.kind in COLUMNS:
                out[:, COLUMNS[track.kind]] = values(track, frames, moved.end)
        return out


def surfaces(motion, frames):
    """{(joint, part): {SEEN: values, (picture, track): values}} of everything a motion changes on the model's surface"""
    found = {}
    for joint, parts in motion.materials.items():
        for part, changes in enumerate(parts):
            row = {}
            for track in changes.aobj.tracks if changes.aobj else ():
                if track.kind == SEEN and track.keys:
                    row[SEEN] = (1 - values(track, frames, changes.aobj.end)).astype(np.float32)
            for picture in changes.texanims:
                for track in picture.aobj.tracks if picture.aobj else ():
                    if track.keys:
                        row[picture.tex_id, track.kind] = values(track, frames, picture.aobj.end).astype(np.float32)
            if row:
                found[joint, part] = row
    return found


def runs(frames, gap):
    """frames as stretches without a hole wider than `gap`"""
    return np.split(frames, np.nonzero(np.diff(frames) > gap)[0] + 1)


def middle(stretch):
    return int(stretch[0] + stretch[-1] + 1) // 2


def pictures_of(row):
    """the tracks of a part that belong to its pictures"""
    return {track: x for track, x in row.items() if track != SEEN}


def swapped(surface, shut, blinks):
    """{(joint, part): seen} of the parts that the wait swaps for the time of its blink. What glows up and down is no eye.
    shut: the wait's shut frame, when it moves its lids (blinks)"""
    found = {}
    for place, row in surface.items():
        if SEEN not in row:
            continue
        seen, x = row[SEEN] > .5, row[SEEN]
        if seen.all() or not seen.any() or ((x > .03) & (x < .97)).any():
            continue
        other = np.nonzero(seen != seen[0])[0]
        times = runs(other, 1)
        if len(other) < .4 * len(seen) and all(len(t) < 24 for t in times) and (
                not blinks or any(t[0] - 4 <= shut <= t[-1] + 4 for t in times)):
            found[place] = int(not seen[0])
    return found


def shown(look, source, lids_known, parts):
    """adds to `parts` those that the source's blink (or its sleep, when that is all there is) shows otherwise than the wait begins"""
    blinking, asleep = source.blinking(), source.asleep
    matched = shapes.match(look.data, source)

    def of_eyes(name, material):
        return blink.PART.search(name) or blink.PART.search(material or '') or source.swaps(name)
    # (a sleep that shows another body says nothing about the eyes of this one)
    other_body = any(name in asleep and not of_eyes(name, material) and (seen > .5) != asleep[name]
                     for _, name, material, seen, _ in matched)
    first = blinking if lids_known or other_body or not asleep else asleep
    for place, name, material, seen, sure in matched:
        if not of_eyes(name, material):
            continue
        says = first if name in first else asleep if name in asleep and not other_body else blinking
        if name not in says or sure < .03 and (place in parts or (seen > .5) != says[name]):
            continue
        if (seen > .5) != says[name] or place in parts:
            parts[place] = int(says[name])


def pictures(look, surface):
    """[(joint, code, value)]: the pictures that the model's own first set of eye pictures moves (nothing else is an eye), where the
    wait has them in the middle of its blink, or else where that set leaves them"""
    motion = look.eyes
    end = measure.anim_end(motion) or max((p.aobj.end for parts in motion.materials.values() for part in parts for p in part.texanims
                                           if p.aobj), default=0)
    found = []
    for (joint, part), row in sorted(surfaces(motion, np.linspace(0, end, 9)).items()):
        waiting = pictures_of(surface.get((joint, part), {}))
        moved = np.nonzero(np.any([np.abs(x - x[0]) > 1e-3 for x in waiting.values()], axis=0))[0] if waiting else ()
        frame = middle(runs(moved, 3)[0]) if len(moved) else None
        for (picture, track), x in sorted(pictures_of(row).items()):
            if track in (SIDEWAYS, UP):
                x = waiting[picture, track][frame] if frame is not None and (picture, track) in waiting else x[-1]
                found.append((joint, part | picture << 12 | (track - 1) << 14, float(x)))
    return found


def of(look, source):
    """({joint: its shut pose}, {(joint, part): seen}, [(joint, code, value)] of the pictures)"""
    frames = np.arange(int(measure.anim_end(look.wait)) + 1)
    waiting = {i: look.poses(look.wait, i, frames).astype(np.float32).astype(float) for i in look.lids}
    away = {i: blink.apart(x, x[:1], look.unit) for i, x in waiting.items()}
    blinks = [x for x in away.values() if x.max() > .02]
    shut = 0
    if blinks:
        away = sum(blinks)
        shut = middle(runs(np.nonzero(away >= .85 * away.max())[0], 6)[0])
    lids, places = {}, {name: i for i, name in enumerate(look.names)}
    if source and look.names[0].split('_')[0] == source.model.split('_')[0]:
        lids = {places[name]: pose for name, pose in zip(source.bones, source.shut if source.bones else ()) if name in places}
    known = bool(lids)
    if known or blinks:
        lids = {**{i: x[shut] for i, x in waiting.items()}, **lids}
    surface = surfaces(look.wait, frames)
    parts = swapped(surface, shut, bool(blinks))
    if source and source.changing:
        shown(look, source, known, parts)
    return lids, parts, pictures(look, surface)


def by_hand(look, row):
    """the same three for a look whose game has no blink for it, but whose own motions or whose game's sleep hold the shut eye"""
    lids, places = {}, {name: i for i, name in enumerate(look.names)}
    if 'motion' in row:
        motion = look.motion(row['motion'])
        lids = {i: look.poses(motion, i, [row['frame']])[0] for i in look.lids}
    elif 'asleep' in row:
        game, name, clip = row['asleep']
        found = blink.Source(game, name).poses(clip)
        lids = {places[bone]: np.round(found[bone][0], 4) + 0. for bone in row['bones']}
    moved = [(joint, part | track - 1 << 14, float(x)) for joint, part, *place in row.get('pictures', ())
             for track, x in zip((SIDEWAYS, UP), place)]
    return lids, {(joint, part): seen for joint, part, seen in row.get('parts', ())}, moved


def of_sword(look, row):
    """{joint: its pose} of the bones that Sword's own blink has elsewhere in its shut state than in its open one"""
    motion = sword.read_motion(blink.reader('sword', row['sword'])(row['sword'] + '_eye01.gfbanm'))
    lids, places = {}, {name: i for i, name in enumerate(look.names)}
    for name, bone in motion['bones'].items():
        if name not in places:
            continue
        still = look.still[places[name]]
        first, shut = [np.array([t[min(f, len(t) - 1)][1] if t else np.nan for t in bone['tracks']]) for f in (0, row['frame'])]
        for pose in (first, shut):
            pose[6:9] *= blink.SCALE
        if np.nanmax(np.abs(shut - first)) > .01:
            lids[places[name]] = np.where(np.isnan(shut), still, shut)
    return lids
