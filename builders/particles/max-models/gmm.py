"""Build the DMMD model section for Max and G-Max effects from the supplied Sword data.

The DMXK header's words 0x2C / 0x30 (unused in version 1) give the section's offset and size; a game without the move
models' code reads the file exactly as pack 3 (every earlier byte is pack 3's).

section  'DMMD', u32 1, nmodel, model_off, nkey, key_off, low_size (the part the host keeps in the port's memory:
         [0, low_size)), u32 0                                                                         (0x20)
model    char[32] name, u32 nverts, nbones (matrices a frame), nframes, nsub, low_off, gx_off, gx_size, flags (1 no
         drawing: a locator), attach (bone matrix index of the 'locator' joint, else 0xFFFFFFFF), dyn_size (one ring
         buffer: nverts x 20, 32-aligned), u32 0 0                                                           (0x50)
 low     pos f32x3 [nverts], nrm f32x3 [nverts], skin u8 bone[4] + u8 weight[4] [nverts], anim f32[nframes][nbones][12]
         (row-major 3x4: model space of the drawn vertices), att f32[nframes][12] (the attach joint's matrix), sub
         [nsub] (0x10: u32 dl_off (in gx), dl_size, mat (index), flags 1 textured), mat [nmat] (0x80, below), tex [4]
         (0x10: u32 gx_off, u16 w, h, u8 fmt, wrap_s, wrap_t, 0, u32 0)
         model low header (0x30): u32 pos, nrm, skin, anim, att, sub, mat, tex, nmat, ntex, 0, 0 (offsets from the
         model's low start)
 mat     f32 base rgb, shadow rgb, fresnel rgb, fresnel power, fresnel strength, highlight rgb, alpha, s32 tex, u8 ramp[64],
         u32 param ids of the c144/c145 targets are the names' (FresnelColor 1, FresnelStrengthCol 2, FresnelPowerCol 3,
         Tex01_Multiply_Color 4, ConstantColor01 5)
 gx      uv f32x2 [nverts] (32-aligned), display lists (GX_TRIANGLES on VAT 7: pos, clr0, clr1 [, tex0] as u16 indices),
         textures (GX I8 or CMPR)
key      char[32] name, u32 nobj, obj_off, u32 nscr, scr_off, u32 ncam, cam_off, 0, 0                         (0x40)
camera   s16 from, to, u16 command (47 a world key; 50 the start of a Pokemon-frame key), u8 size, u8 ease, f32 eye
         xyz, target xyz, fov, u8 rel (1: offsets in the camera's own axes from the camera of the moment), 3 bytes 0                                                                    (0x28)
object   s16 group, s16 model (-1 a locator without a model), s16 from, to (its c120 span), u8 size (0, 62, 63),
         u8 0, u16 nev, u32 ev_off, f32 anim speed (c150, 1), s16 motion start frame, s16 0               (0x18)
event    s16 from, to, u16 command (Sword's row: 124 125 128 129 132 134 141 143 144 145 150 155), u8 size, u8 ease,
         u8 mode, u8 mask (x 1, y 2, z 4), u8 i0, u8 i1, f32 v[5]                                         (0x20)
         c125: i0 who, i1 point, v offset xyz; c144/c145: i0 material, i1 parameter id, v value(s)
screen   (the key's nscr events, same layout) c197 v rgba 0-1 (fade to), c196 (fade back), c332 i0 on/off, c333 v rgb +
         strength (the background's colour), c337 v amount, rgb, (2nd word) (a flash), c341 (the background back),
         c14 i0 who i1 shown (the user / the target hidden or shown: the host's)
"""
import json
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
G = os.environ['ORRE_RUN']
ROM = os.environ['ORRE_SWORD']+'/bin/battle/waza/model/'
CONV = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'gmax-models')
PACK3 = os.path.join(G,'max-base.bin')
RETURN_KEYS = ('return', 'return-switch', 'return-faint')   # (screen and Pokemon colour events only: GAME plays the rest)
sys.path.insert(0, HERE)
sys.path.insert(0, CONV)
sys.path.insert(0, os.environ['ORRE_SCRIPTS'])
import mscript as M  # noqa: E402
import sword  # noqa: E402
import bntx  # noqa: E402
from fb import T as FB  # noqa: E402
import textures as cmpr  # noqa: E402

MODEL_CMDS = (124, 125, 128, 129, 132, 134, 141, 143, 144, 145, 150, 155)
PARAMS = {'FresnelColor': 1, 'FresnelStrengthCol': 2, 'FresnelPowerCol': 3, 'Tex01_Multiply_Color': 4,
          'Tex01_Mlutiply_Color': 4, 'ConstantColor01': 5}
GX_I8, GX_CMPR = 1, 14
WRAP = {0: 1, 1: 0, 2: 2, 3: 0}   # Sword's model wrap (0 repeat 1 clamp 2 mirror) -> GX (0 clamp 1 repeat 2 mirror)


def al(n, a=32):
    return (n + a - 1) // a * a


def srgb(v):
    return [max(0.0, x) for x in v]   # (kept linear: the player lights in linear and converts once)


# ------------------------------------------------------------------ skeleton and motion
def srt(s, r, t):
    cx, cy, cz = [math.cos(a) for a in r]
    sx, sy, sz = [math.sin(a) for a in r]
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    m = np.eye(4)
    m[:3, :3] = Rz @ Ry @ Rx @ np.diag(s)
    m[:3, 3] = t
    return m


def world(sk, local):
    W = [None] * len(sk)
    for i, b in enumerate(sk):
        p = b['parent_index']
        W[i] = (W[p] @ local[i]) if 0 <= p < len(sk) and p != i and W[p] is not None else local[i]
    return W


def anim_worlds(sk, motion, k):
    out = []
    for b in sk:
        tr = motion['bones'].get(b['name']) if motion else None
        if not tr:
            out.append(srt(b['scale'], b['rotation'], b['translation']))
            continue
        t = tr['tracks']

        def g(c, d):
            return t[c][min(k, len(t[c]) - 1)][1] if t[c] else d
        out.append(srt([g(0, b['scale'][0]), g(1, b['scale'][1]), g(2, b['scale'][2])],
                       [g(3, b['rotation'][0]), g(4, b['rotation'][1]), g(5, b['rotation'][2])],
                       [g(6, b['translation'][0]), g(7, b['translation'][1]), g(8, b['translation'][2])]))
    return world(sk, out)


# ------------------------------------------------------------------ textures
def gx_i8(px, w, h):
    a = px[:, :, 0].astype(np.uint8)
    return a.reshape(h // 4, 4, w // 8, 8).transpose(0, 2, 1, 3).tobytes()


def gx_texture(name, path):
    t = [x for x in bntx.textures(open(path, 'rb').read()) if x['name'] == name][0]
    w, h, rgba = bntx.decode(t)
    px = np.frombuffer(rgba, np.uint8).reshape(h, w, 4)
    grey = np.abs(px[:, :, 0].astype(int) - px[:, :, 1]).max() <= 2 and np.abs(px[:, :, 0].astype(int) - px[:, :, 2]).max() <= 2
    opaque = px[:, :, 3].min() >= 250
    if grey and opaque:
        return {'w': w, 'h': h, 'fmt': GX_I8, 'data': gx_i8(px, w, h), 'src': t['format']}
    flipped = px[::-1].tobytes()   # (encode_cmpr takes rows bottom-up and writes GX's top-down)
    return {'w': w, 'h': h, 'fmt': GX_CMPR, 'data': cmpr.encode_cmpr(flipped, w, h), 'src': t['format']}


def baked_relief(name, path):
    """a normal map's relief as a grey I8 texture: n . L with a raking L in tangent space, stretched to 0.45 .. 1 (mean kept)"""
    t = [x for x in bntx.textures(open(path, 'rb').read()) if x['name'] == name][0]
    w, h, rgba = bntx.decode(t)
    px = np.frombuffer(rgba, np.uint8).reshape(h, w, 4).astype(np.float32)
    n = px[:, :, :3] / 127.5 - 1.0
    n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    L = np.array([0.55, 0.55, 0.63], np.float32)   # (a raking light: the map is shallow)
    L /= np.linalg.norm(L)
    s = (n * L).sum(axis=2)
    lo, hi = np.percentile(s, 3), np.percentile(s, 97)   # (its relief stretched to 0.45 .. 1)
    s = 0.45 + 0.55 * np.clip((s - lo) / max(float(hi - lo), 1e-6), 0.0, 1.0)
    while w > 256:   # (a 2 x 2 mean per halving: 64 KB at most in the game's heap)
        s = 0.25 * (s[0::2, 0::2] + s[1::2, 0::2] + s[0::2, 1::2] + s[1::2, 1::2])
        h, w = h // 2, w // 2
    g = np.repeat((s * 255.0 + 0.5).clip(0, 255).astype(np.uint8)[:, :, None], 4, axis=2)
    return {'w': w, 'h': h, 'fmt': GX_I8, 'data': gx_i8(g, w, h), 'src': t['format'] + ' normal map baked',
            'mean': float(s.mean())}


def ramp_of(name, folder):
    for f in os.listdir(folder):
        if f == name + '.bntx':
            t = bntx.textures(open(os.path.join(folder, f), 'rb').read())[0]
            w, h, rgba = bntx.decode(t)
            px = np.frombuffer(rgba, np.uint8).reshape(h, w, 4)
            row = px[0, :, 0].astype(float)
            idx = np.linspace(0, w - 1, 64).round().astype(int)
            return bytes(row[idx].astype(np.uint8))
    return None


def find_bntx(name):
    for d in sorted(os.listdir(ROM)):
        p = os.path.join(ROM, d, name + '.bntx')
        if os.path.exists(p):
            return p
    return None


# ------------------------------------------------------------------ one model (+ its motion)
TEX_CACHE = {}


def convert_model(name, motion_name):
    folder = ROM + name
    data = open(os.path.join(folder, name + '.gfbmdl'), 'rb').read()
    mdl = sword.read_model(data)
    sk = mdl['skeleton']
    # meshes with skin indices are in model space; the others in their bone's (gfbmdl: no attr 11)
    r = FB.root(data)
    skinned_group = {}
    for gi, g in enumerate(r.vtables(7)):
        me = r.vtables(8)[g.sc(1, 'I')]
        skinned_group[gi] = any(a.sc(0, 'I') == 11 for a in me.vtables(1))
    motion = None
    if motion_name:
        motion = sword.read_motion(open(ROM + 'anm/' + motion_name + '.gfbanm', 'rb').read(), fps_out=60)
    nframes = (motion['frames'] + 1) if motion else 1
    bindW = world(sk, [srt(b['scale'], b['rotation'], b['translation']) for b in sk])
    # the vertices, their bones
    pos, nrm, uv, skin, subs = [], [], [], [], []
    used = []    # (bone, skinned)
    mats = list(mdl['materials'].values())
    mat_index = {m['name']: i for i, m in enumerate(mats)}
    gi_of_mesh = []
    for mi, me in enumerate(mdl['meshes']):
        gi = int(me['name'].rsplit('_', 1)[1])
        sk_on = skinned_group.get(gi, False)
        base = len(pos)
        m = mdl['materials'][me['material']]
        tex_key = next((k for k in m['maps'] if k.startswith('Tex01')), None) or \
            next((k for k in m['maps'] if k.startswith('Tex02')), None)
        pre = tex_key[:5] if tex_key else None
        su = m['values'].get(pre + 'ScaleU', 1.0) if pre else 1.0
        sv = m['values'].get(pre + 'ScaleV', 1.0) if pre else 1.0
        tu = m['values'].get(pre + 'TranslateU', 0.0) if pre else 0.0
        tv = m['values'].get(pre + 'TranslateV', 0.0) if pre else 0.0
        su = su or 1.0
        sv = sv or 1.0
        for k in range(len(me['positions'])):
            pos.append(me['positions'][k][:3])
            n = me['normals'][k] if me['normals'] else (0.0, 1.0, 0.0)
            nrm.append(n[:3])
            u0 = me['uv0'][k] if me['uv0'] else (0.0, 0.0)
            uv.append((u0[0] * su + tu, u0[1] * sv + tv))
            ws = sorted(me['weights'][k], key=lambda x: -x[1])[:4]
            ids = []
            for b, w in ws:
                key = (b, sk_on)
                if key not in used:
                    used.append(key)
                ids.append((used.index(key), w))
            tot = sum(w for _, w in ids) or 1.0
            q = [int(round(255 * w / tot)) for _, w in ids]
            q[0] += 255 - sum(q)
            bi = [i for i, _ in ids] + [0] * (4 - len(ids))
            bw = q + [0] * (4 - len(q))
            skin.append(bytes(bi) + bytes(bw))
        tris = [(base + a, base + b, base + c) for a, b, c in me['triangles']]
        subs.append({'mat': mat_index[me['material']], 'tris': tris, 'tex_key': tex_key})
        gi_of_mesh.append(gi)
    if len(used) > 255:
        raise ValueError('%s: %d bones' % (name, len(used)))
    # matrices per frame (model space of the drawn vertices): rigid bones their world, skinned world x bind^-1
    att_bone = next((i for i, b in enumerate(sk) if b['name'] == 'locator'), None)
    anim = np.zeros((nframes, len(used), 12), np.float32)
    att = np.zeros((nframes, 12), np.float32)
    for k in range(nframes):
        W = anim_worlds(sk, motion, k) if motion else bindW
        for j, (b, skd) in enumerate(used):
            m = W[b] @ np.linalg.inv(bindW[b]) if skd else W[b]
            anim[k, j] = m[:3, :4].reshape(12)
        a = W[att_bone] if att_bone is not None else np.eye(4)
        att[k] = a[:3, :4].reshape(12)
    # materials
    texs = []
    tex_index = {}
    mat_blobs = []
    for m in mats:
        tex_key = next((k for k in m['maps'] if k.startswith('Tex01')), None) or \
            next((k for k in m['maps'] if k.startswith('Tex02')), None)
        ti = -1
        if tex_key:
            tn = m['maps'][tex_key]
            if tn not in tex_index:
                if tn not in TEX_CACHE:
                    TEX_CACHE[tn] = gx_texture(tn, find_bntx(tn))
                t = dict(TEX_CACHE[tn])
                ws, wt = m['wraps'].get(tex_key, (0, 0))
                t['wrap'] = (WRAP.get(ws, 1), WRAP.get(wt, 1))
                tex_index[tn] = len(texs)
                texs.append(t)
            ti = tex_index[tn]
        c = m['colours']
        v = m['values']
        if ti >= 0:
            mulk = 'Tex01_Multiply_Color' if 'Tex01_Multiply_Color' in c else 'Tex02_Multiply_Color'
            base = srgb(c.get(mulk, (1.0, 1.0, 1.0, 0))[:3])
            if not any(base):
                base = [1.0, 1.0, 1.0]
            if m.get('shader') == 'FxDefault02' and 'ConstantColor01' in c:
                # FxDefault02 mixes its ConstantColor01..03 by its (grey cloud) textures: the texture times twice
                # their mean (a mid-grey texel gives the mean), not the texture as it is
                cc = [c.get('ConstantColor0%d' % i, c['ConstantColor01'])[:3] for i in (1, 2, 3)]
                base = srgb([2.0 * sum(x[j] for x in cc) / 3.0 for j in range(3)])
        elif m['maps'].get('NormalMap'):
            # no colour texture, a normal map only (Drum Solo's bark): its relief baked into a grey texture lit from
            # above-front in the map's own space, the constant colour scaled so the texture's mean gives it back
            nn = m['maps']['NormalMap']
            key = 'nrm:' + nn
            if key not in TEX_CACHE:
                TEX_CACHE[key] = baked_relief(nn, os.path.join(folder, nn + '.bntx'))
            if key not in tex_index:
                t = dict(TEX_CACHE[key])
                t['wrap'] = (1, 1)
                tex_index[key] = len(texs)
                texs.append(t)
            ti = tex_index[key]
            base = [min(1.0, x / TEX_CACHE[key]['mean']) for x in srgb(c.get('ConstantColor01', (0.5, 0.5, 0.5, 0))[:3])]
        else:
            base = srgb(c.get('ConstantColor01', (0.5, 0.5, 0.5, 0))[:3])
        shadow = srgb(c.get('Shadow_Color', (0.4, 0.4, 0.4, 0))[:3])
        fres = srgb(c.get('FresnelColor', (0, 0, 0, 0))[:3])
        fpow = v.get('FresnelPowerCol', 0.0) or 2.0
        fstr = v.get('FresnelStrengthCol', 0.0) or 1.0
        hl = srgb(c.get('HighLight_Color', (0, 0, 0, 0))[:3])
        alpha = 1.0   # (owner rule: solid, never see-through)
        ramp = None
        lt = m['maps'].get('LightTableTex')
        if lt:
            ramp = ramp_of(lt, folder)
        if ramp is None:
            ramp = bytes(int(255 * min(1.0, max(0.0, (i / 63.0 - 0.35) / 0.3))) for i in range(64))
        mat_blobs.append(struct.pack('>3f3f3fff3ffi', *base, *shadow, *fres, fpow, fstr, *hl, alpha, ti) + ramp)
        assert len(mat_blobs[-1]) == 0x80
    # gx: uv, display lists, textures
    gx = bytearray()
    uv_off = 0
    gx += b''.join(struct.pack('>ff', u, v) for u, v in uv)
    gx += bytes(al(len(gx)) - len(gx))
    sub_tab = []
    for s in subs:
        textured = mats[s['mat']] is not None and struct.unpack_from('>i', mat_blobs[s['mat']], 0x3C)[0] >= 0
        dl = bytearray()
        idx = [i for t in s['tris'] for i in t]
        for at in range(0, len(idx), 65535 - 65535 % 3):
            part = idx[at:at + 65535 - 65535 % 3]
            dl += struct.pack('>BH', 0x90 | 7, len(part))
            for i in part:
                dl += struct.pack('>HHH', i, i, i) + (struct.pack('>H', i) if textured else b'')
        dl += bytes(al(len(dl)) - len(dl))
        sub_tab.append((len(gx), len(dl), s['mat'], 1 if textured else 0))
        gx += dl
    tex_tab = []
    for t in texs:
        tex_tab.append((len(gx), t['w'], t['h'], t['fmt'], t['wrap'][0], t['wrap'][1]))
        gx += t['data'] + bytes(al(len(t['data'])) - len(t['data']))
    # low
    nv = len(pos)
    hdr = 0x30
    o_pos = hdr
    o_nrm = o_pos + 12 * nv
    o_skin = o_nrm + 12 * nv
    o_anim = al(o_skin + 8 * nv, 16)
    o_att = o_anim + 48 * nframes * len(used)
    o_sub = o_att + 48 * nframes
    o_mat = o_sub + 16 * len(sub_tab)
    o_tex = o_mat + 0x80 * len(mat_blobs)
    low = bytearray(o_tex + 16 * 4)
    struct.pack_into('>12I', low, 0, o_pos, o_nrm, o_skin, o_anim, o_att, o_sub, o_mat, o_tex, len(mat_blobs),
                     len(tex_tab), 0, 0)
    for k, p in enumerate(pos):
        struct.pack_into('>3f', low, o_pos + 12 * k, *p)
    for k, n in enumerate(nrm):
        struct.pack_into('>3f', low, o_nrm + 12 * k, *n)
    low[o_skin:o_skin + 8 * nv] = b''.join(skin)
    low[o_anim:o_anim + 48 * nframes * len(used)] = anim.astype('>f4').tobytes()
    low[o_att:o_att + 48 * nframes] = att.astype('>f4').tobytes()
    for k, s in enumerate(sub_tab):
        struct.pack_into('>4I', low, o_sub + 16 * k, *s)
    for k, mb in enumerate(mat_blobs):
        low[o_mat + 0x80 * k:o_mat + 0x80 * (k + 1)] = mb
    for k, t in enumerate(tex_tab[:4]):
        struct.pack_into('>IHHBBBB', low, o_tex + 16 * k, t[0], t[1], t[2], t[3], t[4], t[5], 0)
    flags = 1 if name.startswith('eg772_worm') else 0
    info = {'name': name, 'motion': motion_name, 'verts': nv, 'tris': sum(len(s['tris']) for s in subs), 'bones': len(used),
            'frames': nframes, 'subs': len(sub_tab), 'textures': [(t['w'], t['h'], t['fmt'], t['src']) for t in texs],
            'low': len(low), 'gx': len(gx), 'dyn': al(20 * nv), 'materials': [m['name'] for m in mats],
            'attach': att_bone is not None}
    return {'low': bytes(low), 'gx': bytes(gx), 'nv': nv, 'nb': len(used), 'nf': nframes, 'nsub': len(sub_tab),
            'flags': flags, 'attach': 0 if att_bone is not None else 0xFFFFFFFF, 'dyn': al(20 * nv), 'info': info,
            'mats': [m['name'] for m in mats]}


# ------------------------------------------------------------------ the scripts' objects
def cond_side_ok(c):
    return c.get('side', 1) in (1,) and all(k in ('side', 'target_size') for k in c)


def floats(r, n):
    return [M.f(r, i) if (M.u(r, i) & 0x7f800000) else float(M.s(r, i)) for i in range(n)]


def key_objects(key, script):
    frames, recs = M.load(script)
    objs = []
    skipped = []
    for r in recs:
        if r['c'] != 120 or not cond_side_ok(r['cond']):
            continue
        path = M.text(r) or ''
        name = path.split('/')[-1].replace('.gfbmdl', '')
        size = int(r['cond'].get('target_size', 0) or 0)
        g = r['g']
        evs = []
        motion = None
        speed = 1.0
        mstart = r['a']
        for e in recs:
            if e['g'] != g or not cond_side_ok(e['cond']):
                continue
            es = int(e['cond'].get('target_size', 0) or 0)
            if size and es and es != size:
                continue
            if e['a'] < r['a'] or e['a'] > r['b']:
                continue
            c = e['c']
            if c == 151:
                motion = M.text(e)
                mstart = e['a']
                continue
            if c == 148 and not motion:   # (no c151: the motion its config names, as eg773_0812's roots)
                cfg = (M.text(e) or '').split('/')[-1].replace('.gfbanmcfg', '')
                if cfg and os.path.exists(ROM + 'anm/' + cfg + '.gfbanm'):
                    motion = cfg
                    mstart = e['a']
                continue
            if c not in MODEL_CMDS:
                continue
            ev = {'a': e['a'], 'b': e['b'], 'c': c, 'size': es, 'ease': 0, 'mode': 0, 'mask': 7, 'i0': 0, 'i1': 0,
                  'v': [0.0] * 5}
            if c == 125:
                ev['i0'], ev['i1'] = M.u(e, 0) & 0xFF, M.u(e, 1) & 0xFF
                ev['v'][:3] = [M.f(e, 2), M.f(e, 3), M.f(e, 4)]
                ev['ease'] = M.u(e, 11) & 0xFF
                ev['mode'] = M.u(e, 8) & 0xFF
            elif c == 124:
                ev['v'][:3] = [M.f(e, i) for i in range(3)]
                ev['mode'], ev['ease'] = M.u(e, 3) & 0xFF, M.u(e, 4) & 0xFF
                ev['mask'] = (1 if M.u(e, 5) else 0) | (2 if M.u(e, 6) else 0) | (4 if M.u(e, 7) else 0)
            elif c in (128, 129, 132, 141):
                ev['v'][:3] = [M.f(e, i) for i in range(3)]
                ev['mode'], ev['ease'] = M.u(e, 3) & 0xFF, M.u(e, 4) & 0xFF
            elif c == 143:
                ev['v'][:5] = [float(M.num(e, i)) for i in range(5)]
                ev['i0'] = M.u(e, 0) & 0xFF
            elif c == 155:
                ev['v'][:4] = [M.f(e, i) if (M.u(e, i) & 0x7f800000) else float(M.s(e, i)) for i in range(4)]
                ev['mode'] = M.u(e, 4) & 0xFF
            elif c == 150:
                ev['v'][0] = M.f(e, 0)
                if e['a'] == r['a']:
                    speed = ev['v'][0]
            elif c == 134:
                ev['i0'] = M.u(e, 0) & 0xFF
            elif c in (144, 145):
                st = M.strings(e)
                ev['mat_name'], ev['param'] = (st + ['', ''])[:2]
                ev['i1'] = PARAMS.get(ev['param'], 0)
                n = len(e['raw']) // 4
                if c == 144:
                    ev['v'][:3] = [M.f(e, n - 3), M.f(e, n - 2), M.f(e, n - 1)]
                else:
                    ev['v'][0] = M.f(e, n - 1)
                if not ev['i1']:
                    skipped.append('%s g%d c%d %s' % (key, g, c, ev['param']))
                    continue
            evs.append(ev)
        evs.sort(key=lambda x: (x['a'], x['b']))
        objs.append({'group': g, 'model': name, 'motion': motion, 'a': r['a'], 'b': r['b'], 'size': size,
                     'speed': speed, 'mstart': mstart, 'events': evs})
    return objs, skipped


SCREEN_CMDS = (14, 28, 196, 197, 332, 333, 337, 341)


def word_float(r, i):
    """a word as a float, or as an integer when it is one (the scripts mix them)"""
    u = M.u(r, i)
    return M.f(r, i) if (u & 0x7f800000) else float(M.s(r, i))


def key_screen(key, script):
    """the key's screen commands (side 1 or none): c197 fade to rgba (0-255), c196 fade back, c332 / c341 the
    background's dimming on / off, c333 the background's colour rgb + strength, c337 a flash (amount, colour)"""
    frames, recs = M.load(script)
    out = []
    for r in recs:
        if r['c'] not in SCREEN_CMDS or not cond_side_ok(r['cond']):
            continue
        n = len(r['raw']) // 4
        ev = {'a': r['a'], 'b': r['b'], 'c': r['c'], 'size': int(r['cond'].get('target_size', 0) or 0), 'ease': 0, 'mode': 0,
              'mask': 7, 'i0': 0, 'i1': 0, 'v': [0.0] * 5}
        if r['c'] == 197:
            ev['v'][:4] = [word_float(r, i) / 255.0 for i in range(4)]
        elif r['c'] == 14:   # poke_visible: who (0 the user, 1 the target), shown
            ev['i0'], ev['i1'] = M.u(r, 0) & 0xFF, M.u(r, 1) & 0xFF
        elif r['c'] == 332:
            ev['i0'] = M.u(r, 0) & 0xFF if n else 0
        elif r['c'] == 333:
            ev['v'][:4] = [word_float(r, i) for i in range(4)] if n >= 4 else [0.0] * 4
        elif r['c'] == 337:
            ev['v'] = [word_float(r, i) if i < n else 1.0 for i in (0, 4, 5, 6, 2)]
        elif r['c'] == 28:   # poke_color: who, from rgb w, to rgb w (Sword's multipliers, over 1 = brighter than its own)
            if n < 9:
                continue
            fr = dict(ev, c=29, i0=M.u(r, 0) & 0xFF, v=[word_float(r, i) for i in (1, 2, 3, 4)] + [0.0])
            out.append(fr)   # (29: the colour it starts from; 28 right after it: the colour it goes to)
            ev['i0'] = M.u(r, 0) & 0xFF
            ev['v'] = [word_float(r, i) for i in (5, 6, 7, 8)] + [0.0]
        out.append(ev)
    out.sort(key=lambda x: (x['a'], x['b'], x['c'] != 29))
    if key in RETURN_KEYS:
        out = [e for e in out if e['c'] != 14]   # (who is shown there is GAME's)
    return out


def key_cameras(key, script):
    """Sword's world-space camera keys (c47: eye xyz, target xyz, fov, ease; the move's world: its origin at the
    target's feet, z toward the user) and the starts of its Pokemon-frame keys (c50, played by the host's own
    schedule): side 1 or none"""
    frames, recs = M.load(script)
    out = []
    for r in recs:
        if r['c'] not in (47, 50) or not cond_side_ok(r['cond']):
            continue
        size = int(r['cond'].get('target_size', 0) or 0)
        if r['c'] == 47:
            v = [word_float(r, i) for i in range(7)]
            rel = M.u(r, 8) & 0xFF   # (1: offsets from the camera of the moment, GUESS)
            if not rel and not any(v):
                continue             # (all zero: no camera)
            out.append((r['a'], r['b'], 47, size, M.u(r, 7) & 0xFF, v, rel))
        else:
            out.append((r['a'], r['b'], 50, size, 0, [0.0] * 7, 0))
    out.sort(key=lambda x: (x[0], x[1]))
    return out


def place_keys(pack):
    mg, ver, nk, key_off, nt, tex_off, place_off, place_size = struct.unpack_from('>4sIIIIIII', pack, 0)
    p = pack[place_off:place_off + place_size]
    n, at = struct.unpack_from('>II', p, 8)
    return [p[at + 0x30 * k:at + 0x30 * k + 32].split(b'\0')[0].decode() for k in range(n)]


def build(out):
    pack = open(PACK3, 'rb').read()
    head = struct.unpack_from('>4s10I', pack, 0)
    assert head[0] == b'DMXK' and head[1] == 1 and struct.unpack_from('>5I', pack, 0x2C) == (0, 0, 0, 0, 0)
    scripts = M.key_scripts()
    keys = [k for k in place_keys(pack) if k in scripts and (k.startswith(('gmax-', 'max-')) or k in RETURN_KEYS)]
    models = {}     # (name, motion) -> index
    conv = []
    key_objs = {}
    key_scr = {}
    key_cam = {}
    skipped = []
    for k in keys:
        objs, sk = key_objects(k, scripts[k]) if k not in RETURN_KEYS else ([], [])
        key_scr[k] = key_screen(k, scripts[k])
        key_cam[k] = key_cameras(k, scripts[k]) if k not in RETURN_KEYS else []
        skipped += sk
        key_objs[k] = objs
        for o in objs:
            if o['model'] == 'cmn_locator':
                o['mi'] = -1
                continue
            mk = (o['model'], o['motion'])
            if mk not in models:
                print('model', mk, flush=True)
                models[mk] = len(conv)
                conv.append(convert_model(*mk))
            o['mi'] = models[mk]
    # material names -> index per object's model
    for k, objs in key_objs.items():
        for o in objs:
            for e in o['events']:
                if e['c'] in (144, 145):
                    names = conv[o['mi']]['mats'] if o['mi'] >= 0 else []
                    e['i0'] = names.index(e['mat_name']) if e['mat_name'] in names else 0xFF
    # layout
    sec = bytearray(0x20)
    model_off = len(sec)
    sec += bytes(0x50 * len(conv))
    key_off = len(sec)
    sec += bytes(0x40 * len(keys))
    for i, k in enumerate(keys):
        objs = key_objs[k]
        obj_off = len(sec)
        sec += bytes(0x18 * len(objs))
        for j, o in enumerate(objs):
            ev_off = len(sec)
            for e in o['events']:
                sec += struct.pack('>hhHBBBBBB5f', e['a'], e['b'], e['c'], e['size'], e['ease'], e['mode'], e['mask'],
                                   e['i0'], e['i1'], *e['v'])
            struct.pack_into('>hhhhBBHIfhh', sec, obj_off + 0x18 * j, o['group'], o['mi'], o['a'], o['b'], o['size'], 0,
                             len(o['events']), ev_off, o['speed'], o['mstart'], 0)
        scr_off = len(sec)
        for e in key_scr[k]:
            sec += struct.pack('>hhHBBBBBB5f', e['a'], e['b'], e['c'], e['size'], e['ease'], e['mode'], e['mask'],
                               e['i0'], e['i1'], *e['v'])
        cam_off = len(sec)
        for a, b, c, size, ease, v, rel in key_cam[k]:
            sec += struct.pack('>hhHBB7fB3x', a, b, c, size, ease, *v, rel)
        struct.pack_into('>32s6I', sec, key_off + 0x40 * i, k.encode(), len(objs), obj_off, len(key_scr[k]), scr_off,
                         len(key_cam[k]), cam_off)
    for i, c in enumerate(conv):
        sec += bytes(al(len(sec), 16) - len(sec))
        c['low_off'] = len(sec)
        sec += c['low']
    sec += bytes(al(len(sec)) - len(sec))
    low_size = len(sec)
    for c in conv:
        sec += bytes(al(len(sec)) - len(sec))
        c['gx_off'] = len(sec)
        sec += c['gx']
    sec += bytes(al(len(sec)) - len(sec))
    for i, c in enumerate(conv):
        nm = (c['info']['name'] + ('@' + c['info']['motion'] if c['info']['motion'] else ''))[:31]
        struct.pack_into('>32s11I', sec, model_off + 0x50 * i, nm.encode(), c['nv'], c['nb'], c['nf'], c['nsub'],
                         c['low_off'], c['gx_off'], len(c['gx']), c['flags'], c['attach'], c['dyn'], 0)
    struct.pack_into('>4s7I', sec, 0, b'DMMD', 1, len(conv), model_off, len(keys), key_off, low_size, 0)
    base = al(len(pack))
    outb = bytearray(pack) + bytes(base - len(pack)) + sec
    struct.pack_into('>I', outb, 0x28, len(outb))
    struct.pack_into('>II', outb, 0x2C, base, len(sec))
    open(out, 'wb').write(outb)
    rep = {'pack3': PACK3, 'section_at': base, 'section_size': len(sec), 'low_size': low_size,
           'models': [c['info'] for c in conv], 'skipped_material_params': sorted(set(skipped)),
           'keys': {k: [{'group': o['group'], 'model': o['model'], 'motion': o['motion'], 'frames': [o['a'], o['b']],
                         'size': o['size'], 'events': len(o['events'])} for o in key_objs[k]] for k in keys},
           'cameras': {k: [[a, b, c, size, ease, [round(x, 1) for x in v], rel] for a, b, c, size, ease, v, rel in key_cam[k]] for k in keys},
           'screen': {k: [[e['a'], e['b'], e['c'], e['size'], [round(x, 3) for x in e['v']]] for e in key_scr[k]] for k in keys}}
    json.dump(rep, open(out + '.json', 'w'), indent=1)
    print('%s: %d bytes (pack 3 %d + models %d: %d models, %d keys, low %d)' % (out, len(outb), len(pack), len(sec),
                                                                              len(conv), len(keys), low_size))


if __name__ == '__main__':
    build(sys.argv[1])
