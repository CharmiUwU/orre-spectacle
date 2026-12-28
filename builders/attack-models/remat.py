"""The materials of a move model for the GameCube: from a formula (matspec.py, autospec.py) to pictures, light tables and display lists.

A model keeps its geometry, skin and motion; behind them comes a block 'MX01' with one record a mesh: its pictures at their own size with the
source's coordinates (first row at the top, its scale, shift and turn), the formula of light and rim as two small pictures over (h, v), a
relief map, the reflection, second pictures, wandering coordinates and the outline's colour. Word 10 of the low part's head leads there."""
import struct

import numpy as np

import gmm
import matspec as ms
from matspec import dec, enc, tone
from section import pad

RECORD = struct.Struct('>10I5b3B2I4H6If2I12x')
FIELDS = ('flags', 'dl', 'dls', 'lo', 'hi', 'oA', 'oB', 'oC', 'ot', 'slope', 'tT', 'tN', 'tS', 'tO', 'tA', 'kT', 'kN', 'aref', 'lutA', 'lutB',
          'lw', 'lh', 'ln', 'step', 'stride', 'trA', 'trB', 'konst', 'trK', 'out', 'width', 'dl2', 'dls2')
# what a record has: a picture, a relief map, vertex colours, a reflection, a picture laid over, one added, the two light tables, a cut-out,
# blending, a colour instead of the picture, the vertices' alpha, an alpha taken away, a reflection that multiplies, an outline, (free, free), far scenery
T_, N_, VC, SPH, OVER, ADD, LA, LB, MASK, BLEND, KONST, VA, ASUB, SMUL, OUT_, _, _, FAR = [1 << i for i in range(18)]
FORMATS = {'i8': 1, 'ia8': 3, 'rgba8': 6, 'cmpr': 14}


# pictures
def tiles(a, bw, bh):
    h, w = a.shape[:2]
    H, W = -(-h // bh) * bh, -(-w // bw) * bw
    if (H, W) != (h, w):
        a = np.pad(a, ((0, H - h), (0, W - w)) + ((0, 0),) * (a.ndim - 2), mode='edge')
    return a.reshape(H // bh, bh, W // bw, bw, *a.shape[2:]).swapaxes(1, 2).reshape(-1, bh * bw, *a.shape[2:])


def u8(x):
    return np.clip(np.rint(np.asarray(x) * 255), 0, 255).astype(np.uint8)


def i8(a):
    return tiles(u8(a), 8, 4).tobytes()


def ia8(i, a):
    return tiles(np.stack([u8(a), u8(i)], 2), 4, 4).tobytes()


def rgba8(c):
    t = tiles(u8(c), 4, 4)
    return np.concatenate([np.stack([t[:, :, 3], t[:, :, 0]], 2).reshape(-1, 32), np.stack([t[:, :, 1], t[:, :, 2]], 2).reshape(-1, 32)], 1).tobytes()


def cmpr(c):
    q = u8(c)
    return gmm.cmpr.encode_cmpr(q[::-1].tobytes(), q.shape[1], q.shape[0])


def halved(a):
    return .25 * (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2])


def picture(lin, alpha, wrap, display=True, mips=True, fmt=None, cut=False):
    """a linear picture (h, w, 1 or 3), with or without alpha, as a GX texture with its smaller levels; colours are stored as displayed"""
    grey = lin.shape[2] == 1
    if fmt is None:
        fmt = ('i8' if grey else 'cmpr') if alpha is None else 'ia8' if grey else 'cmpr' if cut else 'rgba8'
    a = lin if alpha is None else np.concatenate([lin * (1 if cut else alpha[:, :, None]), alpha[:, :, None]], 2)
    share = None if alpha is None else (alpha > .5).mean()
    data, levels = b'', 0
    while True:
        q, al = a[:, :, :lin.shape[2]], None if alpha is None else a[:, :, -1]
        if al is not None and not cut:
            q = q / np.maximum(al[:, :, None], 1 / 512.)
        q = enc(q) if display else q
        if al is not None and cut and levels and share > 0:      # (cut leaves keep their share of the picture)
            al = np.clip(al * (.5 / max(np.quantile(al, 1 - share), .05)), 0, 1)
        if fmt == 'i8':
            data += i8(q[:, :, 0])
        elif fmt == 'ia8':
            data += ia8(q[:, :, 0], q[:, :, 0] if al is None else al)
        else:
            rgba = np.concatenate([np.repeat(q, 3, 2) if grey else q, (np.ones(q.shape[:2]) if al is None else al)[:, :, None]], 2)
            data += {'rgba8': rgba8, 'cmpr': cmpr}[fmt](rgba)
        data += bytes(-len(data) % 32)
        levels += 1
        if not mips or min(a.shape[:2]) <= 8 or a.shape[0] % 2 or a.shape[1] % 2:
            break
        a = halved(a)
    return dict(data=data, w=lin.shape[1], h=lin.shape[0], fmt=FORMATS[fmt], wrap=wrap, mips=levels)


def relief_picture(source, size):
    """a normal map (0 .. 1) as a GX texture of its x and y, each level of unit length again"""
    unit = lambda n: n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    a = n = unit(ms.shrink(source * 2 - 1, size))
    data, levels = b'', 0
    while True:
        q = unit(a)
        data += ia8(q[:, :, 0] * .5 + .5, q[:, :, 1] * .5 + .5)
        data += bytes(-len(data) % 32)
        levels += 1
        if min(a.shape[:2]) <= 8:
            break
        a = halved(a)
    return dict(data=data, w=n.shape[1], h=n.shape[0], fmt=FORMATS['ia8'], wrap=(1, 1), mips=levels)


def reflection_picture(sp):
    """a reflection as the share it takes of what is left to white on the display, at the body's own mean tone (rms .02 against the sum in
    linear light; a plain sum on the display would be .045 off)"""
    m = float(np.mean([dec(x).mean() for x in sp['baked']['A']]) * np.mean(sp['tex'])) if sp['baked']['A'] else .1
    s = ms.shrink(sp['sphere'], 128)
    return (enc(m + s) - enc(m)) / (1 - enc(m))


# a material: its two light tables, its relief
def parted(x, y):
    """y (samples, rows, columns, 3) as a(h, v) x + b(h, v), neither below zero; (None, None): x (samples, channels) is too even for that"""
    xx, my, mx, spread = x[:, None, None, :], y.mean(0), x.mean(0), x.var(0)
    if not (spread > 1e-5).all():
        return None, None
    a = np.maximum(((y - my) * (xx - mx)).mean(0) / spread, 0)
    b = my - a * mx
    low = b < 0
    return np.where(low, (y * xx).mean(0) / np.maximum((xx * xx).mean(0), 1e-6), a), np.where(low, 0, b)


def doubled(top, one_):
    """how often a number has to be halved to be stored"""
    return 0 if top <= one_ else 1 if top <= 2 * one_ else 2


def slope(table, k=1):
    """how much the light changes with h, for the relief; and how often it was halved"""
    rows, columns = table.shape[:2]
    line = table[min(rows - 1, int(.7 * rows))].mean(-1)
    out = np.interp(np.linspace(0, 1, 64), np.linspace(0, 1, columns), np.gradient(line, 1. / (columns - 1))) / k
    halved_ = doubled(np.abs(out).max(), 1.)
    return np.clip(out / 2 ** halved_, -1, 1), halved_


def bake(sp):
    """tables A and B with display(F(h, v, t)) ~ A(h, v) t' + B(h, v), t' = the picture as stored"""
    F, T, C, relief = sp['F'], sp.get('tex'), sp.get('const'), sp.get('nrm') is not None
    moving = sp.get('frames', 1) > 1
    out = dict(A=[], B=[], kA=0, kN=0, slope=None, step=sp.get('step', 2) if moving else 1)
    if T is not None and not moving and not relief:
        ramp = np.broadcast_to(np.linspace(.05, 1, 3)[None, :, None], (3, 3, T.shape[2]))
        seen = [F(np.full((3, 3), h), np.full((3, 3), v), ramp, 0) for h, v in ((0, 0), (1, 1), (.5, .2), (.2, .7))]
        if all(np.abs(x - seen[0]).max() < 1e-9 for x in seen):      # (no light in it: the whole formula goes into the picture)
            sp['tex'] = tone(np.array(F(np.zeros(T.shape[:2]), np.ones(T.shape[:2]), T, 0)))
            return dict(out, size=(4, 4))
    line, middle = (np.arange(64) + .5) / 64, np.full(64, .5)
    changes = lambda h, v: np.any(np.abs(np.diff(F(h, v, np.ones(3) * .5 if C is None else C, 0), axis=0)) > 1e-6)
    nh = (32 if moving else 64) if changes(line, middle) or relief else 4
    nv = (16 if moving else 64) if changes(middle, line) else 4
    nh, nv = out['size'] = sp.get('grid', (nh, nv))
    hs, vs = np.meshgrid(np.linspace(0, 1, nh), np.linspace(0, 1, nv))
    lit = lambda v, t, f: enc(tone(F(hs, v, None if t is None else np.broadcast_to(t, hs.shape + (len(t),)), f)))
    shown = lambda *a: np.broadcast_to(lit(*a), hs.shape + (3,))
    frames = range(0, sp.get('frames', 1), out['step'])
    if T is None and C is None:
        return dict(out, B=[shown(vs, None, f) for f in frames])
    if T is not None:      # (160 of its texels)
        texels = T.reshape(-1, T.shape[2])
        if sp.get('alpha') is not None:
            texels = texels[sp['alpha'].reshape(-1) > .3]
        texels = texels[np.random.default_rng(5).integers(0, len(texels), 160)]
    else:
        texels = C[None]
    x, tables = enc(texels), []
    for f in frames:
        y = np.stack([shown(vs, t, f) for t in texels])
        a, b = parted(x, y) if T is not None else (None, None)
        if a is None:
            a = np.repeat((lit(np.ones_like(hs), texels[0], f) / np.maximum(x[0], .02)).mean(-1, keepdims=True), 3, -1)
            b = np.maximum(y.mean(0) - a * x.mean(0), 0)
        tables.append((a, b))
    out['kA'] = doubled(max(a.max() for a, _ in tables), 1.02)
    k = 2 ** out['kA']
    out.update(A=[np.clip(a / k, 0, 1) for a, _ in tables], B=[b for _, b in tables])
    if relief:
        out['slope'], out['kN'] = slope(tables[0][0], k)
    return out


# the source's meshes
ATTRIBUTES = {}


def attribute(model, kind):
    """an attribute of a model's meshes that the reader leaves out (2 the tangents, 5 the third set of coordinates), in its vertex order"""
    if (model, kind) not in ATTRIBUTES:
        with open(gmm.ROM + model + '/' + model + '.gfbmdl', 'rb') as f:
            data = f.read()
        root, formats, out = gmm.FB.root(data), gmm.sword.ATTR_FMT, []
        for group in root.vtables(7):
            mesh = root.vtables(8)[group.sc(1, 'I')]
            rows = [(a.sc(0, 'I'), a.sc(1, 'I'), a.sc(2, 'I')) for a in mesh.vtables(1)]
            stride, (size, start), at, values = sum(formats[f][1] * n for _, f, n in rows), mesh.vec(2), 0, None
            for k, f, n in rows:
                if k == kind:
                    values = [struct.unpack_from('<%d%s' % (n, formats[f][0]), data, start + i * stride + at) for i in range(size // stride)]
                at += formats[f][1] * n
            for poly in mesh.vtables(0):
                out.append([values[v] for v in sorted(set(poly.vsc(1, 'H')))] if values else None)
        ATTRIBUTES[model, kind] = out
    return ATTRIBUTES[model, kind]


def meshes(row, low, gx):
    """a model's meshes as the first conversion wrote them, their materials as numbers"""
    count, L, out = row[1], struct.unpack_from('>12I', low, 0), []
    points = np.frombuffer(low, '>f4', 3 * count, L[0]).reshape(count, 3).astype(float)
    uv = np.frombuffer(gx, '>f4', 2 * count).reshape(count, 2).astype(float)
    for i in range(row[4]):
        at, size, material, flags = struct.unpack_from('>4I', low, L[5] + 16 * i)
        end, wide, corners = at + size, 4 if flags & 1 else 3, []
        while at + 3 <= end and gx[at] == 0x97:
            n, = struct.unpack_from('>H', gx, at + 1)
            corners.append(np.frombuffer(gx, '>u2', n * wide, at + 3).reshape(n, wide)[:, 0].astype(int))
            at += 3 + 2 * n * wide
        triangles = np.concatenate(corners).reshape(-1, 3)
        part = slice(triangles.min(), triangles.max() + 1)
        out.append(dict(material=material, positions=[tuple(p) for p in points[part]], uv0=[tuple(p) for p in uv[part]], triangles=triangles - part.start))
    return out


def word(colour):
    """a colour as displayed, in one word"""
    r, g, b = (int(x) for x in u8(enc(colour)))
    return r << 24 | g << 16 | b << 8 | 255


def rules(rows, frames):
    """a rule of coordinates for each frame; the last one stays"""
    return np.array([rows[min(k, len(rows) - 1)] for k in range(frames)]).astype('>f4').tobytes()


# one model
def rebuild(name, row, low, spec, src, scenery=True):
    """row: its entry in the table; low: its low part; spec: material -> formula; src: the source's meshes. Returns the new row, low part, GX part.
    scenery: what stands in for the stage is drawn as the backdrop; without it, records of one material also share their light tables"""
    nv, nb, nf = row[1:4]
    L = struct.unpack_from('>12I', low, 0)
    keep, gx = bytearray(low[:L[5]]), bytearray()
    textures, numbers, shared, recs = [], {}, {}, []
    uvA, uvB, tangents = np.zeros((nv, 2)), np.zeros((nv, 2)), np.zeros((nv, 4))
    colours = np.full((nv, 4), 255, np.uint8)

    def put(data):
        pad(gx)
        gx.extend(data)
        return len(gx) - len(data)

    def lowput(data):
        pad(keep, 16)
        keep.extend(data)
        return len(keep) - len(data)

    def texture(key, make):
        if key not in numbers:
            p = make()
            numbers[key] = len(textures)
            textures.append((put(p['data']), p))
        return numbers[key]

    def table(baked, which):
        key = which, id(baked)
        if scenery or key not in shared:
            shared[key] = put(b''.join(rgba8(np.concatenate([a, np.ones(a.shape[:2] + (1,))], 2)) for a in baked[which]))
        return shared[key]
    lo = 0
    for number, me in enumerate(src):
        n, sp = len(me['positions']), spec.get(me['material'], spec.get('*'))
        assert sp, (name, me['material'], 'no formula')
        sel, key = slice(lo, lo + n), (name, me['material'])
        at = np.array([p[:3] for p in me['positions']])
        assert np.abs(at - np.frombuffer(low, '>f4', 3 * n, L[0] + 12 * lo).reshape(n, 3)).max() <= 1e-3 * (1 + np.abs(at).max()), (name, number, 'not the same vertices')
        b = sp['baked'] = sp['baked'] if 'baked' in sp else bake(sp)
        has, blend, alpha = 0, sp.get('blend'), sp.get('alpha')
        r = dict.fromkeys(FIELDS, 0)
        r.update(tT=-1, tN=-1, tS=-1, tO=-1, tA=-1, kT=b['kA'], kN=b['kN'], lw=b['size'][0], lh=b['size'][1], step=b['step'], konst=0xFFFFFFFF, width=0.)
        u0 = np.array(me['uv0'] if me['uv0'] else [(0, 0)] * n, float)
        u1 = np.array(me['uv1'], float) if me.get('uv1') else u0
        apply = lambda rule, u: np.c_[u, np.ones(len(u))] @ rule.T
        if sp.get('tex') is not None:
            q, al = ms.shrink(sp['tex'], sp.get('size', 256)), None if alpha is None else ms.shrink(alpha, sp.get('size', 256))
            cut = al is not None and not blend
            r['tT'] = texture(key + ('T',), lambda: picture(q, al, sp.get('wrap', (1, 1)), cut=cut and q.shape[2] == 3, fmt=sp.get('fmt')))
            r['aref'] = 110 if cut else 0
            has |= T_ | (MASK if cut else 0)
        if sp.get('const') is not None:
            has |= KONST
            r['konst'] = word(sp['const'])
        if sp.get('relief') is not None:      # (a grey picture of the relief, for a reflecting body)
            has |= T_
            r['tT'] = texture(key + ('R',), lambda: picture(sp['relief'], None, (1, 1), display=False))
        if sp.get('nrm') is not None:
            has |= N_
            named = isinstance(sp['nrm'], str)
            r['tN'] = texture((name, sp['nrm'] if named else id(sp['nrm'])), lambda: relief_picture(
                ms.image(sp['nrm'], name)[:, :, :3] if named else sp['nrm'], sp.get('nrmsize', 256)))
            tangents[sel] = np.array(attribute(name, 2)[number], float)
            r['slope'] = lowput(b['slope'].astype('>f4').tobytes())
        if has & (T_ | N_):
            u = u1 if sp.get('uv1') else u0
            if sp.get('track'):
                uvA[sel] = u
                r['trA'] = lowput(rules(sp['track'], nf))
            else:
                uvA[sel] = apply(sp['uv'], u)
        if b['A'] and not all(np.abs(a - 1 / 2 ** b['kA']).max() < .004 for a in b['A']):
            has |= LA
            r['lutA'] = table(b, 'A')
        if b['B'] and max(x.max() for x in b['B']) > .004:
            has |= LB
            r['lutB'] = table(b, 'B')
        r['ln'] = max(len(b['A']), len(b['B']))
        r['stride'] = -(-r['lw'] // 4) * -(-r['lh'] // 4) * 64
        if has & T_ and not has & LA:
            r['kT'] = 0
        if sp.get('vc'):
            has |= VC
            c = np.array(me['colors'], float)
            colours[sel, :3] = u8(enc(c[:, :3] if sp['vc'] == 'rgb' else c[:, :1]))
            colours[sel, 3] = u8(c[:, 3])
        if sp.get('va'):
            has |= VA
            colours[sel, 3] = u8(np.array(me['colors'], float)[:, 3])
        if sp.get('shares') is not None:      # (what the program makes of the vertices' colours, share by share)
            first = sum(len(x['positions']) for x in src[:number] if x['material'] == me['material'])
            c = sp['shares'][first:first + n]
            has |= (VC if c[:, :3].min() < .996 else 0) | (VA if c[:, 3].min() < .996 else 0)
            colours[sel] = u8(c)
        if sp.get('sphere') is not None:
            has |= SPH
            r['tS'] = texture((name, 'S'), lambda: picture(reflection_picture(sp), None, (0, 0), display=False, mips=False))
        if sp.get('mirror') is not None:
            has |= SPH | SMUL
            r['tS'], r['kN'] = texture((name, 'S'), lambda: picture(ms.shrink(sp['mirror'], 128), None, (0, 0), mips=False)), 0
        for which, bit, slot in (('over', OVER, 'tO'), ('add', ADD, 'tA')):
            if sp.get(which) is None:
                continue
            has |= bit
            q = ms.shrink(sp[which], 256)
            veil = q.shape[2] == 4
            r[slot] = texture(key + (which,), lambda: picture(q[:, :, :3], q[:, :, 3] if veil else None, sp.get('overwrap', (1, 1)), display=False,
                                                              fmt='rgba8' if veil else 'cmpr', cut=True, mips=not veil))
            u = u1 if sp.get('over1') else u0
            if sp.get('track' + which):
                uvB[sel] = u
                r['trB'] = lowput(rules(sp['track' + which], nf))
            else:
                uvB[sel] = apply(sp['uv' + which], u)
            if which == 'add' and sp.get('kadd') is not None:
                strength = np.asarray(sp['kadd'], float)[np.minimum(np.arange(nf), len(sp['kadd']) - 1)]
                r['trK'] = lowput(b''.join(bytes([int(x)] * 3 + [255]) for x in u8(strength)))
        if sp.get('asub'):
            has |= ASUB
        if blend:
            has |= BLEND
            r['aref'] = 8
        edge = sp.get('outline')
        if edge is not None and not has & (MASK | BLEND):
            col = edge['col']
            if not edge['fixed']:
                body = np.mean([dec(np.clip(x, 0, 1)).reshape(-1, 3).mean(0) for x in (b['A'] or b['B'])], 0)
                col = col * body * (dec(enc(sp['const'])) if sp.get('const') is not None else 1)
            has |= OUT_
            r.update(out=word(col), width=1.)
        r.update(flags=has, lo=lo, hi=lo + n - 1, tris=np.array(me['triangles'], int) + lo)
        recs.append(r)
        lo += n
    assert lo == nv, (name, lo, nv, 'not all vertices')
    if scenery and max(np.linalg.norm(np.array(me['positions'], float), axis=1).max() for me in src) > 2000:
        recs = backdrop(recs, *posed(low, L, nv, nb))
    uses = lambda bits: any(r['flags'] & bits for r in recs)
    oA = put(uvA.astype('>f4').tobytes()) if uses(T_ | N_) else 0
    oB = put(uvB.astype('>f4').tobytes()) if uses(OVER | ADD) else 0
    oC = put(colours.tobytes()) if uses(VC | VA) else 0
    ot = lowput(tangents.astype('>f4').tobytes()) if uses(N_) else 0
    for r in recs:
        f = r['flags']
        streams = 1 + bool(f & (VC | VA | N_)) + bool(f & (T_ | N_)) + bool(f & (LA | LB)) + bool(f & (SPH | OVER | ADD))
        order = r['tris'][np.argsort(r['tris'].min(1), kind='stable')].reshape(-1)      # (nearer to the vertex cache's order)
        r['dl'], r['dls'] = display_list(put, order, streams)
        r['dl2'], r['dls2'] = (r['dl'] if f & OUT_ else 0), r['dls']
        if f & OUT_ and streams > 1:      # (the outline's own list: places only)
            r['dl2'], r['dls2'] = display_list(put, order, 1)
        r.update(oA=oA, oB=oB, oC=oC, ot=ot)
    pad(gx)
    pad(keep, 16)
    block = len(keep)
    keep += struct.pack('>4sIII', b'MX01', len(recs), nf, 0) + b''.join(RECORD.pack(*[r[k] for k in FIELDS]) for r in recs)
    pictures = len(keep)
    for at, p in textures:
        keep += struct.pack('>IHHBBBBI', at, p['w'], p['h'], p['fmt'], *p['wrap'], p['mips'], 0)
    pad(keep, 16)
    struct.pack_into('>7I', keep, 0x14, pictures, pictures, pictures, 0, len(textures), block, 0)
    row = list(row)
    row[4], row[7], row[10] = len(recs), len(gx), -(-(44 if uses(OUT_) else 32) * nv // 32) * 32
    return row, bytes(keep), bytes(gx)


def display_list(put, order, streams):
    data = bytearray()
    for at in range(0, len(order), 65535):
        part = order[at:at + 65535]
        data += struct.pack('>BH', 0x97, len(part)) + np.repeat(part.astype('>u2'), streams).tobytes()
    pad(data)
    return put(data), len(data)


def posed(low, L, nv, nb):
    """the vertices as they stand in the first frame, and how far from the model's own middle"""
    skin = np.frombuffer(low, 'u1', 8 * nv, L[2]).reshape(nv, 8)
    bones = np.frombuffer(low, '>f4', 12 * nb, L[3]).reshape(nb, 3, 4)
    p = np.frombuffer(low, '>f4', 3 * nv, L[0]).reshape(nv, 3)
    p = sum((skin[:, 4 + k] / 255.)[:, None] * (np.einsum('nij,nj->ni', bones[skin[:, k]][:, :, :3], p) + bones[skin[:, k]][:, :, 3]) for k in range(4))
    return p, np.linalg.norm(p, axis=1)


def backdrop(recs, p, away):
    """Scenery that stands in for the stage (Jungle Healing's forest, 77 m in radius, and its trees; other props are no larger than 17 m): what is
    farther than 6 m from the model's middle is drawn behind the Pokemon and before the arena's walls, from the outermost to the innermost. The
    ground that begins under the Pokemon is there twice: as far ground, and at its true place."""
    part = lambda r: slice(r['lo'], r['hi'] + 1)
    far = [r for r in recs if away[part(r)].min() > 600]
    near = [r for r in recs if away[part(r)].min() <= 600]
    for r in far:
        r['flags'] |= FAR
    if not far:
        return recs
    far.sort(key=lambda r: np.hypot(p[part(r), 0], p[part(r), 2]).max(), reverse=True)
    return far + [dict(r, flags=(r['flags'] | FAR) & ~OUT_) for r in near] + near
