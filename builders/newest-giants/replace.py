"""New pictures put into a giant, and what its materials say about them."""
import struct

import numpy as np

import texels

CUT = bytes((0x31, 0, 0, 0, 1, 1, 0, 3, 3, 4, 0, 7))           # (how a part is laid on what is behind it: clear texels left out,
SEE_THROUGH = bytes((0x11, 0, 0, 0, 1, 4, 5, 3, 3, 4, 0, 7))    # mixed by its opacity,
ADDED = bytes((0x11, 0, 0, 0, 1, 4, 1, 3, 3, 4, 0, 7))          # its light added)
LIT = 4                                                         # (a material's bit: the game's light falls on it)
HAS_LATE, HAS_LATE_BELOW = 1 << 19, 1 << 29                     # (a joint's bits: it, or one below it, has parts drawn after the solid ones)


def _numbers(giant, materials):
    """the numbers of our materials that are Sword's `materials`"""
    return sorted({p.mesh.material for n in materials for p in giant.made_of(n)})


def change(giant, picture, new, own):
    """a picture back into its place where something of `own` changed"""
    blocks(giant, picture, new, (new != giant.look.picture(picture)).any(2) & own)


def blocks(giant, picture, new, on):
    """a picture back into its place: only the blocks of 4x4 texels that hold one of `on`. Two pictures may share their bytes: the
    second one gets bytes of its own where it is to differ"""
    image, entry = giant.model.images[picture], giant.picture_at[picture]
    at, w, h = giant.u32(entry), image.width, image.height
    packed = np.frombuffer(texels.cmpr(new), np.uint8).reshape(-1, 8)
    x, y = texels.order(w, h)
    changed = np.zeros(((h + 7) // 8 * 8, (w + 7) // 8 * 8), bool)
    changed[:h, :w] = on
    touched = np.logical_or.reduce([changed[y + p, x + q] for p in range(4) for q in range(4)])
    out = np.frombuffer(bytes(giant.start.d[at:at + len(packed) * 8]), np.uint8).reshape(-1, 8).copy()
    out[touched] = packed[touched]
    out, written = out.tobytes(), giant.written.setdefault(at, {})
    if not written:
        giant.data[at:at + len(out)] = out
        written[out] = at
        return
    if out not in written:
        written[out] = giant.add(out, 32)
    giant.set(entry, written[out])


def enlarge(giant, picture, new):
    """a picture of another size than there was"""
    entry = giant.picture_at[picture]
    giant.set(entry, giant.add(texels.cmpr(new), 32))
    struct.pack_into('>HH', giant.data, entry + 4, new.shape[1], new.shape[0])


def late(giant, joint):
    """the game visits a joint for the see-through round only when it and all above it say so"""
    at = giant.joint_at[joint] + 4
    giant.set(at, giant.u32(at) | HAS_LATE)
    while joint >= 0:
        at = giant.joint_at[joint] + 4
        giant.set(at, giant.u32(at) | HAS_LATE_BELOW)
        joint = giant.model.joints[joint].parent


def soften(giant, picture, new, materials, most):
    """a picture with soft edges, of a part that shines by itself: without steps in its opacity, its part drawn after the solid ones"""
    while max(new.shape[:2]) > most:
        new = texels.half(new)
    entry = giant.picture_at[picture]
    giant.set(entry, giant.add(texels.rgba8(new), 32))
    struct.pack_into('>HHI', giant.data, entry + 4, new.shape[1], new.shape[0], texels.RGBA8)
    numbers = _numbers(giant, materials)
    for number in numbers:
        at = giant.material_at[number]
        blending = giant.u32(at + 0x14)
        giant.data[blending:blending + len(SEE_THROUGH)] = SEE_THROUGH
        giant.set(at + 4, 0x60002011)
    for mesh in giant.model.meshes:
        if mesh.material in numbers:
            late(giant, mesh.joint)


def unlit(giant, materials):
    """the game's own light no longer falls on parts that shine by themselves"""
    for number in _numbers(giant, materials):
        at = giant.material_at[number] + 4
        giant.set(at, giant.u32(at) & ~LIT)


def cut_out(giant, materials):
    """a material that says nothing about it draws its clear texels as well: what Sword cuts out is cut out here too"""
    for number in _numbers(giant, materials):
        at = giant.material_at[number] + 0x14
        if not giant.u32(at):
            giant.point(at, giant.add(CUT))


def align(giant, materials):
    """a part whose picture no motion moves, but which lies half a picture off: it mirrors where Sword's does"""
    for part in giant.pairs:
        if part.source.material not in materials or len(giant.shifts(part)) > 1:
            continue
        (a, b, _c, _d), _miss = giant.fit(part)
        place, t = giant.source.info.look(part.source.material)['C'], part.texture
        scale = place[0] * a
        start = place[0] * (b - place[2]) + place[4]     # (Sword's place at the converted 0)
        off = start / scale - round(start / scale)
        across = t.trans[0] - off / (t.repeat_s / t.scale[0])
        struct.pack_into('>f', giant.data, giant.picture_object(part) + 0x28, across)
        t.trans = (across,) + tuple(t.trans[1:])
        giant.set_fit(part)
