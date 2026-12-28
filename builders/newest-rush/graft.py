"""One more motion for a finished look, as the last one of its file.

It is taken out of `other`, the same look converted once more. The look keeps every byte where it is: the new trees, tracks and
boxes go behind its data, and three pointers lead to lists that are one longer, those of the joints' motions, of the materials'
and of the boxes. Joints are matched by their names, meshes by their order on their joint."""
import struct

from archive import Archive
import expressions
import hits
import hsd_read
import look3d
import measure
from tools.common import require

SECTION = 0xD0
MOMENTS, MOTION = 0x10, 0x90                    # in a section: wind-up, hit and end; what it plays
HANDS = 0x64, 0x68                              # the joints of the left and the right hand; where the left one strikes, they are changed over
FAINT = 10                                      # the section of the faint
JOINT, PAINT = 20, 12                           # bytes of a node in the tree of a motion's joints, and of its materials
MARKER = 'pt_'                                  # (joints that only mark a point of the body have no motion)


class Side:
    """a model file, opened as a look and as bytes"""
    def __init__(self, blob):
        self.look, self.archive = look3d.Look(blob), Archive(blob)
        self.joints, self.motions, self.u32 = self.look.m.joints, self.look.m.animations, self.archive.u32
        model = self.u32(self.u32(self.archive.scene))
        self.moved, self.painted = model + 4, model + 8             # (where the lists of both kinds of trees hang)
        self.on = [[] for _ in self.joints]
        for mesh in self.look.m.meshes:
            self.on[mesh.joint].append(mesh)

    def nodes(self, trees, motion):
        """the nodes of a motion's tree in the order of the joints"""
        out = []

        def walk(node):
            while node:
                out.append(node)
                walk(self.u32(node))
                node = self.u32(node + 4)
        if self.u32(trees):
            walk(self.u32(self.u32(trees) + 4 * motion))
        return out

    def chain(self, at):
        """one after the other in a list, whose first word leads on"""
        while at:
            yield at
            at = self.u32(at)


def twins(ours, theirs):
    """each joint's like in the other look, None for one that only marks a point here"""
    ours, theirs = [j.name for j in ours], [j.name for j in theirs]
    require(len(set(ours)) == len(ours) and len(set(theirs)) == len(theirs), 'two joints of one name')
    alone = {name for name in set(ours) ^ set(theirs) if not name.startswith(MARKER)}
    require(not alone, 'joints without their like: ' + ', '.join(sorted(alone)[:4]))
    return [theirs.index(name) if name in theirs else None for name in ours]


class Graft:
    """the look that grows, and the other one that the motion is taken from"""
    def __init__(self, look, other, sections, held):
        self.old, self.new, self.held = Side(look), Side(other), held
        self.archive, self.written = self.old.archive, {}
        self.now, self.motion = hits.motion_of(look, sections[0]), hits.motion_of(other, sections[0])
        self.twin = twins(self.old.joints, self.new.joints)
        self.below = {}
        for j, joint in enumerate(self.old.joints):
            self.below.setdefault(joint.parent, []).append(j)
        self.beside = {a: b for row in self.below.values() for a, b in zip(row, row[1:])}

    def hang(self, at, target):
        if target:
            self.archive.link(at, target)

    def tree(self, size, fill):
        """a tree of empty nodes in the shape of the look's joints; fill(node, joint, its twin) writes what each holds. -> the root"""
        nodes = [self.archive.add(bytes(size)) for _ in self.old.joints]
        for j, node in enumerate(nodes):
            if j in self.below:
                self.hang(node, nodes[self.below[j][0]])
            if j in self.beside:
                self.hang(node + 4, nodes[self.beside[j]])
            if self.twin[j] is not None:
                fill(node, j, self.twin[j])
        return nodes[0]

    def tracks(self, at, source, steps=None):
        """hang a copy of the other look's tracks at `at`; steps: the places on an eye sheet for those that move a picture"""
        if not source:
            return
        u32, data = self.new.u32, self.new.archive.data
        last = self.archive.add(data[source:source + 8] + bytes(8))
        self.hang(at, last)
        last += 8
        for track in self.new.chain(u32(source + 8)):
            head, start = data[track + 4:track + 16], u32(track + 16)
            keys = bytes(data[start:start + u32(track + 4)])
            if steps and data[track + 12] in (expressions.U, expressions.V):
                keys, head[9] = expressions.track([place[data[track + 12] - expressions.U] for place in steps])
                head[:4], head[10] = struct.pack('>I', len(keys)), 0
            node = self.archive.add(bytes(4) + head + bytes(4))
            self.hang(last, node)
            if keys not in self.written:
                self.written[keys] = self.archive.add(keys)
            self.hang(node + 16, self.written[keys])
            last = node

    def joints(self):
        """the tree of the joints' motion"""
        source = self.new.nodes(self.new.moved, self.motion)

        def fill(node, j, k):
            self.archive.data[node + 16:node + 20] = self.new.archive.data[source[k] + 16:source[k] + 20]
            self.tracks(node + 8, self.new.u32(source[k] + 8))
        return self.tree(JOINT, fill)

    def match(self, j, k):
        """the other look's meshes on a joint: the number of each one's like among ours, None for one that only the rush shows"""
        ours, out, at = [len(mesh.verts) for mesh in self.old.on[j]], [], 0
        for mesh in self.new.on[k]:
            like = next((i for i in range(at, len(ours)) if ours[i] == len(mesh.verts)), None)
            at = at if like is None else like + 1
            out.append(like)
        require(len(ours) == len(set(out) - {None}) or len(ours) > len(out), f'other meshes on {self.old.joints[j].name}')
        return out

    def fades(self, j, i):
        """does one of the look's own motions show or hide this mesh?"""
        rows = [motion.materials.get(j) or [] for motion in self.old.motions]
        return any(i < len(row) and row[i].aobj for row in rows)

    def paints(self):
        """the tree of what the motion does to the materials: which meshes it shows, and which picture each eye has"""
        source = self.new.nodes(self.new.painted, self.motion)
        mine = self.old.nodes(self.old.painted, self.now)
        motion, u32 = self.new.motions[self.motion], self.new.u32

        def fill(node, j, k):
            ours, theirs = self.old.on[j], self.new.on[k]
            like, nodes = self.match(j, k), {}
            for z, paint in enumerate(self.new.chain(u32(source[k] + 8))):
                i = like[z]
                if i is None:
                    continue
                nodes[i] = new = self.archive.add(bytes(16))
                if len(ours) == len(theirs) or self.fades(j, i):
                    self.tracks(new + 4, u32(paint + 4))
                last = new + 8
                for texture in self.new.chain(u32(paint + 8)):
                    name, steps = u32(texture + 4), None
                    if u32(texture + 8) and not expressions.alike(self.old.look, ours[i], self.new.look, theirs[z]):
                        steps = expressions.steps(self.old.look, ours[i], (j, i), self.new.look, theirs[z], (k, z), motion, name, self.held)
                    moved = self.archive.add(bytes(4) + self.new.archive.data[texture + 4:texture + 8] + bytes(16))
                    self.tracks(moved + 8, u32(texture + 8), steps)
                    self.hang(last, moved)
                    last = moved
            alone = set(range(len(ours))) - set(like)
            if alone:                                       # shown or hidden as in the motion these sections play in the look
                own = list(self.old.chain(self.old.u32(mine[j] + 8))) if mine else []
                for i in range(len(ours)):
                    if i not in nodes:
                        nodes[i] = self.archive.add(bytes(16))
                        if i in alone and i < len(own):
                            for at in (4, 8):
                                self.hang(nodes[i] + at, self.old.u32(own[i] + at))
            row = [nodes[i] for i in sorted(nodes)]
            for at, after in zip([node + 8] + row, row):
                self.hang(at, after)
        return self.tree(PAINT, fill)

    def longer(self, trees, root):
        """the list of trees that hangs there gets one more"""
        count, old = len(self.old.motions), self.old.u32(trees)
        new = self.archive.add(bytes(4 * (count + 2)))
        for i in range(count):
            self.hang(new + 4 * i, self.old.u32(old + 4 * i))
        self.hang(new + 4 * count, root)
        self.archive.link(trees, new)

    def boxes(self, blobs):
        """the box around the body at each frame, motion after motion"""
        names = [hsd_read.Archive(measure.split(blob)[0]).public for blob in blobs]
        rows = []
        for side, public in zip((self.old, self.new), names):
            data, at, row = side.archive.data, public['bound_box'] + 4, []
            for _ in side.motions:
                frames, = struct.unpack_from('>H', data, at + 2)
                row.append(bytes(data[at:at + 4 + 24 * frames]))
                at += len(row[-1])
            rows.append(row)
        start = names[0]['bound_box']
        new = self.archive.add(struct.pack('>H', len(self.old.motions) + 1) + self.archive.data[start + 2:start + 4]
                               + b''.join(rows[0]) + rows[1][self.motion])
        table = bytearray(self.archive.names)
        struct.pack_into('>I', table, 8 * list(names[0]).index('bound_box'), new)
        self.archive.names = bytes(table)


def graft(look, other, sections, held=2, bare=False):
    """the look with the motion that these sections of `other` play; they play it in the look, too. Its points of the body stay its
    own, but for the hand that strikes. bare: only the joints move, for a look whose meshes are divided in another way and never change"""
    work = Graft(look, other, sections, held)
    root, count = work.joints(), len(work.old.motions)
    if any(motion.has_material_tree for motion in work.old.motions):
        work.longer(work.old.painted, work.tree(PAINT, lambda *_: None) if bare else work.paints())
    work.longer(work.old.moved, root)
    work.boxes((look, other))
    work.archive.links = sorted(work.archive.links)
    out = bytearray(work.archive.file(32))
    here = {k: j for j, k in enumerate(work.twin) if k is not None}
    first, theirs = hits.layout(out)[0], hits.layout(other)[0]
    for s in sections:
        at, there = first + s * SECTION, theirs + s * SECTION
        out[at + MOMENTS:at + MOMENTS + 12] = other[there + MOMENTS:there + MOMENTS + 12]
        struct.pack_into('>I', out, at + MOTION, count)
        for hand in HANDS:
            joint, = struct.unpack_from('>i', other, there + hand)
            if joint in here:
                struct.pack_into('>i', out, at + hand, here[joint])
    return bytes(out)


def faint(look, other):
    """the other look, but it faints as the finished look does"""
    was, out = hits.motion_of(other, FAINT), bytearray(graft(other, look, (FAINT,)))
    now = hits.motion_of(out, FAINT)
    first, count, _ = hits.layout(out)
    for section in range(first, first + count * SECTION, SECTION):      # (one of them plays two: a hit, then the faint)
        for at in range(section + MOTION, section + MOTION + 8 * measure.be32(out, section + 4), 8):
            if measure.be32(out, at) == was:
                struct.pack_into('>I', out, at, now)
    return bytes(out)
