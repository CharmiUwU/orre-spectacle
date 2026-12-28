"""Changing a finished model's data: new bytes go behind the old ones, and the table of its pointers follows."""
import struct

import hsd_read

HEAD = 0x40                            # (the file's own header; the archive starts behind it)


class Edit:
    def __init__(self, look):
        self.blob, self.archive = look.blob, look.archive
        if self.blob[HEAD:HEAD + len(self.archive)] != self.archive:
            raise ValueError('The model has another layout than expected.')
        self.start = hsd_read.Archive(self.archive)
        self.data = bytearray(self.start.d)
        count = struct.unpack_from('>I', self.archive, 8)[0]
        self.table = struct.unpack_from('>%dI' % count, self.archive, 0x20 + len(self.start.d))
        self._listed, self._new, self._gone = set(self.table), {}, set()       # (the new ones in the order they were set)

    def u32(self, at):
        return struct.unpack_from('>I', self.data, at)[0]

    def set(self, at, value):
        struct.pack_into('>I', self.data, at, value)

    def add(self, content, align=4):
        """new bytes behind everything: their place"""
        self.data += bytes(-len(self.data) % align)
        at = len(self.data)
        self.data += content
        return at

    def point(self, at, to):
        """a pointer; the table lists exactly those that are set"""
        self.set(at, to)
        self._new.pop(at, None)
        if to:
            self._gone.discard(at)
            if at not in self._listed:
                self._new[at] = True
        elif at in self._listed:
            self._gone.add(at)

    def chain(self, first, step):
        """the places of a linked list whose next one stands at +step"""
        out = []
        while first:
            out.append(first)
            first = self.u32(first + step)
        return out

    def link(self, head, items, step):
        """a linked list made anew: its first place at `head`"""
        self.point(head, items[0] if items else 0)
        for a, b in zip(items, items[1:] + [0]):
            self.point(a + step, b)

    def build(self, sort=False):
        """the model with everything that was changed"""
        old = len(self.start.d)
        rest = self.archive[0x20 + old + 4 * len(self.table):]
        self.data += bytes(-len(self.data) % 32) if len(self.data) > old else b''
        table = [x for x in self.table if x not in self._gone] + list(self._new)
        table = sorted(table) if sort else table
        archive = bytearray(self.archive[:0x20] + bytes(self.data) + struct.pack('>%dI' % len(table), *table) + rest)
        struct.pack_into('>III', archive, 0, len(archive), len(self.data), len(table))
        behind = self.blob[HEAD + (len(self.archive) + 31 & ~31):]
        return (struct.pack('>I', len(archive)) + self.blob[4:HEAD] + bytes(archive) + bytes(-len(archive) % 32) + behind)


JOINTS, MATERIALS = 4, 8               # (what motions move: where the list of their trees stands)


def _tree(edit, kind, motion):
    u = edit.u32
    first = u(u(u(edit.start.public['scene_data'])) + kind)
    return u(first + 4 * motion) if first else 0


def nodes(edit, kind, motion):
    """the nodes of a motion's tree, in the order of the joints"""
    out = []

    def walk(at):
        while at:
            out.append(at)
            walk(edit.u32(at))
            at = edit.u32(at + 4)
    walk(_tree(edit, kind, motion))
    return out


def trees(edit, kind):
    """the nodes of all motions' trees (a model may have none for its materials)"""
    out = []
    while _tree(edit, kind, len(out)):
        out.append(nodes(edit, kind, len(out)))
    return out
