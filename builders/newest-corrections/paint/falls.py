"""Give a finished model the faint of another conversion of the same look.

Only the tracks of that motion are taken over, added at the end of the file's data. Joints, meshes, pictures and all
other motions stay byte for byte: other tables know a model by them."""
import struct

from archive import Arc, a32, nodes
from tools.common import require

FAINT = 0xD0 * 10 + 0x90             # behind the archive: the number of the motion that is played for a faint


def opened(data):
    """a model file's archive, where its list of motions stands, and what follows the archive"""
    size = struct.unpack_from('>I', data)[0]
    archive = Arc(data[0x40:0x40 + size])
    names = (archive.npub + archive.next) * 8
    scene = next(at for at, name in struct.iter_unpack('>2I', archive.tail[:archive.npub * 8])
                 if archive.tail[names + name:].startswith(b'scene_data\0'))
    return archive, archive.u(archive.u(archive.u(scene)) + 4), data[0x40 + a32(size):]


def copied(target, source, at):
    """add a joint's tracks from another archive; returns where they start"""
    flags, end, track, _ = struct.unpack_from('>IfII', source.d, at)
    start = target.add(struct.pack('>IfII', flags, end, 0, 0))
    link = start + 8
    while track:
        following, length, first, kind, value, slope, pad, keys = struct.unpack_from('>IIfBBBBI', source.d, track)
        data = target.add(bytes(source.d[keys:keys + length]))
        entry = target.add(struct.pack('>IIfBBBBI', 0, length, first, kind, value, slope, pad, 0))
        target.pointer(entry + 16, data)
        target.pointer(link, entry)
        link, track = entry, following
    return start


def give(old, new):
    """the model file `old` with the faint of `new`"""
    target, motions, behind = opened(old)
    source, other_motions, other_behind = opened(new)
    faint = struct.unpack_from('>I', behind, FAINT)[0]
    require(faint == struct.unpack_from('>I', other_behind, FAINT)[0], 'The two conversions have other motions')
    joints = nodes(target, target.u(motions + 4 * faint), [])
    other_joints = nodes(source, source.u(other_motions + 4 * faint), [])
    require(len(joints) == len(other_joints), 'The two conversions have other joints')
    for joint, other in zip(joints, other_joints):
        tracks = source.u(other + 8)
        if tracks:
            target.pointer(joint + 8, copied(target, source, tracks))
        elif target.u(joint + 8):
            target.w(joint + 8, 0)
            target.rel.remove(joint + 8)
            target.set.discard(joint + 8)
    archive = target.out()
    head = bytearray(old[:0x40])
    struct.pack_into('>I', head, 0, len(archive))
    return bytes(head) + archive + bytes(a32(len(archive)) - len(archive)) + behind
