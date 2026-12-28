"""Parts that Sword takes away and puts there during its clips: other eyelids, a guitar, blades, a longer tail, sparks.

The first conversion took the parts of the idle and left them on for good. Our models have the joints that carry such parts in
Sword (their names end in Skin; they are empty and stand still): the parts are hung there, those of ours that Sword takes away
as well as those that were left out, and a track shows and hides each joint as Sword's clips do."""
import struct

import numpy as np

import edit
import keys
import new_parts
import places
import replace
import shading
import sword_clips
import visibility
from eye_moves import body_time
from giant import EDGE
from paint import Painting
from swordfix import grown

SHOWN = 12                             # (kind of track)
HALVES = 0x87                          # (bytes of 1/128)
HIDDEN = 0x10                          # (a joint's bit)
# the first conversion painted Sword's reflection picture into this body: that of a new part is taken as it lies in this
# motion and frame, where the part shows
REFLECTED = {'pm0892_81_00': (4, 50)}


def _shown(giant):
    """{joint: (shown at rest, {motion: shown or not, at every frame}, its meshes)} of the joints whose parts a clip shows or
    hides. The frame of the clip is the one the body shows, so that a part changes with the pose it was made for"""
    source, times = giant.source, {q: body_time(giant, q) for q in sword_clips.MOTIONS}
    times[0] = sword_clips.IDLE, np.arange(int(round(giant.look.end(0))) + 1)
    tracks = {clip: visibility.gfbanm(sword_clips.content(source.name, clip))[0] for clip in {clip for clip, _t in times.values()}}
    out, meshes = {}, {}
    for mesh in source.meshes:
        meshes.setdefault(mesh.joint, []).append(mesh)
    for joint, own in meshes.items():
        rest, shown = bool((tracks[sword_clips.IDLE].get(joint) or [True])[0]), {}
        for q, (clip, time) in sorted(times.items()):
            v = tracks[clip].get(joint)
            shown[q] = [bool(v[min(len(v) - 1, int(t + .03))]) for t in time] if v else [rest] * len(time)
        if any(x != rest for v in shown.values() for x in v):
            out[joint] = rest, shown, own
    return out


def _alike(giant, n):
    """a part of ours whose material is Sword's `n` under another name (Grimmsnarl's hind leg), or None"""
    source, look = giant.source, giant.source.info.look(n)

    def same(m):
        other = source.info.look(m)
        return source.blend[m] == source.blend[n] and all(other[k] == look[k] for k in ('col', 'C', 'wc'))
    return next((p for p in sorted(giant.pairs, key=lambda p: p.index) if same(p.source.material)), None)


def _lent(giant, n, least):
    """a material that Sword's model has and ours lacks: a copy of one of ours, with a picture of its own (still empty) that
    lies as Sword's does. -> (its place, Sword's uv -> ours)"""
    source, info, look = giant.source, giant.source.info, giant.source.info.look(n)
    free = [p for p in sorted(giant.pairs, key=lambda p: p.index)
            if source.blend[p.source.material] == source.blend[n] and not info.steps(p.source.material) and p.texture is not None]

    def lies(part):
        other = info.look(part.source.material)
        return np.allclose(other['C'], look['C']) and other['wc'] == look['wc']
    like = next((p for p in free if lies(p)), None)
    material = new_parts.copy(giant, giant.place(like or free[0]), 0x18, (8, 12, 16, 20))
    texture = new_parts.copy(giant, giant.u32(material + 8), 0x5C, (0x4C, 0x50, 0x54, 0x58))
    giant.point(texture + 4, 0)
    giant.point(material + 8, texture)
    if like:
        place = new_parts.placing(giant, like)
    else:
        new_parts.lay(giant, texture, (1, 1), (0, 0), tuple(EDGE[x] for x in look['wc']))
        place = new_parts.plain_placing(look['C'])
    h, w = source.plain.rgba(n, 'Col0Tex').shape[:2]
    w, h = (max(least, min(512, x)) for x in (w, h))
    entry = new_parts.copy(giant, giant.u32(texture + 0x4C), 0x18, (0,))
    at = giant.add(bytes(w * h // 2), 32)
    struct.pack_into('>2H2I2f', giant.data, entry + 4, w, h, 14, 0, 0.0, 0.0)
    giant.point(entry, at)
    giant.point(texture + 0x4C, entry)
    return material, place


class _Materials:
    """what new parts are drawn with"""

    def __init__(self, giant):
        self.giant, self.by_name, self.by_material, self.lent = giant, {}, {}, {}
        for part in giant.pairs:
            self.by_name.setdefault(part.source.name, part)
            self.by_material.setdefault(part.source.material, part)

    def of(self, mesh):
        """(the part of ours that is this mesh or has its material, the material's place, Sword's uv -> ours)"""
        giant, n = self.giant, mesh.material
        like = self.by_name.get(mesh.name) or self.by_material.get(n) or _alike(giant, n)
        reflects = (mesh.name not in self.by_name and giant.source.name in REFLECTED
                    and giant.source.info.mats[n]['switches'].get('SphereMapEnable'))
        if like and not reflects:
            return like, giant.place(like), new_parts.placing(giant, like)
        if n not in self.lent:
            self.lent[n] = _lent(giant, n, 512 if reflects else 0)
        return like, *self.lent[n]


def _picture_motion(giant, node, like):
    """what a motion does to the picture of a part, for a new one like it: its place"""
    old = giant.look.reader.u32
    own = giant.chain(old(node + 8), 0)[like.number:like.number + 1] if like else []
    new = giant.add(bytes(16))
    for pointer in (4, 8, 12) if own else ():
        giant.point(new + pointer, old(own[0] + pointer))
    return new


def _show(giant, nodes, joint, seen):
    """a track that shows and hides a joint. seen: whether it is seen, at every frame"""
    old = giant.look.reader.u32
    like, track = next(old(node + 8) for node in nodes if old(node + 8)), keys.held([float(x) for x in seen], 128, 'B')
    at = giant.add(struct.pack('>IfII', old(like), giant.look.reader.f32(like + 4), 0, 0)
                   + struct.pack('>IIf4BI', 0, len(track), 0.0, SHOWN, HALVES, 0, 0, 0) + track)
    for pointer, to in ((at + 8, at + 16), (at + 32, at + 36), (nodes[joint] + 8, at)):
        giant.point(pointer, to)


def _hang_parts(giant, shown):
    """the parts of those joints on them, and off the joints they had"""
    ours, materials, gone = {j.name: k for k, j in enumerate(giant.model.joints)}, _Materials(giant), {}
    moves, pictures = edit.trees(giant, edit.JOINTS), edit.trees(giant, edit.MATERIALS)
    for name, (_rest, tracks, meshes) in shown.items():
        joint, parts, motions = ours[name], [], [[] for _ in pictures]
        for mesh in meshes:
            like, material, place = materials.of(mesh)
            parts.append(new_parts.add_mesh(giant, mesh.given, material, place))
            for new, nodes in zip(motions, pictures):
                new.append(_picture_motion(giant, nodes[like.mesh.joint] if like else 0, like))
            if mesh.name in materials.by_name:
                gone.setdefault(like.mesh.joint, set()).add(like.number)
        new_parts.hang(giant, joint, parts)
        for new, nodes in zip(motions, pictures):
            if any(giant.u32(at + pointer) for at in new for pointer in (4, 8, 12)):
                giant.link(nodes[joint] + 8, new, 0)
        for motion, seen in tracks.items():
            _show(giant, moves[motion], joint, seen)
    for joint, numbers in gone.items():                  # (the motion of a part's picture goes with it)
        for head, step in [(giant.joint_at[joint] + 0x10, 4)] + [(nodes[joint] + 8, 0) for nodes in pictures]:
            left = [at for i, at in enumerate(giant.chain(giant.look.reader.u32(head), step)) if i not in numbers]
            giant.link(head, left, step)


def _paint(giant, wanted):
    """the places of a picture that only the new parts read: painted as the rest, in their own shade (what a part of the idle
    reads stays)"""
    for n, picture in sorted({(p.source.material, p.texture.image) for p in giant.pairs if p.hidden}):
        if n in wanted:
            continue
        own = [p for p in giant.made_of(n) if p.texture.image == picture]
        image, before = giant.model.images[picture], [p for p in giant.readers(picture) if not p.hidden]
        how = {'lamp': not giant.model.materials[own[0].mesh.material].rendermode & replace.LIT}
        if before:
            had = places.cover(giant, before, image.width, image.height)
            now = places.cover(giant, [p for p in own if p.hidden], image.width, image.height) & ~grown(had, 1)
            if now.any():
                painting = Painting(giant, picture, [n], {n: how})
                texels = painting.own & grown(now, 3) & ~grown(had, 1)
                replace.change(giant, picture, np.where(texels[:, :, None], painting.new, painting.old), texels)
        else:                                            # (a picture of its own, with the reflection that the body has)
            rest, giant.normals = giant.normals, giant.look.skin(*REFLECTED[giant.source.name])[1]
            how['mirror'] = shading.reflection(giant, n, own, image.width, image.height)
            painting = Painting(giant, picture, [n], {n: how})
            giant.normals = rest
            replace.change(giant, picture, painting.new, np.ones((image.height, image.width), bool))


def put_in(giant, wanted):
    """-> the giant with the parts that Sword's clips show and hide"""
    shown = _shown(giant)
    if not shown:
        return giant
    _hang_parts(giant, shown)
    giant = giant.again({joint for joint, (rest, _tracks, _meshes) in shown.items() if not rest})
    _paint(giant, wanted)
    return giant.again()


def hide(giant):
    """the finished giant's bytes; the joints whose parts the idle does not show are hidden at rest"""
    for joint, at in zip(giant.model.joints, giant.joint_at):
        if joint.name in giant.hidden:
            giant.set(at + 4, giant.u32(at + 4) | HIDDEN)
    return giant.build()
