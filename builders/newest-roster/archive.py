"""The archive inside a model file, opened for new tracks: they go behind its data, every other byte stays where it is."""
import struct

import hsd_read

HEAD = 0x40                             # the model file's own head, before the archive


def padded(n):
    return (n + 31) & ~31


class Archive:
    def __init__(self, blob):
        size, = struct.unpack_from('>I', blob)
        whole = blob[HEAD:HEAD + size]
        self.head, self.behind = blob[:HEAD], blob[HEAD + padded(size):]
        _, length, count = struct.unpack_from('>3I', whole)
        self.top = whole[:0x20]
        self.data = bytearray(whole[0x20:0x20 + length])
        self.links = dict.fromkeys(struct.unpack_from('>%dI' % count, whole, 0x20 + length))
        self.names = whole[0x20 + length + 4 * count:]
        self.scene = hsd_read.Archive(whole).public['scene_data']

    def u32(self, at):
        return struct.unpack_from('>I', self.data, at)[0]

    def add(self, data):
        self.data.extend(bytes(-len(self.data) % 4))
        at = len(self.data)
        self.data.extend(data)
        return at

    def link(self, at, target):
        """a pointer: the game adds the archive's place in memory to it"""
        struct.pack_into('>I', self.data, at, target)
        self.links[at] = None

    def nodes(self, motion):
        """each joint in a motion: [its node, its motion object or 0, {kind: track}]"""
        out = []

        def walk(at):
            while at:
                moved, kinds = self.u32(at + 8), {}
                track = self.u32(moved + 8) if moved else 0
                while track:
                    kinds[self.data[track + 12]] = track
                    track = self.u32(track)
                out.append([at, moved, kinds])
                walk(self.u32(at))
                at = self.u32(at + 4)
        models = self.u32(self.u32(self.scene))
        walk(self.u32(self.u32(models + 4) + 4 * motion))
        return out

    def move(self, node, like):
        """a motion object for a joint that stood still in this motion, as long as `like`"""
        node[1] = self.add(bytes(self.data[like:like + 8]) + bytes(8))
        self.link(node[0] + 8, node[1])

    def put(self, node, kind, at, size, form, slope):
        """the keys at `at` become a joint's track of this kind, a new one if it had none. -> the track"""
        track = node[2].get(kind)
        if track is not None:
            self.link(track + 16, at)
        else:
            behind = self.u32(node[1] + 8)
            track = node[2][kind] = self.add(struct.pack('>IIfBBBBI', 0, 0, 0.0, kind, 0, 0, 0, 0))
            self.link(track + 16, at)
            if behind:
                self.link(track, behind)
            self.link(node[1] + 8, track)
        struct.pack_into('>I', self.data, track + 4, size)
        self.data[track + 13], self.data[track + 14] = form, slope
        return track

    def file(self, align):
        self.data.extend(bytes(-len(self.data) % align))
        body = bytes(self.data) + struct.pack('>%dI' % len(self.links), *self.links) + self.names
        size = 0x20 + len(body)
        top = struct.pack('>3I', size, len(self.data), len(self.links)) + self.top[12:]
        return struct.pack('>I', size) + self.head[4:] + top + body + bytes(padded(size) - size) + self.behind
