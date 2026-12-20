"""Bake Sword effect packs into one MPTC version 2 file (layout in SPEC.md section 2).

  bake.py OUT.bin PACK [PACK ...]      (or @list.txt)

Textures are stored once (deduplicated by Sword texture id + use), converted for the GX player's display-space
maths (SPEC 3.7), sized by content (smallest power of two whose bilinear upscale stays within 3/255 RMS of the
source, at most 1024 per side and 1024x1024 texels) and written as GX I8, IA8 or RGBA8 tiles. Meshes are stored
once per Sword primitive id and shape.
Emitter records are rec.py's SCHEMA, with colour values moved to display space.
"""
import hashlib
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ['ORRE_FX']
sys.path.insert(0, HERE)
import rec   # noqa: E402
import play  # noqa: E402

GAMMA = 1 / 2.2
GX_I8, GX_IA8, GX_RGBA8 = 1, 3, 6
MAX_SIZE = 1024
MAX_TEXELS = 1024 * 1024   # was 512 x 512: 16 pictures lost detail (RMS up to 10.6/255); the owner wants none blurry
TOL = 3.0 / 255


def a32(x):
    return (x + 31) & ~31


# ------------------------------------------------------------------------------------------- texture conversion
def to_display(t, use):
    """float RGBA (h, w, 4) in display space for one use. use = 'lin' (texel used as linear light),
    'sq' (sampler squares it: stored with gamma 2), 'alpha' (only alpha / channel masks matter)"""
    a = play.tex_linear(t).copy()  # sRGB formats decoded to linear here
    if use == 'sq':
        a[..., :3] = (a[..., :3] ** 2) ** GAMMA
    elif use == 'lin':
        a[..., :3] = a[..., :3] ** GAMMA
    return a


def grey(a):
    return np.allclose(a[..., 0], a[..., 1], atol=1 / 255) and np.allclose(a[..., 0], a[..., 2], atol=1 / 255)


def choose_size(a):
    """smallest power-of-two size (per axis) whose bilinear upscale is within TOL RMS of the source; at most
    MAX_SIZE per axis and MAX_TEXELS in all (a 1024x128 strip keeps its 1024)"""
    h, w = a.shape[:2]
    p2 = lambda v: 1 << max(3, int(v - 1).bit_length())  # noqa: E731  GX repeat/mirror need powers of two
    W, H = min(p2(w), MAX_SIZE), min(p2(h), MAX_SIZE)
    while W * H > MAX_TEXELS:
        if W >= H:
            W //= 2
        else:
            H //= 2
    best = (W, H)
    src = a if (w, h) == best else resize(a, *best)
    for sh in range(1, 7):
        cw, ch = max(8, W >> sh), max(8, H >> sh)
        back = resize(resize(src, cw, ch), W, H)
        err = math.sqrt(float(((back - src) ** 2).mean()))
        if err <= TOL:
            best = (cw, ch)
        else:
            break
    return best


def resize(a, w, h):
    out = np.zeros((h, w, a.shape[2]), np.float32)
    for c in range(a.shape[2]):
        im = Image.fromarray(a[..., c].astype(np.float32), 'F')
        out[..., c] = np.asarray(im.resize((w, h), Image.BILINEAR if w > a.shape[1] else Image.BOX))
    return out


def gx_tiles(img8, fmt):
    """img8 uint8 (h, w, k) -> GX tiled bytes. I8 8x4 tiles; IA8 4x4 tiles of (A, I); RGBA8 4x4 tiles, 32 bytes AR
    then 32 bytes GB."""
    h, w = img8.shape[:2]
    out = bytearray()
    if fmt == GX_I8:
        for ty in range(0, h, 4):
            for tx in range(0, w, 8):
                out += img8[ty:ty + 4, tx:tx + 8, 0].tobytes()
    elif fmt == GX_IA8:
        for ty in range(0, h, 4):
            for tx in range(0, w, 4):
                blk = img8[ty:ty + 4, tx:tx + 4]
                out += np.stack([blk[..., 1], blk[..., 0]], -1).tobytes()  # A then I
    else:
        for ty in range(0, h, 4):
            for tx in range(0, w, 4):
                blk = img8[ty:ty + 4, tx:tx + 4]
                out += np.stack([blk[..., 3], blk[..., 0]], -1).tobytes()
                out += np.stack([blk[..., 1], blk[..., 2]], -1).tobytes()
    return bytes(out)


class TexTable:
    """one entry per Sword texture id. Stored values are the texture's own (no gamma change); the player applies
    the display-space approximation per emitter slot (record field tex_gamma, SPEC 3.7)."""

    def __init__(self):
        self.items = []
        self.index = {}

    def add(self, t):
        key = t['id']
        if key in self.index:
            return self.index[key]
        a = play.tex_linear(t).copy()
        if t['srgb']:  # keep sRGB pictures' own (display) values
            a[..., :3] = np.where(a[..., :3] <= 0.0031308, a[..., :3] * 12.92,
                                  1.055 * np.clip(a[..., :3], 0, 1) ** (1 / 2.4) - 0.055)
        g = grey(a)
        alpha_is_r = np.allclose(a[..., 3], a[..., 0], atol=1 / 255)
        w, h = choose_size(a)
        small = resize(a, w, h) if (w, h) != (a.shape[1], a.shape[0]) else a
        q = np.clip(small * 255 + 0.5, 0, 255).astype(np.uint8)
        if g and alpha_is_r:
            fmt, img = GX_I8, q[..., :1]                       # I = R = A (GX samples I8 as I,I,I,I)
        elif g:
            fmt, img = GX_IA8, np.stack([q[..., 0], q[..., 3]], -1)
        else:
            fmt, img = GX_RGBA8, q
        data = gx_tiles(img, fmt)
        it = {'key': key, 'name': t['name'], 'id': int(t['id'], 16), 'fmt': fmt, 'w': w, 'h': h, 'data': data,
              'src': (a.shape[1], a.shape[0]), 'srgb': bool(t['srgb'])}
        self.index[key] = len(self.items)
        self.items.append(it)
        return self.index[key]


def tex_gamma(r, s, t):
    """1 = the player bends this slot's colour input towards display space with x*(2-x) (SPEC 3.7)"""
    if r['square_rgb'][s] or t['srgb']:
        return 0
    return 1 if (r['color_proc'] != 0 and r['tex_cin'][s] != 1) else 0


# ------------------------------------------------------------------------------------------- colours to display
def colour_to_display(r):
    r = dict(r)
    g = lambda v: max(0.0, v) ** GAMMA  # noqa: E731
    c = list(r['color'])
    for k in (0, 1, 2, 4, 5, 6):
        c[k] = g(c[k])
    r['color'] = c
    cv = list(r['curves'])
    for curve_i in (0, 2):  # colour 0, colour 1 keys: x y z are rgb
        for k in range(8):
            o = curve_i * 32 + 4 * k
            for j in range(3):
                cv[o + j] = g(cv[o + j])
    r['curves'] = cv
    for key in ('em_color0', 'em_color1'):
        v = list(r[key])
        r[key] = [g(v[0]), g(v[1]), g(v[2]), v[3]]
    an = list(r['anim'])
    for k in range(8):
        tgt = an[36 * k]
        if tgt >= 0 and rec.ANIM_TARGETS[int(tgt)] in ('EAC0', 'EAC1'):
            for kk in range(8):
                o = 36 * k + 4 + 4 * kk
                for j in range(3):
                    an[o + j] = g(an[o + j])
    r['anim'] = an
    r['color_scale'] = g(r['color_scale'])
    return r


# ------------------------------------------------------------------------------------------- meshes
def mesh_bytes(m):
    pos = np.asarray(m['pos'], np.float32)[:, :3]
    n = len(pos)
    nrm = m.get('nrm')
    nrm = np.asarray(nrm, np.float32)[:, :3] if nrm is not None else np.zeros((n, 3), np.float32)
    uv = m.get('uv')
    uv = np.asarray(uv, np.float32)[:, :2] if uv is not None else np.zeros((n, 2), np.float32)
    uv1 = m.get('uv1')
    uv1 = np.asarray(uv1, np.float32)[:, :2] if uv1 is not None else uv
    col = m.get('col')
    col = np.clip(np.asarray(col, np.float32)[:, :4] * 255 + 0.5, 0, 255).astype(np.uint8) if col is not None \
        else np.full((n, 4), 255, np.uint8)
    idx = np.asarray(m['idx'], np.int64).ravel()
    assert n <= 65535 and idx.max() < n
    vb = np.concatenate([pos, nrm, uv, uv1], 1).astype('>f4').tobytes()
    return n, len(idx), vb, col.tobytes(), idx.astype('>u2').tobytes()


# ------------------------------------------------------------------------------------------- thinning
CAP_PARTICLES = 160      # per emitter, live at once (reference player, 300 frames, no stop)
CAP_TRIANGLES = 60000    # per emitter, live at once
SET_PARTICLES = 500      # per set (pack), live at once: the port's pool must hold the sets of a script together
SET_TRIANGLES = 120000   # per set, live at once


def thin(P, log=print):
    """Sword's GPU emitters can keep thousands of particles alive; the GX player cannot. For each emitter whose
    simulated peak is over the caps, emit k times fewer: circle-step volumes keep their ring (fewer, wider-spaced
    copies), others emit every k-th time. Returns {record index: (k, what was changed)}."""

    out = {}
    for _ in range(3):
        tot_p, tot_t, _, per = live_counts(P.name, 300, pack=P)
        tri_of = {}
        for r in P.records:
            tri_of[r['name']] = (len(P.meshes[r['mesh']]['idx']) // 3) if r['mesh'] >= 0 else 2
        kset = max(1.0, tot_p / SET_PARTICLES, tot_t / SET_TRIANGLES)
        changed = False
        for i, r in enumerate(P.records):
            n = per.get(r['name'], 0)
            k = max(n / CAP_PARTICLES, n * tri_of[r['name']] / CAP_TRIANGLES)
            if kset > 1.0 and (n >= 24 or n * tri_of[r['name']] >= 2000):  # the set is over: thin its big emitters
                k = max(k, kset)
            if k <= 1.0:
                continue
            changed = True
            if r['volume'] == 2 and r['div_circle'][0] > 1:
                # keep the ring: emit whole rings less often (up to half the particle life apart), and only then
                # fewer copies round the ring
                step = max(1, r['emit_step'])
                k_step = min(k, max(1.0, (r['life'] / 2.0) / step))
                ns = int(math.ceil(step * k_step))
                k_div = k / (ns / step)
                nd = max(1, int(round(r['div_circle'][0] / k_div))) if k_div > 1.0 else r['div_circle'][0]
                what = 'div_circle %d -> %d; emit_step %d -> %d' % (r['div_circle'][0], nd, r['emit_step'], ns)
                r['div_circle'] = [nd, r['div_circle'][1]]
                r['emit_step'] = ns
            elif r['rate'] > 1:
                nr = max(1.0, r['rate'] / k)
                what = 'rate %r -> %r' % (r['rate'], nr)
                r['rate'] = nr
            else:
                ns = int(math.ceil(r['emit_step'] * k))
                what = 'emit_step %d -> %d' % (r['emit_step'], ns)
                r['emit_step'] = ns
            prev = out.get(i, (1.0, ''))
            out[i] = (prev[0] * k, (prev[1] + '; ' if prev[1] else '') + what)
            log('  thin %s/%s: peak %d particles x %d tris -> %s' % (P.name, r['name'], n, tri_of[r['name']], what))
        if not changed:
            break
    return out


THIN_CACHE = {}


def thinned_pack(name, thinning):
    P = play.Pack(name)
    for i, v in thinning.get(name, {}).items():
        changes = v[1] if isinstance(v, (tuple, list)) else v
        r = P.records[int(i)]
        for ch in changes.split('; '):
            field, a, _, b = ch.split()[0], ch.split()[1], ch.split()[2], ch.split()[3]
            if field == 'div_circle':
                r['div_circle'] = [int(b), r['div_circle'][1]]
            elif field == 'rate':
                r['rate'] = float(b)
            else:
                r['emit_step'] = int(b)
    return P


# ------------------------------------------------------------------------------------------- write
def bake(packs, out_path, log=print):
    tex = TexTable()
    meshes, mesh_ix = [], {}
    sets, records = [], []
    thinning = {}
    for name in packs:
        if name in THIN_CACHE:  # same pack in an earlier bake of this run: same thinning, no new simulation
            P = thinned_pack(name, {name: THIN_CACHE[name]})
            if THIN_CACHE[name]:
                thinning[name] = dict(THIN_CACHE[name])
        else:
            P = play.Pack(name)
            th = thin(P, log)
            THIN_CACHE[name] = {str(i): v[1] for i, v in th.items()}
            if th:
                thinning[name] = dict(THIN_CACHE[name])
        first = len(records)
        for r in P.records:
            r = dict(r)
            if r['mesh'] >= 0:
                m = P.meshes[r['mesh']]
                # one mesh id can name different shapes in different packs: key on the id AND the content
                key = (m['id'], hashlib.sha1(np.asarray(m['pos'], np.float32)[:, :3].tobytes() +
                                             np.asarray(m['idx'], np.int64).tobytes()).hexdigest())
                if key not in mesh_ix:
                    mesh_ix[key] = len(meshes)
                    meshes.append(m)
                r['mesh'] = mesh_ix[key]
            tx, tg = [], []
            for s, ti in enumerate(r['tex']):
                tx.append(tex.add(P.textures[ti]) if ti >= 0 else -1)
                tg.append(tex_gamma(r, s, P.textures[ti]) if ti >= 0 else 0)
            r['tex'] = tx
            r['tex_gamma'] = tg
            if r['parent'] >= 0:
                r['parent'] += first
            if r['first_child'] >= 0:
                r['first_child'] += first
            records.append(colour_to_display(r))
        sets.append({'name': name, 'first': first, 'count': len(P.records), 'top': len(P.top),
                     'missing': P.missing,
                     'tex': sorted(set(t for r in records[first:] for t in r['tex'] if t >= 0)),
                     'mesh': sorted(set(r['mesh'] for r in records[first:] if r['mesh'] >= 0))})
    # layout
    H = 0x40
    sets_off = H
    rec_off = a32(sets_off + 0x40 * len(sets))
    tex_off = a32(rec_off + rec.REC_SIZE * len(records))
    mesh_off = a32(tex_off + 0x20 * len(tex.items))
    data_off = a32(mesh_off + 0x20 * len(meshes))
    blob = bytearray()
    tex_recs = []
    for it in tex.items:
        o = data_off + len(blob)
        blob += it['data']
        blob += b'\0' * (a32(len(blob)) - len(blob))
        tex_recs.append(struct.pack('>HHBBBBIII12x', it['w'], it['h'], it['fmt'], 0, 0, 0, o, len(it['data']),
                                    it['id']))
    mesh_recs = []
    for m in meshes:
        n, ni, vb, cb, ib = mesh_bytes(m)
        o_v = data_off + len(blob); blob += vb; blob += b'\0' * (a32(len(blob)) - len(blob))
        o_c = data_off + len(blob); blob += cb; blob += b'\0' * (a32(len(blob)) - len(blob))
        o_i = data_off + len(blob); blob += ib; blob += b'\0' * (a32(len(blob)) - len(blob))
        has_col = 1 if m.get('col') is not None else 0
        mesh_recs.append(struct.pack('>IIIIIII4x', n, ni, o_v, o_c, o_i, has_col, m['id'] & 0xFFFFFFFF))
    total = data_off + len(blob)
    out = bytearray(total)
    struct.pack_into('>4sIIIIIIIIIIIII8x', out, 0, b'MPTC', 2, len(sets), sets_off, len(records), rec_off,
                     len(tex.items), tex_off, len(meshes), mesh_off, rec.REC_SIZE, 1, total, data_off)
    for i, s in enumerate(sets):
        nm = s['name'].encode()[:47]
        struct.pack_into('>48sHHHH8x', out, sets_off + 0x40 * i, nm, s['first'], s['count'], s['top'], 0)
    for i, r in enumerate(records):
        out[rec_off + rec.REC_SIZE * i:rec_off + rec.REC_SIZE * (i + 1)] = rec.pack(r)
    for i, b in enumerate(tex_recs):
        out[tex_off + 0x20 * i:tex_off + 0x20 * (i + 1)] = b
    for i, b in enumerate(mesh_recs):
        out[mesh_off + 0x20 * i:mesh_off + 0x20 * (i + 1)] = b
    out[data_off:] = blob
    open(out_path, 'wb').write(out)
    tex_bytes = sum(len(it['data']) for it in tex.items)
    info = {'file': out_path, 'bytes': total, 'sets': len(sets), 'emitters': len(records),
            'textures': len(tex.items), 'texture_bytes': tex_bytes, 'meshes': len(meshes),
            'mesh_bytes': total - data_off - tex_bytes, 'record_bytes': rec.REC_SIZE * len(records),
            'texture_list': [{'name': it['name'], 'fmt': {1: 'I8', 3: 'IA8', 6: 'RGBA8'}[it['fmt']],
                              'size': [it['w'], it['h']], 'source': list(it['src'])} for it in tex.items],
            'missing': {s['name']: s['missing'] for s in sets if s['missing']},
            'thinning': thinning,
            'pack_parts': {s['name']: {'records': s['count'] * rec.REC_SIZE, 'tex': s['tex'], 'mesh': s['mesh']}
                           for s in sets},
            'tex_bytes_each': [len(it['data']) for it in tex.items],
            'mesh_bytes_each': [len(b''.join(mesh_bytes(m)[2:])) for m in meshes],
            'pack_bytes': {s['name']: s['count'] * rec.REC_SIZE + sum(len(tex.items[t]['data']) for t in s['tex'])
                           + sum(len(b''.join(mesh_bytes(meshes[m])[2:])) for m in s['mesh'])
                           for s in sets}}
    log('%s: %d bytes, %d sets, %d emitters, %d textures (%d bytes), %d meshes' % (
        out_path, total, len(sets), len(records), len(tex.items), tex_bytes, len(meshes)))
    return info


# ------------------------------------------------------------------------------------------- reading it back

import collections
module=sys.modules[__name__]
def gx_tiles(img,fmt):
    h,w,c=img.shape
    ww=8 if fmt==module.GX_I8 else 4
    tiles=img.reshape(h//4,4,w//ww,ww,c).transpose(0,2,1,3,4)
    if fmt==module.GX_I8:return tiles.tobytes()
    if fmt==module.GX_IA8:return tiles[...,::-1].tobytes()
    return np.stack([tiles[..., [3,0]],tiles[..., [1,2]]],axis=2).tobytes()
module.gx_tiles=gx_tiles
saved_add=module.TexTable.add
tile_cache=collections.OrderedDict()
def addtex(self,t):
    k=t['id']
    if k in self.index:return self.index[k]
    if k in tile_cache:
        tile_cache.move_to_end(k)
        self.index[k]=len(self.items)
        self.items.append(tile_cache[k])
        return self.index[k]
    i=saved_add(self,t)
    tile_cache[k]=self.items[i]
    while len(tile_cache)>160:tile_cache.popitem(last=False)
    return i
module.TexTable.add=addtex

edits=[]
def adjust(P):
    done=set()
    for r in P.records:
        n,mid=r['name'],r['mesh']
        if mid>=0 and P.name in ('ew444_rock','ew414_rock') and ('pillar'in n or 'rock'in n):
            m=P.meshes[mid]
            if mid not in done:
                done.add(mid)
                norm=np.array(m['nrm'],float)[:,:3]
                pos=np.array(m['pos'],float)[:,:3]
                normal=norm/np.maximum(1.e-6,np.linalg.norm(norm,axis=1)[:,None])
                height=(pos[:,1]-pos[:,1].min())/max(1.e-5,np.ptp(pos[:,1]))
                key=normal@np.array([-.63,.72,.29])
                fill=normal@np.array([.8,.2,.45])
                light=(.36+.47*np.maximum(0,key)+.17*np.maximum(0,fill))*(.66+.34*height)
                stone=[.89,.64,.42] if P.name=='ew414_rock' else [.68,.63,.60]
                col=light[:,None]*stone+(.22*np.clip(1.-np.abs(height-.85)*6,0.,1.)[:,None])*np.array([.9,.67,.43])
                m['col']=np.c_[col,np.ones(len(pos))]
            r.update(tex=[-1]*3,prim_cin=0,prim_ain=2,color_proc=1,alpha_proc=0,
                     color_type=[0,0],alpha_type=[0,0],color=[1.]*8,alpha_threshold=.01,
                     depth_test=1,depth_write=1,cull=0,custom=0,fresnel_on=0,color_scale=1.,
                     em_color0=[1.]*4,em_color1=[1.]*4)
            edits.append([P.name,n,'solid rock using baked facet lighting'])
        elif P.name=='ew370_cam':
            r.update(depth_write=0,depth_test=0,blend=2,size=[258.,194.,180.])
            r['color'][3]=.125
            edits.append([P.name,n,'attenuate full-view vignette'])
        elif P.name.startswith('ew370_df_hit') and n in ('glow','line','glow_Copy1'):
            r['color'][3]*=.64
            r['curves'][32:64:4]=[v*.64 for v in r['curves'][32:64:4]]
            edits.append([P.name,n,'reduce intensity of additive accents'])
        elif mid<0 and max(r['tex'])<0 and n.lower() in ('null','scale_null','flash_point','flash_point_copy1','point_kiseki','pos_exp'):
            r['color'][3]=0.
            r['alpha_type'][0]=0
            edits.append([P.name,n,'locator emits children with invisible parent'])
        if r['shader_type']==1 and mid<0 and not r['rate']:
            edits.append([P.name,n,'skip unsupported refraction-only quad'])
    return P
old_pack=play.Pack
def pack(name):return adjust(old_pack(name))
play.Pack=pack

def live_counts(name,frames,pack,series=False):
    """Count births, deaths, child emitters and mesh load over the authored playback."""
    rlist=pack.records
    t=np.arange(frames)
    total=np.zeros(frames,float); tri=np.zeros(frames,float)
    per={}
    births=[]
    for i,r in enumerate(rlist):
        a=r['emit_start']; every=max(1,r['emit_step'])
        acts=(t>=a)&((t-a)%every==0)
        if r['one_time']:acts&=t<a+r['emit_duration']
        rate=r['rate']
        life=r['life']
        for off in range(0,len(r['anim']),36):
            tr=r['anim'][off:off+36]
            if tr[0] in (3,9) and tr[2]:
                x=np.array(tr[4:4+int(tr[2])*4]).reshape(-1,4)
                vals=np.interp((t%tr[3] if tr[1] and tr[3] else t),x[:,3],x[:,0])
                if tr[0]==3:rate=vals
                else:life=max(life,float(vals.max()))
        nr=np.floor(np.cumsum(acts*rate)+1.e-6)
        new=np.diff(nr,prepend=0.)
        if r['volume']==2:new*=max(1,r['div_circle'][0])
        par=r['parent']
        if par>=0:
            born,span=births[par]
            # The conservative thinning simulation keeps the last tick.
            # For runtime checks, match dx_step_inst's pre-child expiry.
            cut=max(0,span-1) if series and not rlist[par]['infinite_life'] else span
            new[cut:]=0.
            new=np.convolve(new,born)[:frames]
        life=frames if r['infinite_life'] else min(frames,max(1,math.ceil(life)))
        births.append((new,life))
        alive=np.cumsum(new)
        alive[life:]-=alive[:-life].copy()
        total+=alive
        tri+=alive*(len(pack.meshes[r['mesh']]['idx'])//3 if r['mesh']>=0 else 2)
        per[r['name']]=max(per.get(r['name'],0),int(alive.max()))
    if series:return total,tri,births
    return int(total.max()),int(tri.max()),int(total.argmax()),per
