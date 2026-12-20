"""Write ordinary DMXK directories with one shared texture and camera pool."""
import sys,os,json,hashlib,struct
from pathlib import Path
import numpy as np
here=Path(__file__).resolve().parent
ROOT=Path(os.environ['ORRE_RUN'])/'ordinary'
os.environ['ORRE_SEQ']=str(ROOT/'sword/sequence')
sys.path[:0]=[str(here),str(here/'max')]
import dmxpack as DX
al=DX.al
scene=DX.scene
initial_c0={}
def cstr(b):
    return bytes(b).split(b'\0')[0].decode('latin1')


# ------------------------------------------------------------------ reading a DMXK file (as host/gen8_dmxfx.inc)
def read_dmxk(path):
    """the file the way dxh_open / dxh_load / dxh_place_key / dxh_camera_at read it -> dict"""
    d = open(path, 'rb').read()
    assert d[:4] == b'DMXK' and struct.unpack_from('>I', d, 4)[0] == 1
    nk, ko, nt, to, po, ps, nc, co, fs, mo, ms = struct.unpack_from('>11I', d, 8)
    out = dict(d=d, head=dict(nkeys=nk, key_off=ko, ntex=nt, tex_off=to, place_off=po, place_size=ps, ncam=nc,
                              cam_off=co, file_size=fs, dmmd_off=mo, dmmd_size=ms))
    assert fs == len(d), 'file_size word %d, file %d' % (fs, len(d))
    assert nc <= 16384, 'ncam %d > 256: dxh_open refuses the file' % nc
    pics = []
    for i in range(nt):
        w, h, fmt, hfmt, fo, fsz, hw, hh, ho, hsz, tid = struct.unpack_from('>HHBBxxIIHHIII', d, to + 0x20 * i)
        pics.append(dict(w=w, h=h, fmt=fmt, hfmt=hfmt, full=d[fo:fo + fsz], hw=hw, hh=hh, half=d[ho:ho + hsz], id=tid,
                         full_size=fsz, half_size=hsz))
    cams = []
    for c in range(nc):
        name = cstr(d[co + 0x20 * c:co + 0x20 * c + 24])
        n, at = struct.unpack_from('>II', d, co + 0x20 * c + 24)
        cams.append(dict(name=name, rows=n, data=d[at:at + 32 * n]))
    keys = []
    for k in range(nk):
        e = ko + 0x40 * k
        name = cstr(d[e:e + 32])
        bo, bs, lo, n, full, half, so, ns = struct.unpack_from('>8I', d, e + 32)
        blob = d[bo:bo + bs]
        tl = list(struct.unpack_from('>%dH' % n, d, lo)) if n else []
        assert all(t < nt for t in tl), name
        assert n <= struct.unpack_from('>I', blob, 0x18)[0] or n == 0, name
        sched = [struct.unpack_from('>hBBhh', d, so + 8 * i) for i in range(ns)]
        sched = [(t, i | ((k>>2)<<8), k&3, a, b) for t,i,k,a,b in sched]
        assert ns <= 1024 and all(s[1] < nc for s in sched), name
        keys.append(dict(name=name, blob=blob, tlist=tl, full=full, half=half, sched=sched,
                         sched_cams=[cams[s[1]]['data'] for s in sched]))
    # DMPL
    p = d[po:po + ps]
    assert p[:4] == b'DMPL' and struct.unpack_from('>I', p, 4)[0] == 2
    pn, pk = struct.unpack_from('>II', p, 8)
    place = {}
    for i in range(pn):
        e = pk + 0x30 * i
        name = cstr(p[e:e + 32])
        nsets, so, bk, z = struct.unpack_from('>IIII', p, e + 32)
        assert bk < nk, name
        sets = []
        for j in range(nsets):
            s = so + 0x50 * j
            ntr, nsc = p[s + 0x38], p[s + 0x39]
            to_, sco = struct.unpack_from('>II', p, s + 0x3C)
            sets.append(dict(head=p[s:s + 0x3C] + p[s + 0x44:s + 0x50],
                             tracks=[p[to_ + 0x1C * t:to_ + 0x1C * (t + 1)] for t in range(ntr)],
                             scales=[p[sco + 0x14 * t:sco + 0x14 * (t + 1)] for t in range(nsc)]))
        place[name] = dict(blob_key=keys[bk]['name'], sets=sets, z=z)
    out.update(pics=pics, cams=cams, keys=keys, place=place)
    return out



DROP_SETS={'ew370_cam':'hard-edged screen vignette'}
def move_place(key, sets, blob_index, base, notes, warnings):
    """dmxpack.build_place for one key + the WORLD and USER SIZE rules -> (bytes from `base`, the 0x30 key entry)"""
    set_off = base
    sblob = bytearray(0x50 * len(sets))
    extra = bytearray()
    chosen = []
    st_ = dict(sets=len(sets), skipped=0, skipped_why={}, world=0, camera_kept=0, poke_cleared=0, tracks=0)
    for i, s in enumerate(sets):
        cond = s['conditions'] or {}
        skip = 0 if DX.cond_ok_static(cond, key) else 1
        if skip:
            why = ','.join('%s=%s' % kv for kv in sorted(cond.items()))
            st_['skipped_why'][why] = st_['skipped_why'].get(why, 0) + 1
        if key not in ('move-501','move-587') and not skip and any(c.startswith('c') for c in cond):
            if any(c2['group'] != s['group'] and c2['pack'] == s['pack'] and
                   (c2['start'], c2['end']) == (s['start'], s['end']) for c2 in chosen):
                skip = 1
                st_['skipped_why']['duplicate variant'] = st_['skipped_why'].get('duplicate variant', 0) + 1
        if not skip and s['pack'] in DROP_SETS:
            skip = 1
            st_['skipped_why']['dropped: ' + DROP_SETS[s['pack']]] = 1
        if not skip:
            chosen.append(s)
        st_['skipped'] += skip
        for t in s['track']:
            if t['kind']=='model':
                t['ref']=attach.get(key,{}).get(str(t['ref']),{}).get(t.get('node'),t['ref'])
        tr = DX.resolve_track(s, key)[:255]
        sc = [x for x in s['scale'] if x['xyz'] is not None and DX.track_ok(x['conditions'], key)][:255]
        t_off = set_off + len(sblob) + len(extra)
        kinds8 = set()
        # (MOVES rule, 2026-12-16: camera space when |x|, |y| <= 300 and -50 <= z <= 500 (pack7's 25 was tuned on Max
        #  Moves: Close Combat's ew370_cam at (0 0 7) and High Horsepower's ew667_concentrated glide at z -10 are screen
        #  effects); a set with one camera track keeps all its kind-8 tracks in the camera)
        def cam_ok(o):
            return -50 <= o[2] <= 500 and abs(o[0]) <= 300 and abs(o[1]) <= 300
        set_cam = any(st0['kind'] == 8 and cam_ok([float(v) for v in st0['offset']]) for _, _, st0, _, _ in tr)
        for a, b, st, glide, size in tr:
            st = dict(st)
            o = [float(v) for v in st['offset']]
            if st['kind'] == 8:
                x, y, z = o
                if set_cam:
                    st_['camera_kept'] += 1
                    kinds8.add('camera')
                else:   # (pack7.py WORLD, ZSHIFT 0)
                    st.update(kind=5, node=0, who=1, point=0)
                    st_['world'] += 1
                    kinds8.add('world')
                    notes.append('world: %s %s frame %d offset %s -> target ground' % (key, s['pack'], a, o))
                    if max(abs(x), abs(y), abs(z)) < 50:   # (a check of the rule, not a change)
                        warnings.append('WORLD rule doubt: %s %s frame %d camera offset %s is within 50 of the camera '
                                        '(a screen effect?) and went to the target ground' % (key, s['pack'], a, o))
            if kinds8 == {'camera', 'world'}:
                warnings.append('WORLD rule doubt: %s %s has camera tracks kept AND moved to the ground in one set'
                                % (key, s['pack']))
                kinds8.add('reported')
            if st['poke'] and (st['who'] & 0xFF) != 1 and st['kind'] not in (6, 9):
                st['poke'] = 0
                st_['poke_cleared'] += 1
            # Dragon Ascent moves a projectile across two successive camera anchors.
            if key == 'move-620' and st['kind'] == 8 and b > a:
                glide = 1
            extra += struct.pack('>hhBBBBfffhBBB3x', a, b, st['kind'], st['node'], st['who'] & 0xFF, st['point'],
                                 o[0], o[1], o[2], st['ref'], st['poke'], glide, size)
            st_['tracks'] += 1
        s_off = set_off + len(sblob) + len(extra)
        for x in sc:
            extra += struct.pack('>hhfffB3x', x['from'], x['to'], *[float(v) for v in x['xyz']],
                                 int(x['conditions'].get('target_size', 0) or 0))
        rot = s.get('rotate_deg') or [0.0, 0.0, 0.0]
        stop = s['stop'] if s['stop'] is not None else -1
        size = int(cond.get('target_size', 0) or 0)
        struct.pack_into('>48shhhBBBBHIIfff', sblob, 0x50 * i, s['pack'].encode()[:47], s['start'], s['end'], stop,
                         size, skip, len(tr), len(sc), s['group'] & 0xFFFF, t_off, s_off, *[float(v) for v in rot])
    entry = struct.pack('>32sIIII', key.encode()[:31], len(sets), set_off, blob_index, 0)
    st_['played'] = len(chosen)
    return bytes(sblob + extra), entry, st_


def make_blob(d, h, tlist, P):
    """dmxpack.main's blob: the MPTC key without pictures, global picture numbers at +0x14 of its table"""
    head = bytearray(d[:0x40])
    sets = d[h['sets_off']:h['sets_off'] + 0x40 * h['nsets']]
    recs = d[h['rec_off']:h['rec_off'] + h['rsz'] * h['nrec']]
    o_sets = 0x40
    o_recs = al(o_sets + len(sets))
    o_tex = al(o_recs + len(recs))
    o_mesh = al(o_tex + 0x20 * h['ntex'])
    o_data = al(o_mesh + 0x20 * h['nmesh'])
    tex = bytearray()
    for i in range(h['ntex']):
        ent = bytearray(d[h['tex_off'] + 0x20 * i:h['tex_off'] + 0x20 * (i + 1)])
        p = P[tlist[i]]
        struct.pack_into('>HHB', ent, 0, p['w'], p['h'], p['fmt'])
        struct.pack_into('>II', ent, 8, 0, p['full_size'])
        struct.pack_into('>I', ent, 0x14, tlist[i])
        tex += ent
    meshes = bytearray()
    mdata = bytearray()
    for i in range(h['nmesh']):
        n, ni, o_v, o_c, o_i, has_col, mid = struct.unpack_from('>IIIIIII', d, h['mesh_off'] + 0x20 * i)
        parts = []
        for off, size in ((o_v, n * 40), (o_c, n * 4), (o_i, ni * 2)):
            parts.append(o_data + len(mdata))
            mdata += d[off:off + size]
            mdata += b'\0' * (al(len(mdata)) - len(mdata))
        meshes += struct.pack('>IIIIIII4x', n, ni, parts[0], parts[1], parts[2], has_col, mid)
    size = o_data + len(mdata)
    struct.pack_into('>IIIIIIIIIII', head, 0x0C, o_sets, h['nrec'], o_recs, h['ntex'], o_tex, h['nmesh'], o_mesh,
                     h['rsz'], h['flags'], size, o_data)
    struct.pack_into('>I', head, 0x08, h['nsets'])
    blob = bytearray(size)
    blob[:0x40] = head
    blob[o_sets:o_sets + len(sets)] = sets
    blob[o_recs:o_recs + len(recs)] = recs
    blob[o_tex:o_tex + len(tex)] = tex
    blob[o_mesh:o_mesh + len(meshes)] = meshes
    blob[o_data:o_data + len(mdata)] = mdata
    return bytes(blob)



attach=json.loads((ROOT/'models/deliver/attachments.json').read_text())
def good(c,key):
    allowed={'c0':[initial_c0.get(key,1)],'side':[1],'c5':[64],'c6':[66],'c8':[100,102],'c12':[61],'c23':[173]}
    return all(not v or k not in allowed or v in allowed[k] for k,v in c.items())
DX.cond_ok_static=good

def assemble(ptcl_in, moves, output):
    notes,warnings=[],[]
    old = read_dmxk(ptcl_in)
    H = old['head']
    od = old['d']
    old_names = [k['name'] for k in old['keys']]
    for nat, m, src in moves:
        if m['key'] in old_names or m['key'] in old['place']:
            raise SystemExit('%s is in the input already' % m['key'])
    # global pictures: the input's (as stored) + the new ones
    P = [dict(w=p['w'], h=p['h'], fmt=p['fmt'], full_size=p['full_size'], half_size=p['half_size'], old=True)
         for p in old['pics']]
    by_stored = {}
    for i, p in enumerate(old['pics']):
        by_stored.setdefault(hashlib.sha1(struct.pack('>HHB', p['w'], p['h'], p['fmt']) + p['full']).hexdigest(), i)
    by_src = {}
    pic_stats = dict(new_stored=0, shared_with_input=0, shared_among_moves=0, references=0, lossless_changes={},
                     no_half=0)
    keys = []
    for index,(nat, m, src) in enumerate(moves):
        if index%50==0:print('Effects',index,len(moves),flush=True)
        key = m['key']
        d, h = DX.read_key(src.blob)
        tlist, before = [], 0
        for i in range(h['ntex']):
            w, hh, fmt, _, _, _, off, n, tid = struct.unpack_from('>HHBBBBIII', d, h['tex_off'] + 0x20 * i)
            raw = d[off:off + n]
            before += n
            pic_stats['references'] += 1
            dig = hashlib.sha1(struct.pack('>HHB', w, hh, fmt) + raw).hexdigest()
            if dig in by_src:
                if not P[by_src[dig]].get('old'):
                    pic_stats['shared_among_moves'] += 1
                else:
                    pic_stats['shared_with_input'] += 1
                tlist.append(by_src[dig])
                continue
            if fmt not in (DX.GX_I8, DX.GX_IA8, DX.GX_RGBA8):
                raise SystemExit('%s: picture %d has GX format %d (dmxpack decodes I8, IA8, RGBA8 only)' % (key, i, fmt))
            img = DX.decode(np.frombuffer(raw, np.uint8), w, hh, fmt)
            f2, note = DX.lossless(img, fmt)
            if f2 == fmt or not DX.tile_ok(w, hh, f2) or (fmt == DX.GX_I8 and f2 == DX.GX_IA8):
                f2, note = fmt, None
            full = DX.encode(img, f2) if f2 != fmt else raw
            if f2 != fmt:
                assert len(full) < len(raw)
            sd = hashlib.sha1(struct.pack('>HHB', w, hh, f2) + full).hexdigest()
            if sd in by_stored:      # (the same picture as one of the input's: its number)
                by_src[dig] = by_stored[sd]
                pic_stats['shared_with_input'] += 1
                tlist.append(by_stored[sd])
                continue
            hv = DX.half(img, f2)
            hb = (DX.encode(hv[0], hv[1]), hv[0].shape[1], hv[0].shape[0], hv[1]) if hv else None
            if note:
                pic_stats['lossless_changes'][note] = pic_stats['lossless_changes'].get(note, 0) + 1
            if not hb:
                pic_stats['no_half'] += 1
            ix = len(P)
            P.append(dict(w=w, h=hh, fmt=f2, full=full, full_size=len(full), half=hb,
                          half_size=len(hb[0]) if hb else len(full), id=tid, old=False))
            by_src[dig] = by_stored[sd] = ix
            pic_stats['new_stored'] += 1
            tlist.append(ix)
        assert len(P) < 65536, 'picture numbers are u16'
        blob = make_blob(d, h, tlist, P)
        keys.append(dict(nat=nat, m=m, src=src, name=key, blob=blob, tlist=tlist, before=before,
                         full=sum(al(P[t]['full_size']) for t in tlist),
                         half=sum(al(P[t]['half_size']) for t in tlist)))
    pic_stats['input_pictures'] = H['ntex']
    pic_stats['total_pictures'] = len(P)
    # ---- cameras
    cams_new = []          # (name, rows bytes, row count)
    cam_rows_ix = {}
    ncam0 = H['ncam']
    cam_notes = {}
    for k in keys:
        src = k['src']
        sched=[]
        for name,rows,L,kind in src.cams:
            if rows in cam_rows_ix:
                ci = cam_rows_ix[rows]
                cam_notes.setdefault(k['name'], []).append('%s shares camera %d' % (name, ci))
            else:
                if ncam0 + len(cams_new) >= 16384:
                    warnings.append('camera table full (16384): %s left out' % name)
                    continue
                ci = ncam0 + len(cams_new)
                cams_new.append((name, rows, L))
                cam_rows_ix[rows] = ci
            sched.append((0, ci, kind, 0))
        if not sched:
            cam_notes.setdefault(k['name'], []).append('no Sword shots read (no c50 camera key passes scene.choose)')
        k['sched'] = sched
    # ---- DMPL: the input's verbatim, the moves' sets after it, a new key table
    pold = od[H['place_off']:H['place_off'] + H['place_size']]
    pn, pk = struct.unpack_from('>II', pold, 8)
    pl = bytearray(pold)
    pl += b'\0' * (al(len(pl), 16) - len(pl))
    entries = [pold[pk + 0x30 * i:pk + 0x30 * (i + 1)] for i in range(pn)]
    place_stats = {}
    for i, k in enumerate(keys):
        sets = k['src'].place[k['name']]['sets']
        body, entry, st = move_place(k['name'], sets, H['nkeys'] + i, len(pl), notes, warnings)
        pl += body
        pl += b'\0' * (al(len(pl), 4) - len(pl))
        entries.append(entry)
        place_stats[k['name']] = st
    pl += b'\0' * (al(len(pl), 16) - len(pl))
    new_pk = len(pl)
    pl += b''.join(entries)
    struct.pack_into('>II', pl, 8, len(entries), new_pk)
    place = bytes(pl)
    # ---- layout: the input, then the new parts
    off = al(len(od))
    chunks = []

    def put(b):
        nonlocal off
        at = off
        chunks.append((at, b))
        off = al(off + len(b))
        return at
    place_at = put(place)
    cam_data_at = [put(c[1]) for c in cams_new]
    for k in keys:
        k['blob_at'] = put(k['blob'])
        k['list_at'] = put(struct.pack('>%dH' % len(k['tlist']), *k['tlist']))
        k['cam_at'] = put(b''.join(struct.pack('>hBBhh', s[0], s[1]&255, s[2] | ((s[1]>>8)<<2), s[3], 0) for s in k['sched'])) if k['sched'] else 0
    for p in P:
        if p['old']:
            continue
        p['full_at'] = put(p['full'])
        p['half_at'] = put(p['half'][0]) if p['half'] else p['full_at']
    nk, nt, nc = H['nkeys'] + len(keys), len(P), ncam0 + len(cams_new)
    ktab = bytearray(od[H['key_off']:H['key_off'] + 0x40 * H['nkeys']])
    for k in keys:
        ktab += struct.pack('>32sIIIIIIII', k['name'].encode()[:31], k['blob_at'], len(k['blob']), k['list_at'],
                            len(k['tlist']), k['full'], k['half'], k['cam_at'], len(k['sched']))
    ttab = bytearray(od[H['tex_off']:H['tex_off'] + 0x20 * H['ntex']])
    for p in P:
        if p['old']:
            continue
        hb = p['half']
        e = bytearray(struct.pack('>HHB3xIIHHIII', p['w'], p['h'], p['fmt'], p['full_at'], p['full_size'],
                                  hb[1] if hb else p['w'], hb[2] if hb else p['h'], p['half_at'],
                                  len(hb[0]) if hb else p['full_size'], p['id']))
        if hb and hb[3] != p['fmt']:
            e[5] = hb[3]
        ttab += e
    ctab = bytearray(od[H['cam_off']:H['cam_off'] + 0x20 * ncam0])
    for (name, rows, L), at in zip(cams_new, cam_data_at):
        ctab += struct.pack('>24sII', name.encode()[:23], L, at)
    key_off = put(bytes(ktab))
    tex_off = put(bytes(ttab))
    cam_off = put(bytes(ctab))
    total = off
    buf = bytearray(total)
    buf[:len(od)] = od
    for at, b in chunks:
        buf[at:at + len(b)] = b
    struct.pack_into('>9I', buf, 8, nk, key_off, nt, tex_off, place_at, len(place), nc, cam_off, total)
    assert nc <= 16384
    if warnings:raise ValueError(warnings)
    Path(output).write_bytes(buf)
    print('DMXK',nk,nt,nc,len(buf))

def model_input(path,dmmd,dest):
 """Use the extended DMMD block, with the original pack kept as an immutable prefix."""
 blob=bytearray(Path(path).read_bytes());section=Path(dmmd).read_bytes()
 a,b=struct.unpack_from('>II',blob,0x2c)
 assert blob[a:a+8]==section[:8] and section[:4]==b'DMMD'
 def names(v,stride,word):
  cnt,off=struct.unpack_from('>II',v,word)
  return [v[off+i*stride:off+i*stride+32].split(b'\0')[0] for i in range(cnt)]
 for stride,word in [(80,8),(64,16)]:
  before=names(blob[a:a+b],stride,word)
  after=names(section,stride,word)
  assert after[:len(before)]==before
 pos=(len(blob)+31)&~31
 blob.extend(bytes(pos-len(blob)))
 blob.extend(section)
 struct.pack_into('>III',blob,0x28,len(blob),pos,len(section))
 Path(dest).write_bytes(blob)
 return dest
