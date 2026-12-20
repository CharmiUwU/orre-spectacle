"""Ordinary model converter derived from supplied gmaxmoves/tools/gmm.py by adapt.py."""
import os, struct
import numpy as np
from gmm import ROM, sword, FB, world, srt, anim_worlds, TEX_CACHE, gx_texture, GX_CMPR, find_bntx, WRAP
from gmm import srgb, baked_relief, ramp_of, al, bntx, gx_i8, GX_I8

def source_texture(name,path):
    tex=next(t for t in bntx.textures(open(path,'rb').read()) if t['name']==name)
    if tex['format']!='unknown_a01':
        return gx_texture(name,path)
    # Drill Run's own fxmt_0_mask002_m uses a 16-bit linear mask. Reuse the
    # local decoder's equally-sized RG8 layout to unswizzle its two bytes.
    w,h,raw=bntx.decode(dict(tex,format='rg8'))
    px=np.frombuffer(raw,np.uint8).reshape(h,w,4).astype(np.float32)
    gray=np.rint(255*((px[:,:,0]+256*px[:,:,3])/65535.)**(1/2.2))
    return dict(w=w,h=h,fmt=GX_I8,data=gx_i8(gray[:,:,None],w,h),src='R16_UNORM')


def convert_model(name, motion_name, nodes=()):
    folder = ROM + name
    data = open(os.path.join(folder, name + '.gfbmdl'), 'rb').read()
    mdl = sword.read_model(data)
    spheres = set()
    for key,material in mdl['materials'].items():
        if material['maps'].get('SphereMap') == 'fxmt_3_steel201_base_a':
            spheres.add(key)
            material['maps']['Tex01CLAMP']=material['maps']['SphereMap']
            material['wraps']['Tex01CLAMP']=(1,1)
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
            if me['material'] in spheres:
                uv.append((.5+.48*n[0],.5-.48*n[1]))
            else:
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
    node_ids = {b['name']:i for i,b in enumerate(sk)}
    assert all(node in node_ids for node in nodes), (name,nodes)
    att_bone = node_ids[nodes[0]] if len(nodes)==1 else None
    node_mats = {node: np.empty((nframes,12), np.float32) for node in nodes}
    anim = np.zeros((nframes, len(used), 12), np.float32)
    att = np.zeros((nframes, 12), np.float32)
    for k in range(nframes):
        W = anim_worlds(sk, motion, k) if motion else bindW
        for j, (b, skd) in enumerate(used):
            m = W[b] @ np.linalg.inv(bindW[b]) if skd else W[b]
            anim[k, j] = m[:3, :4].reshape(12)
        a = W[att_bone] if att_bone is not None else np.eye(4)
        att[k] = a[:3, :4].reshape(12)
        for node in nodes:
            node_mats[node][k] = W[node_ids[node]][:3,:4].reshape(12)
    # materials
    texs = []
    masks = set()
    tex_paths = set()
    tex_index = {}
    mat_blobs = []
    for m in mats:
        tex_key = next((k for k in m['maps'] if k.startswith('Tex01')), None) or \
            next((k for k in m['maps'] if k.startswith('Tex02')), None)
        ti = -1
        if tex_key:
            tn = m['maps'][tex_key]
            if tn not in tex_index:
                local = os.path.join(folder, tn + '.bntx')
                path = local if os.path.exists(local) else find_bntx(tn)
                tex_paths.add(path)
                if path not in TEX_CACHE:
                    TEX_CACHE[path] = source_texture(tn, path)
                t = dict(TEX_CACHE[path])
                if t['fmt']==GX_CMPR:
                    # GX CMPR's transparent selector 3 exists only in a block with sorted endpoints.
                    block = np.frombuffer(t['data'], '>u2').reshape(-1,4)
                    bits = block[block[:,0]<=block[:,1],2:]
                    if ((bits & (bits>>1) & 0x5555) != 0).any():
                        masks.add(len(texs))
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
            tex_paths.add(os.path.join(folder, nn + '.bntx'))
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
        if m['name'] in spheres:
            base=[.77,.86,1.]
            shadow=[.42,.49,.58]
            fres=[.14,.19,.23]
            fstr=.68
            hl=[.17,.18,.2]
        elif name=='ew616_floor':
            base=[.53,.305,.145]
            shadow=[.20,.12,.09]
            fres=[.36,.195,.043]
            fstr=.72
        elif name=='ew447_df_grass01':
            base=[.32,1.,.15]
            shadow=[.8,.9,.58]
            fres=[.1,.44,.03]
            fstr=.48
        alpha = 1.0   # (owner rule: solid, never see-through)
        ramp = None
        lt = m['maps'].get('LightTableTex')
        if lt:
            ramp = ramp_of(lt, folder)
            if ramp is not None: tex_paths.add(os.path.join(folder, lt + '.bntx'))
        if name=='ew616_floor':
            # The source's environment-dependent light table renders unmodulated
            # here. Keep the animated rock faces readable under the XD key light.
            ramp=bytes(int(255*(i/63)**2.15 + .5) for i in range(64))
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
        texid = struct.unpack_from('>i', mat_blobs[s['mat']], 0x3C)[0]
        sub_tab.append((len(gx), len(dl), s['mat'], (1 if textured else 0) | (2 if texid in masks else 0)))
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
    low = bytearray(o_tex + 16 * max(4,len(tex_tab)))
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
    for k, t in enumerate(tex_tab):
        struct.pack_into('>IHHBBBB', low, o_tex + 16 * k, t[0], t[1], t[2], t[3], t[4], t[5], 0)
    flags = 1 if name.startswith('eg772_worm') else 0
    info = {'name': name, 'motion': motion_name, 'verts': nv, 'tris': sum(len(s['tris']) for s in subs), 'bones': len(used),
            'frames': nframes, 'subs': len(sub_tab), 'textures': [(t['w'], t['h'], t['fmt'], t['src']) for t in texs],
            'low': len(low), 'gx': len(gx), 'dyn': al(20 * nv), 'materials': [m['name'] for m in mats],
            'attach': att_bone is not None, 'masked_textures': sorted(masks), 'nodes':list(nodes),
            'files': sorted([os.path.join(folder,name+'.gfbmdl')] + list(tex_paths)
                            + ([ROM+'anm/'+motion_name+'.gfbanm'] if motion_name else []))}
    return {'low': bytes(low), 'gx': bytes(gx), 'nv': nv, 'nb': len(used), 'nf': nframes, 'nsub': len(sub_tab),
            'flags': flags, 'attach': 0 if att_bone is not None else 0xFFFFFFFF, 'dyn': al(20 * nv), 'info': info,
            'mats': [m['name'] for m in mats], 'nodes':node_mats}
