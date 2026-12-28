"""The pack of all move effects (DMXK): read as a whole, keys exchanged, written anew with only the pictures that a key uses.

A key is the file of one move (MPTC): sets of particle emitters, their pictures and meshes. In the pack the pictures are kept
apart, so that moves share them, and every key has a list of the pictures it uses and a list of its camera shots."""
import hashlib
import os
import struct

import numpy as np

import extra

I4, I8, IA4, IA8, RGBA8 = 0, 1, 2, 3, 6            # the picture formats of the GameCube
TILE = {I4: (8, 8), I8: (8, 4), IA4: (8, 4), IA8: (4, 4), RGBA8: (4, 4)}


def al(n, a=32):
    return (n + a - 1) // a * a


def cstr(b):
    return bytes(b).split(b'\0')[0].decode('latin1')


def decode(b, w, h, fmt):
    """a key file's picture (I8, IA8 or RGBA8) as (h, w, 4) bytes"""
    if fmt == I8:
        i = b.reshape(h // 4, w // 8, 4, 8).transpose(0, 2, 1, 3).reshape(h, w)
        return np.stack([i, i, i, i], -1)
    if fmt == IA8:
        t = b.reshape(h // 4, w // 4, 4, 4, 2).transpose(0, 2, 1, 3, 4).reshape(h, w, 2)
        return np.stack([t[..., 1], t[..., 1], t[..., 1], t[..., 0]], -1)
    t = b.reshape(h // 4, w // 4, 2, 4, 4, 2)
    ar = t[:, :, 0].transpose(0, 2, 1, 3, 4).reshape(h, w, 2)
    gb = t[:, :, 1].transpose(0, 2, 1, 3, 4).reshape(h, w, 2)
    return np.stack([ar[..., 1], gb[..., 0], gb[..., 1], ar[..., 0]], -1)


def encode(img, fmt):
    h, w = img.shape[:2]
    if fmt == I8:
        return img[..., 0].reshape(h // 4, 4, w // 8, 8).transpose(0, 2, 1, 3).tobytes()
    if fmt == IA8:
        return img[..., [3, 0]].reshape(h // 4, 4, w // 4, 4, 2).transpose(0, 2, 1, 3, 4).tobytes()
    if fmt == I4:
        t = (img[..., 0] // 17).reshape(h // 8, 8, w // 8, 8).transpose(0, 2, 1, 3)
        return (t[..., 0::2] << 4 | t[..., 1::2]).astype(np.uint8).tobytes()
    if fmt == IA4:
        t = ((img[..., 3] // 17) << 4 | (img[..., 0] // 17)).astype(np.uint8)
        return t.reshape(h // 4, 4, w // 8, 8).transpose(0, 2, 1, 3).tobytes()
    t = img.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4)
    return np.stack([t[..., [3, 0]], t[..., [1, 2]]], 2).tobytes()


def fits(w, h, fmt):
    return w % TILE[fmt][0] == 0 and h % TILE[fmt][1] == 0


def smallest(img, fmt):
    """the smallest format that holds these texels exactly (4 bits spread to 8 as v * 17)"""
    r, g, b, a = (img[..., k].astype(np.int32) for k in range(4))
    if not (np.array_equal(r, g) and np.array_equal(r, b)):
        best = RGBA8
    elif np.array_equal(r, a):
        best = I8 if np.any(r % 17) else I4
    else:
        best = IA8 if np.any(r % 17) or np.any(a % 17) else IA4
    if not fits(img.shape[1], img.shape[0], best) or (fmt, best) == (I8, IA8):
        return fmt
    return best


def half(img, fmt):
    """(the picture at half its size, its format), or None for a small one; the mean of 4-bit texels is kept in 8 bits"""
    h, w = img.shape[:2]
    if w < 16 or h < 16:
        return None
    x = img.astype(np.float32)
    x = (x[0::2, 0::2] + x[1::2, 0::2] + x[0::2, 1::2] + x[1::2, 1::2]) / 4
    fmt = {I4: I8, IA4: IA8}.get(fmt, fmt)
    return (np.clip(np.round(x), 0, 255).astype(np.uint8), fmt) if fits(w // 2, h // 2, fmt) else None


def load(path):
    with open(path, 'rb') as stream:
        d = stream.read()
    if d[:4] != b'DMXK' or struct.unpack_from('>I', d, 4)[0] != 1:
        raise ValueError('%s is no pack of effects' % path)
    nk, ko, nt, to, po, ps, nc, co, size, mo, ms = struct.unpack_from('>11I', d, 8)
    if size != len(d):
        raise ValueError('%s is cut short' % path)
    pics = []
    for i in range(nt):
        w, h, fmt, hfmt, fo, fsz, hw, hh, ho, hsz, tid = struct.unpack_from('>HHBBxxIIHHIII', d, to + 0x20 * i)
        pics.append(dict(w=w, h=h, fmt=fmt, hfmt=hfmt, full=d[fo:fo + fsz], hw=hw, hh=hh,
                         half=None if ho == fo else d[ho:ho + hsz], id=tid))
    cams = []
    for c in range(nc):
        n, at = struct.unpack_from('>II', d, co + 0x20 * c + 24)
        cams.append((d[co + 0x20 * c:co + 0x20 * c + 24], n, d[at:at + 32 * n]))
    keys = []
    for k in range(nk):
        e = ko + 0x40 * k
        bo, bs, lo, n, _, _, so, ns = struct.unpack_from('>8I', d, e + 32)
        keys.append(dict(name=cstr(d[e:e + 32]), blob=d[bo:bo + bs], tlist=list(struct.unpack_from('>%dH' % n, d, lo)) if n else [],
                         sched=[struct.unpack_from('>hBBhh', d, so + 8 * i) for i in range(ns)]))
    return dict(pics=pics, cams=cams, keys=keys, place=d[po:po + ps], dmmd=d[mo:mo + ms], head=d[:0x40])


def store(path, f):
    """writes: header, places, cameras, keys with their lists, pictures, the three tables, models"""
    path = str(path)
    used = sorted({t for k in f['keys'] for t in k['tlist']})
    number = {t: i for i, t in enumerate(used)}
    with open(path + '.tmp', 'wb') as out:
        out.write(bytes(0x40))
        pos = 0x40

        def put(b):
            nonlocal pos
            at = al(pos)
            out.write(bytes(at - pos))
            out.write(b)
            pos = at + len(b)
            return at
        place_at = put(f['place'])
        cam_at = [put(c[2]) for c in f['cams']]
        pics = [f['pics'][t] for t in used]
        ktab, ttab, ctab = bytearray(), bytearray(), bytearray()
        for k in f['keys']:
            blob = bytearray(k['blob'])
            nt, to = struct.unpack_from('>II', blob, 0x18)
            if nt != len(k['tlist']):
                raise ValueError('%s has %d pictures and a list of %d' % (k['name'], nt, len(k['tlist'])))
            for i, t in enumerate(k['tlist']):
                p = f['pics'][t]
                struct.pack_into('>HHB', blob, to + 0x20 * i, p['w'], p['h'], p['fmt'])
                struct.pack_into('>II', blob, to + 0x20 * i + 8, 0, len(p['full']))
                struct.pack_into('>I', blob, to + 0x20 * i + 0x14, number[t])
            full = sum(al(len(f['pics'][t]['full'])) for t in k['tlist'])
            small = sum(al(len(f['pics'][t]['half'] or f['pics'][t]['full'])) for t in k['tlist'])
            a = put(blob)
            b = put(struct.pack('>%dH' % nt, *[number[t] for t in k['tlist']]))
            c = put(b''.join(struct.pack('>hBBhh', *s) for s in k['sched'])) if k['sched'] else 0
            ktab += struct.pack('>32sIIIIIIII', k['name'].encode()[:31], a, len(blob), b, nt, full, small, c, len(k['sched']))
        for p in pics:
            a = put(p['full'])
            b = put(p['half']) if p['half'] else a
            ttab += struct.pack('>HHBBxxIIHHIII', p['w'], p['h'], p['fmt'], p['hfmt'], a, len(p['full']), p['hw'], p['hh'], b,
                                len(p['half']) if p['half'] else len(p['full']), p['id'])
        for (name, n, _), at in zip(f['cams'], cam_at):
            ctab += struct.pack('>24sII', name, n, at)
        key_off, tex_off, cam_off = put(ktab), put(ttab), put(ctab)
        models = put(f['dmmd']) if f['dmmd'] else 0
        out.write(bytes(al(pos) - pos))
        pos = al(pos)
        h = bytearray(f['head'])
        struct.pack_into('>11I', h, 8, len(f['keys']), key_off, len(pics), tex_off, place_at, len(f['place']), len(f['cams']), cam_off,
                         pos, models, len(f['dmmd']))
        out.seek(0)
        out.write(h)
    os.replace(path + '.tmp', path)
    return pos


def tables(d):
    """where the parts of a key's file stand"""
    n = struct.unpack_from('>4s13I', d, 0)
    if n[0] != b'MPTC' or n[1] != 2:
        raise ValueError('no file of effects')
    return dict(zip(('nsets', 'sets', 'nrec', 'rec', 'ntex', 'tex', 'nmesh', 'mesh', 'rsz', 'flags'), n[2:12]))


def names(d):
    """the sets of a key: the effect archives it was made from"""
    h = tables(d)
    return [cstr(d[h['sets'] + 0x40 * i:h['sets'] + 0x40 * i + 48]) for i in range(h['nsets'])]


def make_blob(d):
    """a key's file without its pictures (their table is filled in by store)"""
    h = tables(d)
    head = bytearray(d[:0x40])
    sets = d[h['sets']:h['sets'] + 0x40 * h['nsets']]
    recs = d[h['rec']:h['rec'] + h['rsz'] * h['nrec']]
    tex = d[h['tex']:h['tex'] + 0x20 * h['ntex']]
    o_sets = 0x40
    o_recs = al(o_sets + len(sets))
    o_tex = al(o_recs + len(recs))
    o_mesh = al(o_tex + len(tex))
    o_data = al(o_mesh + 0x20 * h['nmesh'])
    meshes, data = bytearray(), bytearray()
    for i in range(h['nmesh']):
        n, ni, o_v, o_c, o_i, colours, mid = struct.unpack_from('>IIIIIII', d, h['mesh'] + 0x20 * i)
        parts = []
        for off, size in ((o_v, n * 40), (o_c, n * 4), (o_i, ni * 2)):
            parts.append(o_data + len(data))
            data += d[off:off + size]
            data += bytes(al(len(data)) - len(data))
        meshes += struct.pack('>IIIIIII4x', n, ni, *parts, colours, mid)
    size = o_data + len(data)
    more, o_more = b'', 0
    if struct.unpack_from('>I', d, 0x38)[0]:
        o_more = al(size)
        more = extra.moved(d, o_more)
        size = o_more + len(more)
    struct.pack_into('>12I', head, 8, h['nsets'], o_sets, h['nrec'], o_recs, h['ntex'], o_tex, h['nmesh'], o_mesh, h['rsz'], h['flags'],
                     size, o_data)
    struct.pack_into('>II', head, 0x38, o_more, len(more))
    blob = bytearray(size)
    for at, b in ((0, head), (o_sets, sets), (o_recs, recs), (o_tex, tex), (o_mesh, meshes), (o_data, data), (o_more, more)):
        if b:
            blob[at:at + len(b)] = b
    return bytes(blob)


class Pics:
    """puts the pictures of key files into a pack's list, every one only once"""

    def __init__(self, f):
        self.f, self.seen, self.stored = f, {}, {}
        for i, p in enumerate(f['pics']):
            self.stored.setdefault(self.digest(p['w'], p['h'], p['fmt'], p['full']), i)

    @staticmethod
    def digest(w, h, fmt, b):
        return hashlib.sha1(struct.pack('>HHB', w, h, fmt) + b).digest()

    def add(self, w, h, fmt, raw, tid):
        a = self.digest(w, h, fmt, raw)
        if a not in self.seen:
            img = decode(np.frombuffer(raw, np.uint8), w, h, fmt)
            best = smallest(img, fmt)
            full = encode(img, best) if best != fmt else raw
            b = self.digest(w, h, best, full)
            if b not in self.stored:
                small = half(img, best)
                self.stored[b] = len(self.f['pics'])
                self.f['pics'].append(dict(w=w, h=h, fmt=best, hfmt=small[1] if small and small[1] != best else 0, full=full,
                                           hw=small[0].shape[1] if small else w, hh=small[0].shape[0] if small else h,
                                           half=encode(*small) if small else None, id=tid))
            self.seen[a] = self.stored[b]
        return self.seen[a]


def replace(f, pics, name, d):
    """the effects of the key `name` come from the key file d; its cameras, places and models stay"""
    h = tables(d)
    used = []
    for i in range(h['ntex']):
        w, hh, fmt, _, _, _, off, n, tid = struct.unpack_from('>HHBBBBIII', d, h['tex'] + 0x20 * i)
        used.append(pics.add(w, hh, fmt, bytes(d[off:off + n]), tid))
    k = next(k for k in f['keys'] if k['name'] == name)
    k['blob'], k['tlist'] = make_blob(d), used
    return k


def view(f):
    """the content of a pack without numbers and offsets, for comparisons: (keys, places, cameras, models, order)"""
    pics = [hashlib.sha1(repr((p['w'], p['h'], p['fmt'], p['hfmt'], p['hw'], p['hh'], p['id'])).encode() + p['full'] +
                         (p['half'] or b'')).hexdigest() for p in f['pics']]
    keys = {}
    for k in f['keys']:
        b = bytearray(k['blob'])
        nt, to = struct.unpack_from('>II', b, 0x18)
        for i in range(nt):
            struct.pack_into('>I', b, to + 0x20 * i + 0x14, 0)
        keys[k['name']] = (hashlib.sha1(b).hexdigest(), [pics[t] for t in k['tlist']], k['sched'])
    return (keys, hashlib.sha1(f['place']).hexdigest(), [hashlib.sha1(c[0] + c[2]).hexdigest() for c in f['cams']],
            hashlib.sha1(f['dmmd']).hexdigest(), [k['name'] for k in f['keys']])
