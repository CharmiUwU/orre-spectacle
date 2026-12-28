"""Small changes inside a finished battle model, without a new conversion: a joint hung on another bone, a number in the section maps, data added behind the rest."""
import struct

MAP = ('origin mouth chest tail eye_left eye_right hand_left hand_right additional_1 additional_2 additional_3 additional_4 foot_left foot_right center additional_5').split()
SECTIONS = 17


def a32(n):
    return (n + 31) & ~31


class Arc:
    """The archive of a finished model, for additions at the end of its data."""
    def __init__(self, a):
        self.size, self.ds, self.nr, self.npub, self.next = struct.unpack_from('>5I', a, 0)
        self.head = bytearray(a[:0x20])
        self.d = bytearray(a[0x20:0x20 + self.ds])
        o = 0x20 + self.ds
        self.rel = list(struct.unpack_from('>%dI' % self.nr, a, o))
        self.set = set(self.rel)
        self.tail = a[o + self.nr * 4:self.size]
        self.rest = a[self.size:]

    def u(self, o):
        return struct.unpack_from('>I', self.d, o)[0]

    def w(self, o, v):
        struct.pack_into('>I', self.d, o, v)

    def add(self, b):
        """put bytes behind the data -> where they begin"""
        while len(self.d) % 4:
            self.d.append(0)
        o = len(self.d)
        self.d += b
        return o

    def pointer(self, o, v):
        self.w(o, v)
        if o not in self.set:
            self.rel.append(o)
            self.set.add(o)

    def out(self):
        while len(self.d) % 4:
            self.d.append(0)
        body = bytes(self.d) + struct.pack('>%dI' % len(self.rel), *self.rel) + self.tail
        struct.pack_into('>3I', self.head, 0, 0x20 + len(body), len(self.d), len(self.rel))
        return bytes(self.head) + body


def nodes(arc, o, out):
    """the nodes of a motion's tree, in the order of the joints"""
    while o:
        out.append(o)
        nodes(arc, arc.u(o), out)
        o = arc.u(o + 4)
    return out


class Model:
    """A whole model file: the tree of its joints, the trees of its motions and its 17 sections. Its length never changes."""
    def __init__(self, b):
        self.b = bytearray(b)
        dat, effects, count = struct.unpack_from('>3I', b, 0)
        self.sections = 0x40 + a32(dat) + a32(effects)
        size, data, self.nr, npub, extern = struct.unpack_from('>5I', b, 0x40)
        if size != dat or count != SECTIONS:
            raise ValueError('not a model of this kind')
        self.rel = 0x60 + data
        o = self.rel + 4 * self.nr
        names = o + 8 * (npub + extern)
        scene = None
        for i in range(npub):
            off, n = struct.unpack_from('>II', b, o + 8 * i)
            if b[names + n:b.index(b'\0', names + n)] == b'scene_data':
                scene = off
        model = self.u(self.u(scene))
        root, joints, materials, shape = (self.u(model + 4 * i) for i in range(4))
        if shape and self.u(shape):
            raise ValueError('it has shape motions')
        self.joints = self.walk(root, 8, 12)
        self.trees = []
        for table in (joints, materials):
            k = 0
            while table and self.u(table + 4 * k):
                self.trees.append(self.walk(self.u(table + 4 * k), 0, 4))
                k += 1
        if any(len(t) != len(self.joints) for t in self.trees):
            raise ValueError('a motion has another number of joints')
        every = [n[0] for t in [self.joints] + self.trees for n in t]
        if len(set(every)) != len(every):
            raise ValueError('trees share joints')
        self.names = [self.text(self.u(n[0])) for n in self.joints]
        if len(set(self.names)) != len(self.names):
            raise ValueError('two joints of one name')

    def u(self, o):
        return struct.unpack_from('>I', self.b, 0x60 + o)[0]

    def put(self, o, v):
        struct.pack_into('>I', self.b, 0x60 + o, v)

    def text(self, o):
        return self.b[0x60 + o:self.b.index(b'\0', 0x60 + o)].decode('latin1') if o else ''

    def walk(self, root, child, sibling):
        """[(offset, the field that points to it, number of its parent, number of the one before it)] in the order that numbers the joints"""
        out, todo = [], [(root, None, -1, -1)]
        while todo:
            o, field, up, before = todo.pop()
            i = len(out)
            out.append((o, field, up, before))
            if self.u(o + sibling):
                todo.append((self.u(o + sibling), o + sibling, up, i))
            if self.u(o + child):
                todo.append((self.u(o + child), o + child, i, -1))
        return out

    def entry(self, section, name):
        """where a section's map keeps the joint of one of its entries"""
        return self.sections + 0xD0 * section + 0x4C + 4 * MAP.index(name)

    def joint(self, section, name):
        return struct.unpack_from('>i', self.b, self.entry(section, name))[0]

    def set_joint(self, section, name, j):
        struct.pack_into('>i', self.b, self.entry(section, name), j)

    def numbers(self, j):
        """turn, scale and place of a joint, nine floats as they lie in the file"""
        a = 0x60 + self.joints[j][0] + 0x14
        return bytes(self.b[a:a + 36])

    def set_numbers(self, j, numbers):
        a = 0x60 + self.joints[j][0] + 0x14
        self.b[a:a + 36] = numbers

    def hang(self, j, bone, behind, numbers):
        """hang joint j, which has no children, on another bone (behind one of its children, or first) with new numbers -> the new model"""
        if self.u(self.joints[j][0] + 8):
            raise ValueError('the joint has children')
        k = self.names.index(behind or bone)
        if behind and self.names[self.joints[k][2]] != bone:
            raise ValueError('%s does not hang on %s' % (behind, bone))
        names, fields = self.names, {}
        maps = [[self.joint(i, e) for e in MAP] for i in range(SECTIONS)]
        for tree, child, sibling in [(self.joints, 8, 12)] + [(t, 0, 4) for t in self.trees]:
            o, field, _up, _before = tree[j]
            links = [field, o + sibling, tree[k][0] + (sibling if behind else child)]
            for x in links:
                fields[x] = bool(self.u(x))
            self.put(field, self.u(o + sibling))
            self.put(o + sibling, self.u(links[2]))
            self.put(links[2], o)
        # The list of pointers names a link only while it points somewhere.
        old = struct.unpack_from('>%dI' % self.nr, self.b, self.rel)
        gone = {x for x, was in fields.items() if was and not self.u(x)}
        come = {x for x, was in fields.items() if not was and self.u(x)}
        if len(gone) != len(come) or not gone <= set(old) or come & set(old):
            raise ValueError('links do not add up')
        new = dict(zip(sorted(gone), sorted(come)))
        new = [new.get(x, x) for x in old]
        struct.pack_into('>%dI' % self.nr, self.b, self.rel, *(sorted(new) if list(old) == sorted(old) else new))
        self.set_numbers(j, numbers)
        out = Model(bytes(self.b))
        if sorted(out.names) != sorted(names):
            raise ValueError('joints lost')
        at = {n: i for i, n in enumerate(out.names)}
        for i, row in enumerate(maps):
            for e, x in zip(MAP, row):
                out.set_joint(i, e, at[names[x]] if 0 <= x < len(names) else x)
        return out
