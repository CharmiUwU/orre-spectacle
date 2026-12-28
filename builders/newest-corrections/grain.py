"""The fine dots taken out of see-through pictures: the last step on a finished look.

A picture with see-through texels is stored with 16 steps of each colour and 8 of how solid it is, and the converter breaks those steps up with an even pattern.
On a large even surface that pattern can be seen. grain.json names the pictures that show it, by their number among the look's pictures of that kind, and says how
each is kept instead: with 256 steps of everything, from its colours before the rounding (the plug-in `pictures` leaves them), in about the same room:
  piece            what the model reads of it is cut out and kept at full size
  mirrored piece   of the piece only the left half is kept, the right one is the same mirrored
  half             half as wide and half as high;  half as wide;  half as high
  whole            all of it
Two ways for one picture: that of the normal model and that of the shiny one, null where it stays as it is."""
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import numpy as np
import look3d
import model as MM
from archive import Arc, a32

TABLE = json.loads((Path(__file__).resolve().parent / 'grain.json').read_text())
HALVES = {'half': (0, 1), 'half as wide': (1,), 'half as high': (0,)}
FINE, ROUGH = 6, 5                     # picture formats: 8 bits of everything, 16 bits a texel
CLAMP, MIRROR = 0, 2


# ---- the archive

def chain(a, o, following):
    """the entries of a list"""
    while o:
        yield o
        o = a.u(o + following)


def pictures(a):
    """the pictures of the 16-bit kind by their place in the file -> [(place, width, height, their descriptions, {texture object})]"""
    names = (a.npub + a.next) * 8
    scene = next(at for at, name in struct.iter_unpack('>2I', a.tail[:a.npub * 8]) if a.tail[names + name:].startswith(b'scene_data\0'))
    found, todo = {}, [a.u(a.u(a.u(scene)))]
    while todo:
        for joint in chain(a, todo.pop(), 12):
            if a.u(joint + 8):
                todo.append(a.u(joint + 8))
            for part in chain(a, 0 if a.u(joint + 4) & 0x4020 else a.u(joint + 16), 4):
                material = a.u(part + 8)
                for texture in chain(a, a.u(material + 8) if material else 0, 4):
                    o = a.u(texture + 0x4C)
                    if o:
                        place, w, h, kind, small = struct.unpack_from('>IHHII', a.d, o)
                        if kind == ROUGH and not small and w % 4 == h % 4 == 0:
                            of = found.setdefault((place, w, h), (set(), set()))
                            of[0].add(o)
                            of[1].add(texture)
    return [key + found[key] for key in sorted(found)]


def exchanged(a, at, old, new):
    """`old` bytes of the archive's data at `at` replaced by new ones (both whole 32s): what lies behind moves, and every pointer to it"""
    n, end = len(new) - old, at + old
    if at % 32 or old % 32 or n % 32:
        raise ValueError('a picture that is not aligned')
    a.d[at:end] = new
    moved = lambda v: v + n if v >= end else v
    a.rel = [moved(r) for r in a.rel]
    a.set = set(a.rel)
    for r in a.rel:
        a.w(r, moved(a.u(r)))
    tail = bytearray(a.tail)
    for i in range(a.npub + a.next):
        struct.pack_into('>I', tail, 8 * i, moved(struct.unpack_from('>I', tail, 8 * i)[0]))
    a.tail = bytes(tail)
    return moved


# ---- the two picture formats

def rough(d, at, w, h):
    """how solid the texels of a 16-bit picture are, 0 to 255"""
    v = np.frombuffer(bytes(d[at:at + 2 * w * h]), '>u2').reshape(h // 4, w // 4, 4, 4).transpose(0, 2, 1, 3).reshape(h, w).astype(int)
    a = v >> 12 & 7
    return np.where(v >> 15 == 1, 255, a * 32 + a * 4 + a // 2)


def fine(image):
    """a picture in the format with 8 bits of everything"""
    h, w = image.shape[:2]
    t = image.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    return np.concatenate([t[:, :, [3, 0]].reshape(-1, 32), t[:, :, [1, 2]].reshape(-1, 32)], 1).tobytes()


# ---- what of a picture is read

class User:
    """a part and the texture object by which it reads the picture"""
    def __init__(self, look, mesh, k, tris, tx, at):
        self.tris, self.tx, self.at = np.ascontiguousarray(tris, np.int32), tx, at
        points = np.unique(tris)
        self.wrap = tx.wrap_s, tx.wrap_t
        self.g, self.c = [], []
        for i, (repeat, scale, shift) in enumerate(((tx.repeat_s, tx.scale[0], tx.trans[0]), (tx.repeat_t, tx.scale[1], tx.trans[1]))):
            g = repeat / scale if abs(scale) > 1e-9 else 0.
            self.g.append(g)
            self.c.append(-shift * g - (1. if i and self.wrap[1] == MIRROR and g else 0.))  # (a picture mirrored downwards begins one height further)
        self.uv = look.UV * self.g + self.c
        self.points = points
        self.shifts = {(0., 0.)}
        self.still = (tx.flags & 15) == 0 and not any(tx.rot)
        self.all = not self.still  # (turned, or a mirror of the world: every texel may be read)
        for motion in look.m.animations:
            of = motion.materials.get(mesh.joint)
            for anim in of[k].texanims if of and k < len(of) else ():
                if anim.tex_id == tx.tex_id:
                    self.moves(anim.aobj)
        lo = np.floor(self.uv[points].min(0) + 1e-4).astype(int)
        hi = np.ceil(self.uv[points].max(0) - 1e-4).astype(int)
        self.tile = [0 if self.wrap[i] == CLAMP else int(lo[i]) if hi[i] - lo[i] <= 1 else None for i in (0, 1)]

    def moves(self, aobj):
        """a motion slides the picture: every place it takes counts"""
        self.still = False
        tracks = {t.kind: t for t in (aobj.tracks if aobj else ()) if t.keys}
        if set(tracks) - {2, 3}:
            self.all = True
        elif tracks:
            for f in np.arange(0, max(1., aobj.end) + 1):
                self.shifts.add(tuple(round(float(MM.track_value(tracks[q], min(f, aobj.end))) - self.tx.trans[i], 4) if q in tracks else 0.
                                      for i, q in enumerate((2, 3))))


def wide(m, n):
    """a mask grown by n texels"""
    for _ in range(n):
        p = np.pad(m, 1)
        m = np.logical_or.reduce([p[1 + i:p.shape[0] - 1 + i, 1 + j:p.shape[1] - 1 + j] for i in (-1, 0, 1) for j in (-1, 0, 1)])
    return m


def covered(look, users, w, h):
    """the texels that the parts read, in every motion"""
    out = np.zeros((h, w), bool)
    whole = np.ones((h, w), bool)
    real, byte, p = ctypes.c_float, ctypes.c_uint8, look3d._p
    n = len(look.P)
    ones, shown = np.ones(n, np.float32), np.ones(n, np.uint8)
    colour, no = np.ones(3, np.float32), np.zeros((n, 2), np.float32)
    for u in users:
        if u.all or len(u.shifts) > 400:
            return whole
        for shift in u.shifts:
            uv = u.uv - np.array(shift) * u.g
            lo, hi = np.floor(uv[u.points].min(0)).astype(int), np.ceil(uv[u.points].max(0)).astype(int)
            for i in (0, 1):
                if u.wrap[i] == CLAMP:
                    uv[:, i] = np.clip(uv[:, i], 0, 1)
                    lo[i], hi[i] = 0, 1
            if (hi - lo).prod() > 64:
                return whole
            for i in range(lo[0], max(hi[0], lo[0] + 1)):
                for j in range(lo[1], max(hi[1], lo[1] + 1)):
                    for dx, dy in ((0, 0), (.5, .5), (-.5, -.5), (.5, -.5), (-.5, .5)):  # (a texel counts as soon as a corner of it is touched)
                        xyz = np.stack([(uv[:, 0] - i) * w + dx, (uv[:, 1] - j) * h + dy, np.zeros(n)], 1).astype(np.float32)
                        image, depth = np.zeros((h, w, 4), np.uint8), np.full((h, w), 1e30, np.float32)
                        look3d.drawer().draw(w, h, p(image, byte), p(depth, real), len(u.tris), p(u.tris, ctypes.c_int), p(xyz, real), p(no, real), p(ones, real),
                                             p(shown, byte), None, 0, 0, 0, 0, p(colour, real), real(1.), 0, 0, 0)
                        m = image[:, :, 3] > 0
                        if u.wrap[0] == MIRROR and i & 1:
                            m = m[:, ::-1]
                        if u.wrap[1] == MIRROR and j & 1:
                            m = m[::-1]
                        out |= m
            for i in (0, 1):  # (held at its edge: thin parts there draw nothing, yet read the edge)
                if u.wrap[i]:
                    continue
                q, k = uv[u.points].copy(), 1 - i
                if u.wrap[k]:
                    f = np.floor(q[:, k] - 1e-6)
                    q[:, k] = np.where((u.wrap[k] == MIRROR) & (f % 2 == 1), f + 1 - q[:, k], q[:, k] - f)
                e = np.clip(np.floor(q * (w, h)).astype(int), 0, (w - 1, h - 1))
                out[e[:, 1], e[:, 0]] = True
    return wide(out, 1)


def piece(read, users):
    """[from, to, of] across and down: what is read of the picture, where every part stays within one picture's width or height"""
    box = []
    for i, (line, n) in enumerate(((read.any(0), read.shape[1]), (read.any(1), read.shape[0]))):
        q = np.nonzero(line)[0]
        a, b = max(0, int(q[0]) - 1), min(n, int(q[-1]) + 2)
        size = max(8, (b - a + 7) // 8 * 8)
        a = min(a, n - size) if size < n else 0
        box.append([a, a + size, n] if size < n and all(u.still and u.tile[i] is not None for u in users) else [0, n, n])
    if all(b - a == n for a, b, n in box):
        raise ValueError('no piece of it can be cut out')
    return box


# ---- the new picture

def spread(x, m, n=12):
    """what is not seen takes the values beside it, so that nothing foreign runs in when the picture is made smaller"""
    x, m = x.copy(), m.copy()
    for _ in range(n):
        if m.all():
            break
        p, c = np.pad(x * m[:, :, None], ((1, 1), (1, 1), (0, 0))), np.pad(m.astype(float), 1)
        beside = [(slice(1 + i, p.shape[0] - 1 + i), slice(1 + j, p.shape[1] - 1 + j)) for i in (-1, 0, 1) for j in (-1, 0, 1)]
        z, k = sum(p[s] for s in beside), sum(c[s] for s in beside)
        new = ~m & (k > 0)
        x[new] = (z / np.maximum(k, 1)[:, :, None])[new]
        m |= new
    if not m.all():
        x[~m] = x[m].mean(0)
    return x


def down(p, axis):
    size = list(p.shape)
    size[axis:axis + 1] = [size[axis] // 2, 2]
    return p.reshape(size).mean(axis + 1)


def up(p, axis):
    """twice as many texels, as the console mixes them"""
    n = p.shape[axis]
    a = np.take(p, [0] + list(range(n - 1)), axis)
    b = np.take(p, list(range(1, n)) + [n - 1], axis)
    size = list(p.shape)
    size[axis] *= 2
    return np.stack([.75 * p + .25 * a, .75 * p + .25 * b], axis + 1).reshape(size)


def smaller(x, axes):
    """the smaller picture whose enlargement comes nearest, in whole numbers"""
    def along(z, step):
        for axis in axes:
            z = step(z, axis)
        return z
    small = along(x, down)
    for _ in range(4):
        small = np.clip(small + along(x - along(small, up), down), 0, 255)
    return np.round(small)


def made(way, picture, seen, read, box):
    """what is stored of a picture now"""
    if way in ('piece', 'whole'):
        out = np.round(picture)
    else:  # (a clear texel takes a colour from beside it but stays clear)
        y = spread(picture, wide(seen, 2))
        y[:, :, 3] = np.where(wide(read, 2), picture[:, :, 3], y[:, :, 3])
        if way == 'mirrored piece':  # (the left half; the right one where only that is read)
            k = picture.shape[1] // 2
            a, b = read[:, :k], read[:, ::-1][:, :k]
            out = np.round(np.where((a | ~b)[:, :, None], y[:, :k], y[:, ::-1][:, :k]))
        else:
            out = smaller(y, HALVES[way])
    if box:
        (left, right, _w), (top, bottom, _h) = box
        out = out[top:bottom, left:right]
    return out.astype(np.uint8)


def place(user, box, mirrored):
    """a texture object's numbers for reading what is left: [(axis, scale, shift, edge, repeats)]"""
    tx = user.tx
    out = [(0, tx.scale[0] / 2, tx.trans[0], MIRROR, tx.repeat_s)] if mirrored else []
    for i, (a, b, n) in enumerate(box or ()):
        if b - a == n:
            continue
        t = user.tile[i]
        k, c = (-user.g[i], t + 1 - user.c[i]) if user.wrap[i] == MIRROR and t & 1 else (user.g[i], user.c[i] - t)
        size = n / (b - a)
        k, c = k * size, (c - a / n) * size
        if abs(k) < 1e-6:
            k = 1e-6
        out.append((i, 1 / k, -c / k, CLAMP, 1))
    return out


def users_of(look, a, textures):
    """the parts that read a picture"""
    out = []
    for mesh, k, tris, _range in look.parts:
        if mesh.material is None:
            continue
        at = list(chain(a, a.u(look.materials[mesh.material] + 8), 4))
        out += [User(look, mesh, k, tris, tx, t) for tx, t in zip(look.m.materials[mesh.material].textures, at) if t in textures]
    return out


def correct(data, look, shiny, originals):
    """a model file's bytes with the pictures of grain.json kept finely; originals: {digest of the stored picture: its colours before the rounding}"""
    ways = {number: way if isinstance(way, str) else way[shiny] for number, way in TABLE[look].items()}
    if not any(ways.values()):
        return data
    size = struct.unpack_from('>I', data)[0]
    archive = data[0x40:0x40 + size]
    a, model = Arc(archive), look3d.Look(data)
    if a.out() != archive:
        raise ValueError('the archive does not come out as it went in')
    # From the back, so that the data before it stays in its place.
    for number, (at, w, h, descriptions, textures) in reversed(list(enumerate(pictures(a)))):
        way = ways.get(str(number))
        if not way:
            continue
        key = hashlib.md5(bytes(a.d[at:at + 2 * w * h])).hexdigest()
        if key not in originals:
            raise ValueError('%s: the original of picture %d is missing' % (look, number))
        picture = originals[key][::-1].astype(float)
        users = users_of(model, a, textures)
        read = covered(model, users, w, h)
        seen = read & ((picture[:, :, 3] > 4) | (rough(a.d, at, w, h) > 4))
        box = piece(read, users) if 'piece' in way else None
        if way == 'mirrored piece':
            box[0] = [0, w, w]
        image = made(way, picture, seen, read, box)
        moved = exchanged(a, at, 2 * w * h, fine(image))
        for o in descriptions:
            struct.pack_into('>HHI', a.d, moved(o) + 4, image.shape[1], image.shape[0], FINE)
        for t, u in {u.at: u for u in users}.items():
            for i, scale, shift, edge, repeats in place(u, box, way == 'mirrored piece'):
                o = moved(t)
                struct.pack_into('>f', a.d, o + 0x1C + 4 * i, scale)
                struct.pack_into('>f', a.d, o + 0x28 + 4 * i, shift)
                struct.pack_into('>I', a.d, o + 0x34 + 4 * i, edge)
                a.d[o + 0x3C + i] = repeats
    new = a.out()
    return struct.pack('>I', len(new)) + data[4:0x40] + new + bytes(a32(len(new)) - len(new)) + data[0x40 + a32(size):]
