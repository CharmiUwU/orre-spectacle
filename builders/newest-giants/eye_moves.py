"""Eyes and mouths that move as in Sword's own clips.

The first conversion moved the eyes' sheets by rows alone (never angry, never hurt), in the drawn out hurt at another time than the
body, and left the painted mouths still."""
import struct

import numpy as np

import edit
import joint_turns
import keys
import places
import replace
import sword_clips
import swordfix
from paint import Painting, differ
from swordfix import grown

ACROSS, DOWN = 2, 3                    # (kinds of tracks)
KEYS = 'ColorUVTranslateU', 'ColorUVTranslateV'
FORM = 0x66                            # (signed bytes of 1/64)
MOTIONS = 8                            # (idle, the four motions, three blinks)


def body_time(giant, motion):
    """(clip, the frame of it that the body shows at every frame of a motion), measured on the joints. A hurt is a short clip
    drawn out, which lingers and rocks about its strongest pose: there the furthest frame reached so far counts, so that no
    eye flickers while the body rocks"""
    if motion not in giant.times:
        name = sword_clips.clip_of(giant.source.name, motion)
        clip = sword_clips.joints(giant.source.name, name)
        time, last, step = joint_turns.shown(giant.model, giant.model.animations[motion], clip)[0], clip[1] - 1, clip[2] / 30.0
        even = np.arange(len(time)) * step
        if np.median(np.abs(time - even)) < .3:
            time = np.minimum(even, last)
        else:
            time = np.maximum.accumulate(np.array([np.median(time[max(0, f - 1):f + 2]) for f in range(len(time))]))
            time[-1] = last
        giant.times[motion] = name, time / step
    return giant.times[motion]


def _materials(giant, motion):
    """{(joint, number of a part on it): the place of what a motion does to the part's material}"""
    nodes = edit.nodes(giant, edit.MATERIALS, motion)
    return {(j, k): at for j, node in enumerate(nodes) for k, at in enumerate(giant.chain(giant.u32(node + 8), 0))}


def _tracks(giant, motion):
    """{(joint, number of a part on it): {ACROSS, DOWN: the place of the track}} of the parts whose picture a motion moves"""
    out = {}
    for key, at in _materials(giant, motion).items():
        moved = giant.u32(at + 8)
        moved = giant.u32(moved + 8) if moved else 0
        if moved:
            out[key] = {giant.data[f + 12]: f for f in giant.chain(giant.u32(moved + 8), 0)}
    return out


def give_mouths_tracks(giant):
    """tracks for the mouths that Sword's clips move and the first conversion left still, in every motion that moves the eyes,
    all at rest (follow_clips() fills them): in the idle too, so that the mouth is shut again after a motion, and in the
    blinks, because the game starts all of a model's picture tracks again for each. -> the materials"""
    info, old, done = giant.source.info, giant.look.reader, set()
    motions = range(min(MOTIONS, len(giant.model.animations)))
    tracks, materials = [_tracks(giant, q) for q in motions], [_materials(giant, q) for q in motions]
    clips = [sword_clips.clip_of(giant.source.name, q) for q in sword_clips.MOTIONS]
    for part in giant.pairs:
        n, key = part.source.material, (part.mesh.joint, part.number)
        if 'outh' not in n or not info.steps(n) or any(key in t for t in tracks):
            continue
        place = info.look(n)['C']
        if not any(abs(v - place[2 + x]) > 1e-3 for c in clips for x in (0, 1) for _f, v in info.keys(c, n, KEYS[x]) or ()):
            continue
        texture = giant.u32(giant.picture_object(part) + 8)
        for q in motions:                                # (the head of the tracks as an eye has it there)
            like = old.u32(old.u32(next(m for m in materials[q].values() if old.u32(m + 8)) + 8) + 8)
            end, start = old.f32(like + 4), bytes(old.d[old.u32(like + 8) + 8:old.u32(like + 8) + 12])
            rest = [keys.held([float(part.texture.trans[x])] * (int(round(end)) + 1)) for x in (0, 1)]
            rows = [struct.pack('>II4s4BI', 0, len(rest[x]), start, ACROSS + x, FORM, 0, 0, 0) for x in (0, 1)]
            at = giant.add(struct.pack('>5I2H', 0, texture, 0, 0, 0, 0, 0) + struct.pack('>IfII', old.u32(like), end, 0, 0)
                           + b''.join(rows + rest))
            for pointer, to in ((materials[q][key] + 8, at), (at + 8, at + 0x18), (at + 0x20, at + 0x28), (at + 0x28, at + 0x3C),
                                (at + 0x38, at + 0x50), (at + 0x4C, at + 0x50 + len(rest[0]))):
                giant.point(pointer, to)
        done.add(n)
    return done


def follow_clips(giant):
    """in the two attacks, the hurt and the faint the eyes and mouths are, at every frame, those of the clip's frame that the
    body shows: rows and columns of their sheets. The blinks of the idle stay.
    -> (the materials that move otherwise now, those of them that move across)"""
    info, written, changed, sideways = giant.source.info, {}, set(), set()
    tracks = {q: _tracks(giant, q) for q in sword_clips.MOTIONS}
    for part in giant.pairs:
        n, key, t = part.source.material, (part.mesh.joint, part.number), part.texture
        if not info.steps(n) or not all(key in found for found in tracks.values()):
            continue
        (a, _b, c, _d), _miss = giant.fit(part)
        place, scales = info.look(n)['C'], (t.repeat_s / t.scale[0], t.repeat_t / t.scale[1])
        rounds = [{1: 1.0, 2: 2.0}[wrap] / scale for wrap, scale in zip((t.wrap_s, t.wrap_t), scales)]
        for q, found in tracks.items():
            clip, time = body_time(giant, q)
            u, v = (np.array([swordfix.stepped(info.keys(clip, n, name), f + .03) for f in time]) for name in KEYS)
            to = np.stack([(u - place[2]) / a / scales[0], -(v - place[3]) / c / scales[1]], 1)
            for x in (0, 1):                             # (what does not fit into the keys: less by whole rounds of the picture)
                to[:, x] = np.where(np.abs(to[:, x]) >= 1.98, np.mod(to[:, x], rounds[x]), to[:, x])
            to = np.round(to * 64) / 64
            was = [giant.look.shift(part.mesh, part.number, q, f) for f in range(len(time))]
            was = np.array([[w[x] - t.trans[x] for x in (0, 1)] for w in was])
            moved = False
            for x in (0, 1):
                if not (np.abs((to[:, x] - was[:, x] + rounds[x] / 2) % rounds[x] - rounds[x] / 2) > .01).any():
                    continue
                new, track = keys.held([float(z + t.trans[x]) for z in to[:, x]]), found[key][ACROSS + x]
                if new not in written:
                    written[new] = giant.add(new, 1)
                giant.set(track + 4, len(new))
                giant.set(track + 16, written[new])
                giant.data[track + 13] = FORM
                moved = True
            if moved:
                changed.add(n)
                if (np.abs(to[:, 0] - was[:, 0]) > .01).any():
                    sideways.add(n)
    return changed, sideways


def paint_new_places(giant, n, before):
    """the places of a sheet that no motion showed before (an eye's second column), painted as the rest if they are not; what
    was read `before` stays"""
    part = giant.made_of(n)[0]
    lit = giant.model.materials[part.mesh.material].rendermode & replace.LIT
    painting = Painting(giant, part.texture.image, [n], {n: {'lamp': not lit}})
    now, far = painting.covers[n] & ~grown(before, 2), differ(painting.new, painting.old)
    if far[now].mean() > max(8, 1.5 * far[painting.covers[n] & before].mean()):
        own = painting.own & grown(now, 3) & ~grown(before, 1)
        replace.change(giant, part.texture.image, np.where(own[:, :, None], painting.new, painting.old), own)


def follow(giant, wanted):
    """-> the giant with eyes and mouths that move as in Sword"""
    first = giant
    lying = [n for n, how in wanted.items() if 'outh' in n and how.get('align')]
    if lying:                                            # (the picture must hold the whole sheet, not the one mouth twice)
        replace.align(giant, lying)
        giant = giant.again()
    mouths = give_mouths_tracks(giant)
    if mouths:
        giant = giant.again()
    changed, sideways = follow_clips(giant)
    if changed:
        giant = giant.again()
        for n in sorted((sideways | changed & mouths) - set(wanted)):
            parts = first.made_of(n)
            image = first.model.images[parts[0].texture.image]
            paint_new_places(giant, n, places.cover(first, parts, image.width, image.height))
    return giant
