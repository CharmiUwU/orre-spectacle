"""The effect archives of one move become its key file (MPTC): every emitter a record, every picture and every mesh once.

    0x00 'MPTC', 2, then count and place of the sets, records, pictures and meshes, size of a record, flags (1, 0x100: lengths
         in cm), size of the file, start of the data, place and size of the lists (extra.py)
    set      0x40 bytes: name, first record, records, records without a parent
    picture  0x20 bytes: width, height, format, place, size, number        mesh  0x20 bytes: corners, indices, their places

Pictures keep their size and their values, meshes their corners; colours are raised to 1 / 2.2, which the player undoes."""
import hashlib
import math
import struct

import numpy as np
from PIL import Image

import bnsh
import dmxk
import emitter
import extra
from pictures import Pictures
import vfxb

GAMMA = 1 / 2.2
LARGEST = 1024                          # of a side of a picture
NOTHING = 2 ** 64 - 1
PROGRAM = 40                            # the number of EMIT that says which program draws the emitter
MESH_ALPHA_ONLY = (0x08D535D5, 0x974E5686, 0xF0FBD3C5)      # programs that take the alpha of the mesh's colours and leave the rest

prims = emitter.first_edition('scarlet/prims.py')
_plain = prims._attr_decode


def attribute(buf, fmt, off, stride, n):
    """one attribute of a mesh; normals of 10 + 10 + 10 bits as whole numbers, because a float would lose their lowest bits"""
    if fmt >> 8 != 0x0E:
        return _plain(buf, fmt, off, stride, n)
    rows = np.lib.stride_tricks.as_strided(np.frombuffer(buf, np.uint8)[off:], shape=(n, 4), strides=(stride, 1))
    v = np.frombuffer(np.ascontiguousarray(rows).tobytes(), '<u4')
    parts = [((v >> s) & 1023).astype(np.int32) for s in (0, 10, 20)]
    return np.stack([np.maximum(np.where(x >= 512, x - 1024, x) / 511.0, -1.0) for x in parts], 1).astype(np.float32)


prims._attr_decode = attribute


class Source:
    """where the archives of a game come from.

    archive   function: name -> the bytes of the effect file (VFXB)
    cache     folder for opened pictures
    unit      a length of the game in cm: 1 for Sword, 100 for Scarlet and Legends: Z-A
    thin      {archive: {record: factor}}: emitters that let out so many times fewer particles, for moves beyond the player's memory
    mend      function (name, records): what has to be put right in the records of an archive"""

    def __init__(self, archive, cache, unit=1.0, thin=None, mend=None):
        self.archive, self.unit, self.thin, self.mend = archive, unit, thin or {}, mend
        self.pictures = Pictures(cache)


class Archive:
    """the emitters of one archive as records, children behind their parents, with the meshes and pictures they use"""

    def __init__(self, name, source):
        data = source.archive(name)
        effects, programs = vfxb.load(data), bnsh.ids(data)
        meshes, own = prims.load_all(data), source.pictures.of(data, effects['bntx'])
        self.name, self.records, self.meshes, self.pictures, self.missing = name, [], [], [], []
        mesh_at, picture_at = {}, {}

        def mesh(number):
            if number == NOTHING:
                return -1
            if number not in mesh_at:
                if number not in meshes:
                    self.missing.append('mesh %x' % number)
                    return -1
                mesh_at[number] = len(self.meshes)
                self.meshes.append(meshes[number])
            return mesh_at[number]

        def picture(number):
            if number == NOTHING:
                return -1
            if number not in picture_at:
                if number not in own:
                    self.missing.append('picture %08x' % number)
                    picture_at[number] = -2
                else:
                    picture_at[number] = len(self.pictures)
                    self.pictures.append(source.pictures.open(number, own[number]))
            return picture_at[number]

        def add(e, parent):
            i, k = len(self.records), e['shader']['shader_index']
            self.records.append(None)
            e['programs'] = [int(x, 16) for x in (programs[k] if 0 <= k < len(programs) else ('0', '0'))]
            used = [picture(s['texture_id']) for s in e['samplers']]
            r = emitter.build(e, parent, mesh(e['particle']['primitive_id']), used,
                              [t >= 0 and self.pictures[t]['srgb'] for t in used], source.unit)
            r['blocks'] = extra.blocks(e, meshes, source.unit)
            self.records[i] = r
            children = [add(c, i) for c in e['children']]
            r['first_child'], r['child_count'] = children[0] if children else -1, len(children)
            return i

        for s in effects['sets']:
            for e in s['emitters']:
                add(e, -1)
        if source.mend:
            source.mend(name, self.records)
        self.thinned = {int(i): thin(self.records[int(i)], k) for i, k in source.thin.get(name, {}).items()}


def thin(r, k):
    """lets out k times fewer particles -> what was changed"""
    track = [o for o in range(0, len(r['anim']), 36) if r['anim'][o] == 3.0 and r['anim'][o + 2]]
    if r['rate'] / k >= 1.0 or track:
        what = 'rate %r -> %r' % (r['rate'], r['rate'] / k)
        r['rate'] /= k
        for o in track:
            for j in range(int(r['anim'][o + 2])):
                r['anim'][o + 4 + 4 * j] /= k
        return what
    n = max(1, math.ceil(r['emit_step'] * k / max(1.0, r['rate'])))
    what = 'rate %r -> 1.0; emit_step %d -> %d' % (r['rate'], r['emit_step'], n)
    r['rate'], r['emit_step'] = 1.0, n
    return what


def linear(t):
    a = t['rgba'].astype(np.float32) / 255.0
    if t['srgb']:
        rgb = a[..., :3]
        a[..., :3] = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    return a


def same(a, b):
    return np.allclose(a, b, atol=1 / 255)


def size_of(a):
    """the next powers of two; a side along which every texel is the same needs no more than one tile"""
    h, w = a.shape[:2]
    q = np.clip(a * 255 + 0.5, 0, 255).astype(np.uint8)

    def power(v):
        return min(1 << max(3, int(v - 1).bit_length()), LARGEST)
    return 8 if (q == q[:, :1]).all() else power(w), 8 if (q == q[:1]).all() else power(h)


def resize(a, w, h):
    out = np.zeros((h, w, a.shape[2]), np.float32)
    for c in range(a.shape[2]):
        image = Image.fromarray(a[..., c].astype(np.float32))
        out[..., c] = np.asarray(image.resize((w, h), Image.BILINEAR if w > a.shape[1] else Image.BOX))
    return out


def stored_picture(t):
    """(format, width, height, bytes) in the smallest format of the GameCube that keeps the picture's channels"""
    a = linear(t)
    if t['srgb']:                       # (such pictures keep their own values)
        a[..., :3] = np.where(a[..., :3] <= 0.0031308, a[..., :3] * 12.92, 1.055 * np.clip(a[..., :3], 0, 1) ** (1 / 2.4) - 0.055)
    grey = same(a[..., 0], a[..., 1]) and same(a[..., 0], a[..., 2])
    fmt = dmxk.RGBA8 if not grey else dmxk.I8 if same(a[..., 3], a[..., 0]) else dmxk.IA8
    w, h = size_of(a)
    if (w, h) != (a.shape[1], a.shape[0]):
        a = resize(a, w, h)
    return fmt, w, h, dmxk.encode(np.clip(a * 255 + 0.5, 0, 255).astype(np.uint8), fmt)


def bends(r, s, t):
    """1: the player bends the colours of this picture toward the display with x * (2 - x)"""
    return int(not r['square_rgb'][s] and not t['srgb'] and r['color_proc'] != 0 and r['tex_cin'][s] != 1)


def display(r):
    """the record with its colours raised to 1 / 2.2; a number below zero takes light away and keeps its sign"""
    def g(v):
        return v ** GAMMA if v > 0.0 else 0.0 if v == 0.0 else -((-v) ** GAMMA)

    def raised(values, places):
        values = list(values)
        for i in places:
            values[i] = g(values[i])
        return values
    keys = [4 * k + j for k in range(8) for j in range(3)]
    tracks = [36 * k + 4 + i for k in range(8) if (n := r['anim'][36 * k]) >= 0 and emitter.TRACKS[int(n)] in ('EAC0', 'EAC1') for i in keys]
    return dict(r, color=raised(r['color'], (0, 1, 2, 4, 5, 6)), curves=raised(r['curves'], keys + [64 + i for i in keys]),
                em_color0=raised(r['em_color0'], range(3)), em_color1=raised(r['em_color1'], range(3)),
                anim=raised(r['anim'], tracks), color_scale=g(r['color_scale']))


def gain(m):
    """how far the colours of a mesh go beyond 1: the file holds them divided by it, the emitter's own scale multiplied"""
    g = float(m['col'][:, :3].max()) if m.get('col') is not None else 1.0
    return g if g > 1.002 else 1.0


def brighter(archive, r, m):
    g = gain(m)
    if g == 1.0 or r['prim_cin'] not in (0, 2) or dict(r['blocks'])['EMIT'][PROGRAM] in MESH_ALPHA_ONLY:
        return
    if r['prim_cin'] != 0 or r['prim_cblend'] != 0:
        raise ValueError('%s %s: a mesh with colours beyond 1 that are not simply multiplied' % (archive, r['name']))
    r['color_scale'] *= g


def mesh_bytes(m):
    pos = np.asarray(m['pos'], np.float32)[:, :3]
    n = len(pos)

    def part(name, wide, other):
        return np.asarray(m[name], np.float32)[:, :wide] if m.get(name) is not None else other
    normal, uv = part('nrm', 3, np.zeros((n, 3), np.float32)), part('uv', 2, np.zeros((n, 2), np.float32))
    colour = np.full((n, 4), 255, np.uint8)
    if m.get('col') is not None:
        colour = np.asarray(m['col'], np.float32)
        if gain(m) != 1.0:
            colour = colour / np.float32([gain(m)] * 3 + [1.0] * (colour.shape[1] - 3))
        colour = np.clip(colour[:, :4] * 255 + 0.5, 0, 255).astype(np.uint8)
    index = np.asarray(m['idx'], np.int64).ravel()
    corners = np.concatenate([pos, normal, uv, part('uv1', 2, uv)], 1).astype('>f4')
    if n > 65535 or index.max() >= n or len(colour) != n:
        raise ValueError('a mesh that does not fit together')
    return n, len(index), corners.tobytes(), colour.tobytes(), index.astype('>u2').tobytes()


def key(packs, source, path):
    """writes the key file of these archives, in this order -> {'missing': {archive: things nobody has}, 'thinned': {archive: ...}}"""
    pictures, picture_at, meshes, mesh_at, sets, records = [], {}, [], {}, [], []
    report = dict(missing={}, thinned={})
    for name in packs:
        a, first = Archive(name, source), len(records)
        for what in report:
            if getattr(a, what):
                report[what][name] = getattr(a, what)
        for r in a.records:
            r = dict(r, tex_gamma=[bends(r, s, a.pictures[t]) if t >= 0 else 0 for s, t in enumerate(r['tex'])])
            for s, i in enumerate(r['tex']):
                if i < 0:
                    r['tex'] = r['tex'][:s] + [-1] + r['tex'][s + 1:]
                    continue
                t = a.pictures[i]
                k = t['number'], hashlib.sha256(t['rgba'].tobytes()).digest()
                if k not in picture_at:
                    picture_at[k] = len(pictures)
                    pictures.append((t['number'], *stored_picture(t)))
                r['tex'] = r['tex'][:s] + [picture_at[k]] + r['tex'][s + 1:]
            if r['mesh'] >= 0:
                m = a.meshes[r['mesh']]         # (one number can stand for different shapes in different archives)
                k = m['id'], hashlib.sha1(np.asarray(m['pos'], np.float32)[:, :3].tobytes() + np.asarray(m['idx'], np.int64).tobytes()).digest()
                if k not in mesh_at:
                    mesh_at[k] = len(meshes)
                    meshes.append(m)
                r['mesh'] = mesh_at[k]
                brighter(name, r, m)
            for k in ('parent', 'first_child'):
                r[k] += first if r[k] >= 0 else 0
            records.append(display(r))
        sets.append((name, first, len(a.records), sum(r['parent'] == -1 for r in a.records)))
    write(path, sets, records, pictures, meshes)
    return report


def write(path, sets, records, pictures, meshes):
    al = dmxk.al
    at_sets = 0x40
    at_records = al(at_sets + 0x40 * len(sets))
    at_pictures = al(at_records + emitter.SIZE * len(records))
    at_meshes = al(at_pictures + 0x20 * len(pictures))
    at_data = al(at_meshes + 0x20 * len(meshes))
    data = bytearray()

    def put(b):
        at = at_data + len(data)
        data.extend(b + bytes(al(len(b)) - len(b)))
        return at
    picture_table = b''.join(struct.pack('>HHBBBBIII12x', w, h, fmt, 0, 0, 0, put(b), len(b), number & 0xFFFFFFFF)
                             for number, fmt, w, h, b in pictures)
    mesh_table = b''
    for m in meshes:
        n, indices, *parts = mesh_bytes(m)
        mesh_table += struct.pack('>IIIIIII4x', n, indices, *map(put, parts), m.get('col') is not None, m['id'] & 0xFFFFFFFF)
    at_lists = al(at_data + len(data))
    lists = extra.section([r['blocks'] for r in records], at_lists)
    out = bytearray(at_lists + len(lists))
    struct.pack_into('>4s15I', out, 0, b'MPTC', 2, len(sets), at_sets, len(records), at_records, len(pictures), at_pictures, len(meshes),
                     at_meshes, emitter.SIZE, 1 | 0x100, len(out), at_data, at_lists if lists else 0, len(lists))
    table = b''.join(struct.pack('>48sHHHH8x', name.encode()[:47], first, count, top, 0) for name, first, count, top in sets)
    for at, b in ((at_sets, table), (at_records, b''.join(map(emitter.pack, records))), (at_pictures, picture_table), (at_meshes, mesh_table),
                  (at_data, data), (at_lists, lists)):
        out[at:at + len(b)] = b
    with open(path, 'wb') as stream:
        stream.write(out)
