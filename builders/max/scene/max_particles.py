"""Bake Max activation and expiry from the owner's Sword SESD, VFXB and actors.

The stream keeps static BFRES triangle lists and the original BC4 / BC5
channels once, then records a draw per live particle per 60 Hz tick. A draw
holds an affine transform, two colours and the three authored UV transforms.
Camera-facing particles are oriented at playback, in the viewer's actual view.
All stream offsets are absolute. Record layouts are shared with max_particles.inc.

This is a portable evaluator for the Sword resources used here. Random seeds
are repeatable for seeking. Hardware-specific shader callbacks and Nintendo's
random-number generator are not emulated. Unsupported emission volumes and
unbound scene joints are skipped, never replaced with stock effects.

Format references
https://nintendo-formats.com/libs/nw/ptcl/switch.html
https://github.com/KillzXGaming/EffectLibrary/tree/main/EffectLibrary/FileData/EFT2
https://epd.zeldamods.org/wiki/Bfres
"""
from __future__ import annotations

import json
from pathlib import Path
import struct
from tempfile import NamedTemporaryFile
from zipfile import ZipFile

import numpy as np
from scipy.spatial.transform import Rotation

from .max_scene import OUTPUT as SCENE, sequence

OUTPUT = SCENE.with_name('eg_ball01.mptf')

HEADER = struct.Struct('>4s9I')
FRAME = struct.Struct('>2I')
TEXTURE = struct.Struct('>HHIIQ')
MATERIAL = struct.Struct('>4I8sf16s12s2f4Bf32s')
DRAW = np.dtype([('material', '>u4'), ('group', '>u2'), ('age', '>u2'),
                 ('matrix', '>f4', (3, 4)), ('colors', '>f4', (2, 4)),
                 ('uv', '>f4', (3, 2, 3))])
VERTEX = np.dtype([('xyz', '>f4', 3), ('uv', '>f4', (2, 2)), ('color', 'u1', 4)])


def _read(data, at, fmt='I'):
    values = struct.unpack_from('<' + fmt, data, at)
    return values[0] if len(values) == 1 else values


def _floats(p, at, count):
    return np.frombuffer(p, '<f4', count, at).astype(float)


def _references(data, tag):
    start = data.find(tag)
    if start < 0:
        return {}
    end = start + 32 + _read(data, start + 4)
    pos = start + 32
    refs = {}
    while pos < end:
        key, step, length = _read(data, pos, 'QII')
        if key in refs or pos + 16 + length > end or end > len(data):
            raise ValueError(f'Invalid {tag!r} entry')
        refs[key] = data[pos+16:pos+16+length]
        if not step:
            break
        if step < 16 + length:
            raise ValueError('Overlapping resource references')
        pos += step
    return refs


def _geometry(data):
    """Resolve G3NT IDs by Switch FMDL order. Keep per-vertex RGBA and both UVs."""
    refs = _references(data, b'G3NT')
    if not refs:
        return {}
    start = data.index(b'FRES')
    f = data[start:start + _read(data, start + 28)]
    gpu = _read(f, _read(f, 0xb0) + 8)
    result = {}
    for i, key in enumerate(refs):
        mdl = _read(f, 0x28) + 120*i
        vv, shape = _read(f, mdl+32, 'QQ')
        if (f[mdl:mdl+4], f[vv:vv+4], f[shape:shape+4]) != (b'FMDL', b'FVTX', b'FSHP'):
            raise ValueError('Expected one FVTX / FSHP per particle primitive')
        mesh = _read(f, shape+24)
        offset, topology, kind, count, base = _read(f, mesh+32, '5I')
        if topology != 3 or kind != 1 or count % 3 or not count:
            raise ValueError('Expected a 16-bit triangle list')
        ids = np.frombuffer(f, '<u2', count, gpu + offset).astype('i4') + base
        vbase, columns, buffers, _, n = _read(f, vv+72, 'IBBHI')
        stride = _read(f, _read(f, vv+56))
        if buffers != 1 or ids.max() >= n or n > 65536:
            raise ValueError('Invalid VFXB primitive')
        verts = np.zeros(n, dtype=VERTEX)
        verts['color'] = 255
        fields = set()
        for j in range(columns):
            a = _read(f, vv+8) + j*16
            name = _read(f, a) + 2
            field = f[name:name+3]
            fmt, off = _read(f, a+8, 'IH')
            formats = {0x1805: ('<f4', 3, 1), 0x1201: ('<u2', 2, 65535),
                       0x1202: ('<i2', 2, 32767), 0x1205: ('<f2', 2, 1),
                       0x901: ('u1', 2, 255), 0xb01: ('u1', 4, 1)}
            if field not in (b'_p0', b'_c0', b'_u0', b'_u1'):
                continue
            dtype, width, div = formats[fmt]
            values = np.ndarray((n, width), dtype, f, gpu + vbase + off,
                                (stride, np.dtype(dtype).itemsize))
            if field == b'_p0':
                verts['xyz'] = values
            elif field == b'_c0':
                verts['color'] = values
            else:
                verts['uv'][:,int(field[-1:])] = values.astype(float) / div
            fields.add(field)
        if not {b'_p0', b'_u0'}.issubset(fields):
            raise ValueError('Missing position or UV')
        if b'_u1' not in fields:
            verts['uv'][:,1] = verts['uv'][:,0]
        result[key] = verts[ids]
    return result


def _primitives(data):
    """PRMA has its own float4 streams for emission volumes and trimmed quads."""
    pos = data.find(b'PRIM')
    result = {}
    while pos >= 0:
        body = pos + _read(data,pos+20)
        h = _read(data,body,'Q20I')
        uid,n = h[:2]
        count = h[13]
        if n > 65536 or count > 65535 or not n or count % 3:
            raise ValueError('Invalid VFXB PRIM')
        def values(i):
            return np.frombuffer(data,'<f4',n*4,body+h[i]).reshape(n,4)
        vert = np.zeros(n,dtype=VERTEX)
        vert['xyz'] = values(14)[:,:3]
        vert['uv'][:,0] = values(18)[:,:2]
        vert['uv'][:,1] = values(18)[:,2:4] if h[11] else vert['uv'][:,0]
        vert['color'] = np.rint(255*values(17)) if h[17] else 255
        normals = values(15)[:,:3] if h[15] else None
        ids = np.frombuffer(data,'<u4',count,body+h[19])
        if np.any(ids>=n):
            raise ValueError('Invalid PRIM index')
        result[uid] = (vert,normals,vert[ids])
        step = _read(data,pos+12,'i')
        if step <= 0:
            break
        pos += step
        if data[pos:pos+4] != b'PRIM':
            raise ValueError('Invalid PRIM sibling')
    return result


def _asset(archive, meta):
    data = archive.read(meta['source'])
    return _decode_asset(data,meta)


def _decode_asset(data, meta):
    if data[:4] != b'VFXB' or data[8:12] != b'\0\4\x16\0' or len(meta['sets']) != 1:
        raise ValueError('Expected a Sword VFXB 22.4.0 emitter set')
    textures = {t['name']: t for t in meta['textures']}
    refs = {i: textures[s.rstrip(b'\0').decode('ascii')]
            for i, s in _references(data, b'GTNT').items()}
    emitters,parents,attributes = [],{},{}
    def walk(child,parent=None):
        start = child['offset']
        chunk = data[start:start + child['size']]
        offset = _read(chunk, 20)
        if chunk[:4] != b'EMTR' or len(chunk)-offset < 0xac0:
            raise ValueError('Truncated VFXB emitter')
        p = chunk[offset:offset+0xac0]
        name = child['name']
        emitters.append((name, p))
        if parent is not None:
            parents[name] = parent
        fields = attributes[name] = {}
        at = _read(chunk,16,'i')
        while at > 0:
            tag,length,_,step,_,body = _read(chunk,at,'4s5i')
            if body<32 or body>length or at+length>len(chunk):
                raise ValueError('Invalid emitter attribute')
            fields[tag] = chunk[at+body:at+length]
            if step<=0:
                break
            at += step
        for row in child['children']:
            walk(row,name)
    for child in meta['sets'][0]['children']:
        walk(child)
    return emitters, _geometry(data), refs, _primitives(data), parents, attributes


def _common(name):
    """The engine's common effects are independent of the SESD #95 list."""
    from .dynamax import SWORD
    from .max_scene import emitters
    from .source_models import ModelPak, sword, decode_texture
    pak = ModelPak(SWORD/'archive/battle/effect'/f'{name}.gfpak')
    data = next(d for i in range(len(pak.entries))
                if (d:=pak.read_index(i)).startswith(b'VFXB'))
    sets = emitters(data)
    if len(sets) != 1 or sets[0]['name'] != name:
        raise ValueError('Wrong common Sword effect')
    textures = []
    for t in sword.bntx.textures(data[data.index(b'BNTX'):]):
        fmt = t['format']
        if fmt == 'unknown_701':
            # BNTX 0x0701 is RGB565. Use the existing Tegra two-byte
            # detiler, whose RG8 output maps the two bytes to R and A.
            w,h,b = decode_texture(dict(t,format='rg8'))
            pair = np.frombuffer(b,np.uint8).reshape(-1,4).astype(np.uint16)
            u = pair[:,0] | (pair[:,3]<<8)
            rgba = np.column_stack(((u&31)*255//31, ((u>>5)&63)*255//63,
                                    (u>>11)*255//31, np.full(len(u),255)))
            pixels = rgba.astype(np.uint8).tobytes()
            fmt = 'rgb565'
        else:
            w,h,pixels = decode_texture(t)
        textures.append(dict(name=t['name'],rgba=name+'/'+t['name'],width=w,height=h,
                             pixels=pixels,format=fmt))
    return _decode_asset(data,dict(sets=sets,textures=textures))


def _environment(events,data,frames):
    """Bind the common engine effects at scene cues, separately from #95.

    The original environment controller isn't in the scene ZIP. The landing
    cut and the delayed #39 contact provide timing estimates for that layer.
    The matching storm primitive in Sword's co-op sequence supplies its
    physical height. Its animation timing stays on the Max Ball timeline.
    """
    from .dynamax import SWORD
    path = SWORD/'battle/waza/sequence/eg_coop_storm04.bseq'
    sky = path.read_bytes()
    refs = sequence(sky)['events']
    which = next(e['group'] for e in refs if any(n.endswith('/eg_coop_storm_sky.ptcl')
                                                for n in e.get('assets',())))
    anchor = next(e for e in refs if e['group']==which and e['command']==100)
    height = _floats(sky,anchor['offset']+4,3)
    cut = next(e['start'] for e in events if e['command']==59)
    cue = next(e for e in events if e['command']==39)
    impact = cue['start'] + _read(data,cue['offset']+8)
    reveal = next(e['start'] for e in events if e['command']==183)
    size = next(e['effect_scale'] for e in reversed(events) if e['command']==104
                and e['group']==34 and e['end']<=impact)
    for token,path,tick,stop,center,scale in (
            (65535,'eg_cmn_G_Storm',0,frames,height,(1.,1.,1.)),
            (65534,'eg_cmn_land_smoke_g',impact,reveal,(0.,0.,0.),size)):
        track = np.tile(np.eye(4)[:3],(stop-tick,1,1))
        track[:,:,:3] *= scale
        track[:,:,3] = center
        # A persistent sky layer has several differently aged shells when
        # the trainer camera cuts away. Warm up from the start of the shot.
        yield dict(group=token,start=tick,end=stop,assets=[path],
                   visible=cut if token==65535 else tick), (track,stop)


def _ramp(events, initial, field, ticks):
    values = np.tile(initial, (len(ticks), 1)).astype(float)
    for event in events:
        if field not in event:
            continue
        start, end = event['start'], event['end']
        if start > ticks[-1]:
            break
        mask = ticks >= start
        u = np.clip((ticks[mask] - start) / max(1, end-start), 0, 1) if end > start else 1.
        if event.get('curve') == 9:
            u = 1.-(1.-u)**3
        elif event.get('curve') == 8:
            u = u**3
        before = values[mask][0]
        values[mask] = before + np.asarray(u).reshape(-1,1)*(np.array(event[field])-before)
    return values


def _anchors(scene, actor_path=None, pc=0):
    """Trainer space through the throw. At the landing cut rebase the ball once."""
    from .max_ball import read_anchors, OUTPUT as BALL
    from .max_trainer import locator
    meta, poses, hand = read_anchors(actor_path or BALL)
    if meta['sequence'] != 'eg_ball01' or meta['branch'] != 123 or meta['actors'][0] != 'p2':
        raise ValueError('Expected an eg_ball01 PC2 actor stream')
    count = scene['end']
    # SESD object 4 is the ordinary Ball. #121 loads it, then #139
    # parents its Waist joint to the trainer's loc_ob_ball.
    normal = meta['ordinary_end']+1
    anchors = {'ordinary_waist':hand[pc*normal:(pc+1)*normal],
               'trainer_axes':np.array((-1.,1.,-1.) if pc == 0 else (1.,1.,1.))}
    for name in ('RHand', 'loc_ob_ball'):
        src = locator(meta['actors'][pc], name)
        anchors[name] = src[:,:3]
    stride = meta['end'] - meta['start'] + 1
    for idx, name in enumerate(meta['joints']):
        src = poses[pc*stride:(pc+1)*stride, idx].astype(float)
        first = meta['landing'] - meta['start']
        offset = next(k['position'] for k in meta['tracks']
                      if k['start'] == meta['landing'] and k['conditions'].get('9') == 123
                      and 'position' in k)
        src[first:,:,3] += offset
        # The original landing animation is set on the +2500 cm stage line.
        src[first:,2,3] -= 2500.
        anchors[name] = src[np.clip(np.arange(count)-meta['start'], 0, len(src)-1)]
    return anchors


def _placement(event, events, data, anchors):
    ticks = np.arange(event['start'], event['end'])
    track = np.tile(np.eye(4)[:3], (len(ticks), 1, 1))
    group = event['group']
    keys = [k for k in events if k['group'] == group]
    scales = _ramp(keys, [1., 1., 1.], 'effect_scale', ticks)
    stop = next((k['start'] for k in keys if k['command'] == 96), event['end'])
    for key in keys:
        cmd = key['command']
        raw = data[key['offset']:key['offset']+key['size']]
        i = max(0, key['start'] - ticks[0])
        if i >= len(ticks):
            continue
        if cmd == 98:
            # Cam-space zoom flash. GF uses positive camera depth.
            track[i:,:,3] = _floats(raw,0,3)*(1.,1.,-1.)
        elif cmd == 99:
            # #99 positions use actor points. A new binding can replace the
            # pivot mid-effect when the normal-size actor returns.
            point = _read(raw, 4)
            if point == 0 and point not in anchors:
                motion = [dict(k,curve=_read(data,k['offset']+28)) for k in events
                          if k['command']==2 and k['group']==2]
                xyz = _ramp(motion, (0,0,0), 'position', ticks)[i:]
            else:
                xyz = np.asarray(anchors.get((point, key['start']),
                                             anchors.get(point, (0,0,0))))
                if xyz.ndim == 2:
                    # Word 7 differs between the initial bursts and the
                    # shine. Interpret it as follow versus capture on bind.
                    xyz = xyz[ticks[i:]] if _read(raw,28) else xyz[ticks[i]]
            track[i:,:,3] = _floats(raw, 8, 3) + xyz
        elif cmd in (110, 113, 102, 101):
            loc = 8 if cmd == 113 else 4
            joint = raw[loc:loc+32].partition(b'\0')[0].decode('ascii')
            if _read(raw, 0, 'i') == -1:
                track[i:] = track[max(0,i-1)]
                continue
            if cmd in (110,101) and _read(raw, 0) == 4:
                joint = 'ordinary_waist'
            if joint not in anchors:
                return None
            poses = np.asarray(anchors[joint])
            src = poses[ticks[i:].clip(max=len(poses)-1)]
            axes = anchors['trainer_axes'] if ticks[i]<449 else 1.
            if cmd in (101,102):
                end = min(key['end']-ticks[0],len(ticks)-1)
                offset = _floats(raw,36,3)*axes if cmd == 102 else 0.
                if end > i:
                    u = np.linspace(0,1,end-i+1)[:,None]
                    if _read(raw,len(raw)-4) == 9:
                        u = 1.-(1.-u)**3
                    track[i:end+1,:,3] += u*(src[:end-i+1,:,3]+offset-track[i:end+1,:,3])
                    track[end+1:,:,3] = track[end,:,3]
                else:
                    track[i:,:,3] = src[0,:,3]+offset
                continue
            # Source offset and yaw are independent of the attachment flags.
            pos = _floats(raw, 48 if cmd==110 else 52, 3)*axes
            track[i:,:,3] = src[:,:,3] + pos
            if cmd == 110 and _read(raw,44):
                track[i:,:,:3] = src[:,:,:3]
        elif cmd == 105:
            track[i:,:,:3] = Rotation.from_euler('xyz', _floats(raw,0,3), degrees=True).as_matrix()
    track[:,:,:3] *= scales[:,None,:]
    return track, stop


def _births(p, time, rng):
    start, _, duration, rate, jitter, interval, variance = _read(p,0x7f4,'3If3i')
    end = min(time, start + duration) if p[0x7f0] else time
    frames, ordinals, counts = [], [], []
    if not 0 < rate <= 1024:
        return None
    t, acc = start, 0.
    while t < end:
        acc += rate * (1.-rng.random()*jitter*.01)
        count = int(acc)
        acc -= count
        frames.extend([t]*count)
        ordinals.extend(range(count))
        counts.extend([count]*count)
        t += 1 + max(0, interval - int(rng.random()*variance))
    if not frames:
        return None
    return np.array(frames), np.array(ordinals), np.array(counts)


def _unit(x):
    n = np.linalg.norm(x, axis=-1, keepdims=True)
    return x / np.where(n, n, 1.)


def _positions(p, ordinals, counts, rng, primitive=None):
    n = len(ordinals)
    kind = p[0x838]
    longitude, latitude, phase, _, caliber = _read(p,0x840,'5f')
    radii = _floats(p,0x85c,3)*_floats(p,0x868,3)
    if kind == 15:
        vertices,normals,_ = primitive
        choice = rng.integers(len(vertices),size=n)
        pos = vertices['xyz'][choice].astype(float)
        normal = normals[choice] if normals is not None else _unit(pos)
    elif kind == 14:
        # Rectangle circumference in local XZ. The camera line set rotates
        # that plane onto the image plane with its own emitter rotation.
        uv = rng.uniform(-1,1,(n,2))
        side = rng.random(n) < radii[0]/(radii[0]+radii[2])
        uv[side,1] = np.sign(uv[side,1])
        uv[~side,0] = np.sign(uv[~side,0])
        pos = np.column_stack((uv[:,0],np.zeros(n),uv[:,1]))*radii
        normal = _unit(pos)
    elif kind in (1,2,3):
        divisions = max(1,_read(p,0x880))
        arc = np.arange(n)%divisions/divisions if kind == 2 else rng.random(n)
        phi = arc*longitude + phase
        normal = np.column_stack((np.cos(phi), np.zeros(n), np.sin(phi)))
        distance = np.ones(n) if kind != 3 else np.sqrt(rng.uniform((1.-caliber)**2,1,n))
    elif kind in (0,5,6,7):
        # Equal-area spherical distribution for the divided sphere modes.
        if kind in (5,6):
            phi = np.arange(n) * (np.pi*(3.-np.sqrt(5.))) + phase
            y = 1. - 2.*(ordinals+.5)/counts
        else:
            phi = rng.random(n)*longitude + phase
            y = rng.uniform(np.cos(latitude),1,n)
        r = np.sqrt(np.maximum(0.,1.-y*y))
        normal = np.column_stack((r*np.sin(phi), y, r*np.cos(phi)))
        distance = (np.zeros(n) if kind == 0 else
                    np.cbrt(rng.random(n)) if kind == 7 else np.ones(n))
    else:
        raise ValueError(f'Unsupported volume {kind}')
    if kind not in (14,15):
        pos = normal * radii * distance[:,None]
    pos += rng.uniform(-1,1,pos.shape)*_read(p,0x810,'f')
    speed, directional, dx, dy, dz, cone, spread, vx, vy, vz, pct, _ = _read(p,0x964,'12f')
    direction = np.broadcast_to((dx,dy,dz), pos.shape).copy()
    if cone:
        direction = _unit(direction + np.tan(np.radians(cone))*rng.uniform(-1,1,pos.shape))
    vel = normal*speed + direction*directional + rng.uniform(-1,1,pos.shape)*(vx,vy,vz)
    vel[:,[0,2]] += spread*_unit(pos[:,[0,2]])
    vel *= 1. - rng.random((n,1))*pct*.01
    return pos, vel


def _keys(p, channel, default, age, life, ids, rng, count):
    n = _read(p,0x60+4*channel)
    modes = (p[0x99c], p[0x99e], p[0x99d], p[0x99f], 2)
    if n > 8:
        raise ValueError('Unexpected VFXB animation length')
    if not n or not modes[channel]:
        return np.broadcast_to(default, (len(age),3))
    offset = (0x3c0,0x440,0x4c0,0x540,0x600)[channel]
    values = _floats(p,offset,n*4).reshape(-1,4)
    if modes[channel] == 3:
        return values[rng.integers(n,size=count)[ids],:3]
    phase = age/life
    if p[0x8d8+channel]:
        period = _read(p,0x8e4+channel*4)
        phase = phase*100./max(period,1)
        if p[0x8dd+channel]:
            phase += rng.random(count)[ids]
        phase %= 1.
    return np.column_stack([np.interp(phase,values[:,3],v) for v in values[:,:3].T])


def _uv(p, slot, age, life, ids, rng, count):
    off = 0xa50+slot*16
    mode, scroll, rotate, scale, repeat, rev_u, rev_v, rand = p[off:off+8]
    s = _floats(p,0x2c0+slot*80,20)
    t = age[:,None]
    a = s[2:4] + s[4:6]*rng.random((count,2))[ids] + t*s[0:2] if scroll else np.zeros((len(t),2))
    b = s[8:10] + s[10:12]*rng.random((count,2))[ids] + t*s[6:8] if scale else np.ones((len(t),2))
    # Several Sword sprites store just a quadrant. The texture repeat enum
    # expands the domain before mirrored addressing reconstructs the sprite.
    b *= (1+(repeat&1),1+((repeat>>1)&1))
    angle = s[13] + s[14]*rng.random(count)[ids] + age*s[12] if rotate else np.zeros(len(t))
    flip = (rng.integers(2,size=(count,2))[ids] * (rev_u,rev_v)).astype(bool)
    a[flip] += b[flip]
    b[flip] *= -1
    cells = np.ones(2)
    if mode:
        start = 0x110 + slot*144
        n, freq, nrand, _ = _read(p,start,'4f')
        n, nx, ny = int(n), int(s[18]), int(s[19])
        if mode == 4 and not n:
            n = 1
        if not 1 <= n <= 32 or nx < 1 or ny < 1:
            raise ValueError('Invalid VFXB pattern dimensions')
        if mode == 1:
            idx = (age * n / life).astype(int)
        elif mode == 4:
            idx = rng.integers(max(1,int(nrand)), size=count)[ids]
        else:
            idx = (age/max(freq,1)).astype(int)
            if rand:
                idx += rng.integers(n,size=count)[ids]
            if mode == 3:
                idx %= n
        cell = np.frombuffer(p,'<i4',32,start+16)[np.minimum(idx,n-1)]
        if mode == 4 and nrand > n:
            cell = idx
        cells = np.array((nx,ny))
        a += np.column_stack((cell%nx,cell//nx))
    cs, sn = np.cos(angle), np.sin(angle)
    uv = np.empty((len(t),2,3))
    uv[:,0,0], uv[:,1,1] = cs*b[:,0], cs*b[:,1]
    uv[:,0,1], uv[:,1,0] = -sn*b[:,1], sn*b[:,0]
    uv[:,:,2] = a
    if rotate:
        uv[:,:,2] += .5*(b-uv[:,:,:2].sum(axis=2))
    return uv/cells[None,:,None]


def _emitter_keys(data, ticks):
    keys = _floats(data,12,4*_read(data,4)).reshape(-1,4)
    return np.column_stack([np.interp(ticks,keys[:,3],column) for column in keys[:,:3].T])


def _draws(event, placement, mat, p, primitive=None, *, attributes, seed):
    track, stop = placement
    start = event['start']
    rng = np.random.default_rng([_read(p,0x760), event['group'], seed])
    births = _births(p, stop-start, rng)
    if births is None:
        return None
    born, ordinal, total = births
    count = len(born)
    life, random_life = _read(p,0x8b8,'ii')
    span = np.maximum(1,(life*(1.-rng.random(count)*random_life*.01)).astype(int))
    # Scene cuts truncate visibility, never the source life curves.
    lifetime = span.copy()
    if p[0x8a8]:
        span[:] = len(track)
    span = np.minimum(span,len(track)-born)
    ids = np.repeat(np.arange(count),span)
    age = np.arange(len(ids)) - np.repeat(span.cumsum()-span,span)
    tick = born[ids] + age
    life = lifetime[ids]
    out = np.zeros(len(ids), dtype=DRAW)
    out['material'], out['group'], out['age'] = mat, event['group'], age
    key = lambda channel, base: _keys(p,channel,base,age,life,ids,rng,count)
    for j in range(2):
        rgba = _floats(p,0x9a0+j*16,4)
        out['colors'][:,j,:3] = key(2*j,rgba[:3])
        out['colors'][:,j,3] = key(2*j+1,rgba[3])[:,0]
        out['colors'][:,j] *= _floats(p,0x7ac+j*16,4)
    alpha = out['colors'][:,0,3]
    fade, fadein = _read(p,0x768,'ii')
    if fadein > 0:
        alpha *= np.minimum(1.,(tick+1)/fadein)
    if p[0x755] and fade > 0:
        alpha *= np.clip((stop-start+fade-tick)/fade,0.,1.)
    for slot in range(3):
        if _read(p,0x9f0+slot*32,'q') != -1:
            out['uv'][:,slot] = _uv(p,slot,age,life,ids,rng,count)

    emitter = _floats(p,0x770,15).reshape(5,3)
    trans = emitter[0] + rng.uniform(-1,1,3)*emitter[1]
    rot = Rotation.from_euler('xyz',emitter[2]+rng.uniform(-1,1,3)*emitter[3]).as_matrix()
    follow = p[0x753]
    matrix = track[tick if follow == 0 else born[ids],:,:3]
    pivot = track[born[ids] if follow == 1 else tick,:,3]
    origin, vel = _positions(p,ordinal,total,rng,primitive)
    drag = _read(p,0xc0,'f')
    t = age[:,None]
    gravity = _floats(p,0xb0,3)*_read(p,0xbc,'f')
    if abs(drag-1.) < 1.e-6:
        distance, fall = t, .5*t*(t+1)
    else:
        distance = (1.-drag**t)/(1.-drag)
        fall = (t-distance)/(1.-drag)
    # Volume SRT controls the emission surface. Applying the surface scale
    # again to the sprite would inflate the Ball's arc by a factor of 8.5.
    pos = (origin*emitter[4])[ids] + distance*vel[ids]
    if b'FSPN' in attributes:
        spin = attributes[b'FSPN']
        speed, axis = _read(spin,0,'fI')
        if axis<=2:
            pos = Rotation.from_euler('xyz'[axis],age[:,None]*speed).apply(pos)
    pos = pos@rot.T + trans
    if b'EATR' in attributes:
        pos += _emitter_keys(attributes[b'EATR'],tick if follow==0 else born[ids])-emitter[0]
    if not p[0x7f1]:
        pos += fall*gravity@rot.T
    center = pivot + (matrix @ pos[:,:,None])[:,:,0]
    if p[0x7f1]:
        center += fall*gravity
    initial = _floats(p,0x700,3) + rng.random((count,3))*_floats(p,0x710,3)
    velocity = _floats(p,0x720,3) + rng.uniform(-1,1,(count,3))*_floats(p,0x730,3)
    velocity *= np.where(rng.integers(2,size=(count,3))*list(p[0x8ad:0x8b0]), -1., 1.)
    decay = _read(p,0x72c,'f')
    delta = (1.-decay**t)/(1.-decay) if abs(decay-1.)>1.e-6 else t
    angles = initial[ids]+velocity[ids]*delta
    basis = Rotation.from_euler('xyz',angles).as_matrix()
    random_scale = rng.random((count,1 if p[0x9da] else 3))
    size = (_emitter_keys(attributes[b'EASL'],born) if b'EASL' in attributes
            else _floats(p,0x9c0,3))
    size = size*(1.-random_scale*_floats(p,0x9cc,3)*.01)
    dimensions = key(4,1.)*size[ids]
    if p[0x8aa] in (0,2) or (p[0x8aa] == 5 and _read(p,0x8c8,'q') == -1):
        dimensions *= np.linalg.norm(matrix@rot,axis=1)
    else:
        basis = matrix @ rot @ basis
    out['matrix'][:,:,:3] = basis * dimensions[:,None,:]
    if p[0x8aa] == 5 and _read(p,0x8c8,'q') == -1:
        # The third column is free for quads. Preserve the direction in
        # space so the runtime can align it to the actual camera's plane.
        out['matrix'][:,:,2] = (matrix @ rot @ vel[ids,:,None])[:,:,0]
    out['matrix'][:,:,3] = center
    return start+tick,out


def _children(event, placement, parent):
    """Each parent instance owns a moving child emitter until it expires."""
    if parent is None:
        return
    ticks,draws = parent
    first = np.flatnonzero(draws['age']==0)
    for i,(begin,end) in enumerate(zip(first, [*first[1:],len(ticks)])):
        start = int(ticks[begin])
        stop = min(placement[1],int(ticks[end-1])+1)
        if stop<=start:
            continue
        track = placement[0][ticks[begin:end]-event['start']].copy()
        track[:,:,3] = draws['matrix'][begin:end,:,3]
        yield dict(event,start=start), (track,stop), i+1


def bake(archive, *, anchors=None, actor_path=None):
    """Return an in-memory MPTF and a report of included and skipped groups."""
    assets = json.loads(archive.read('manifest.json'))['assets']
    data = archive.read(assets['battle/waza/sequence/eg_ball01.bseq']['source'])
    scene = sequence(data)
    actors = ([_anchors(scene,actor_path,pc) for pc in (0,1)]
              if anchors is None else [anchors])
    def instances():
        for pc,sockets in enumerate(actors):
            conditions = {'1': pc+1, '9': 123, '27': 226}
            events = [e for e in scene['events']
                      if all(conditions.get(k) == v for k,v in e['conditions'].items())]
            for event in events:
                if event['command'] == 95:
                    yield pc,event,_placement(event,events,data,sockets)
            for event,placed in _environment(events,data,scene['end']):
                yield pc,event,placed

    return _pack(archive,assets,scene,len(actors),instances())


def _pack(archive, assets, scene, sides, instances):
    frames = scene['end']*sides
    mats, textures, geometry, sets, seeds = {}, {}, {}, {}, {}
    report = {'groups': [], 'skipped': [], 'sides':sides, 'common':{}}
    draws = []
    for pc,event,placement in instances:
        group = event['group']
        if placement is None:
            report['skipped'].append((group,'unbound locator'))
            continue
        path = event['assets'][0]
        if path not in sets:
            sets[path] = _common(path) if group>=65534 else _asset(archive,assets[path])
        emitters, meshes, references, primitives, parents, attributes = sets[path]
        states = {}
        if group>=65534:
            report['common'][path] = (event['visible'],event['end'])
        elif not pc:
            report['groups'].append(group)
        for name,p in emitters:
            if p[0x838] not in (0,1,2,3,5,6,7,14,15):
                report['skipped'].append((group,name,'volume',p[0x838]))
                continue
            if (path,name) not in mats:
                mesh = _read(p,0x8c8,'q')
                if mesh != -1:
                    geometry[(path,mesh)] = meshes[mesh]
                elif p[0x8a9] and _read(p,0x8d0,'q') != -1:
                    mesh = _read(p,0x8d0,'q')
                    geometry[(path,mesh)] = primitives[mesh][2]
                refs, modes = [], bytearray()
                for slot in range(3):
                    off = 0x9f0+32*slot
                    tex = _read(p,off,'q')
                    if tex != -1:
                        t = references[tex]
                        if t['rgba'] not in textures:
                            textures[t['rgba']] = (len(textures)+1,tex,t)
                        refs.append(textures[t['rgba']][0])
                    else:
                        refs.append(0)
                    modes.extend((p[off+8],p[off+9],p[off+10],p[0xa58+16*slot]))
                mats[path,name] = (len(mats), (path,mesh), refs, bytes(modes), p)
                if name not in parents:
                    seeds[path,name] = len(seeds)
            prim = primitives[_read(p,0x878,'q')] if p[0x838]==15 else None
            parent = parents.get(name)
            sources = (_children(event,placement,states[parent]) if parent else
                       [(event,placement,0)])
            for source,track,ordinal in sources:
                seed = seeds[path,parent or name] + 65536*ordinal
                result = _draws(source,track,mats[path,name][0],p,prim,
                                attributes=attributes[name],seed=seed)
                states[name] = result
                if result is not None:
                    active = result[0] >= event.get('visible', event['start'])
                    draws.append((result[0][active]+pc*scene['end'],result[1][active]))
    if not draws:
        raise ValueError('No supported original particle emitters')
    frame_at = HEADER.size
    mat_at = frame_at + frames*FRAME.size
    tex_at = mat_at + len(mats)*MATERIAL.size
    buf = bytearray(tex_at + len(textures)*TEXTURE.size)
    for index,uid,t in textures.values():
        raw = t['pixels'] if 'pixels' in t else archive.read(t['rgba'])
        w,h = t['width'], t['height']
        channels = {'bc4': 1,'bc5': 2,'bc7':4,'rgb565':4}[t['format']]
        if len(raw) != 4*w*h:
            raise ValueError('Invalid particle texture')
        TEXTURE.pack_into(buf,tex_at+(index-1)*TEXTURE.size,w,h,channels,len(buf),uid)
        channels_data = np.frombuffer(raw,np.uint8).reshape(-1,4)[:,:channels]
        buf.extend(channels_data.tobytes())
    offsets = {}
    for ref,vertices in geometry.items():
        offsets[ref] = len(buf)
        buf.extend(struct.pack('>I',len(vertices)))
        buf.extend(vertices.tobytes())
    for (path,name),(idx,mesh,refs,modes,p) in mats.items():
        layer = 2 if path == 'eg_cmn_G_Storm' else 3 if name.startswith('LightParam') else int(p[0x838]==14)
        MATERIAL.pack_into(buf,mat_at+idx*MATERIAL.size,offsets.get(mesh,0),*refs,
                           p[0x898:0x8a0],_read(p,0x8a0,'f'),p[0x8f8:0x908],
                           modes,*_read(p,0xd0,'2f'),
                           p[0x8aa],p[0x8ac],p[0x751],layer,_read(p,0x3b0,'f'),
                           name.encode('ascii')[:31])
    times = np.concatenate([k for k,_ in draws])
    stream = np.empty(len(times),dtype=DRAW)
    at = 0
    for _,particles in draws:
        stream[at:at+len(particles)] = particles
        at += len(particles)
    stream = stream[times.argsort(kind='stable')]
    for field in ('matrix','colors','uv'):
        if not np.isfinite(stream[field]).all():
            raise ValueError(f'Nonfinite particle {field}')
    counts = np.bincount(times,minlength=frames)
    cursor = len(buf)
    for i,n in enumerate(counts):
        FRAME.pack_into(buf,frame_at+i*FRAME.size,n,cursor)
        cursor += int(n)*DRAW.itemsize
    buf.extend(stream.tobytes())
    HEADER.pack_into(buf,0,b'MPTF',1,len(buf),frames,frame_at,len(mats),mat_at,
                     len(textures),tex_at,DRAW.itemsize)
    report.update(materials=len(mats),textures=len(textures),meshes=len(geometry),
                  draws=len(times),peak=int(counts.max()),bytes=len(buf))
    return buf,report


def build(scene=SCENE, dest=None, *, anchors=None, actor_path=None):
    """Write the private particle stream atomically after both actor bakes."""
    path = Path(dest or OUTPUT)
    with ZipFile(scene) as archive:
        content, report = bake(archive,anchors=anchors,actor_path=actor_path)
    return _write(path,content,report)


def _write(path, content, report):
    path.parent.mkdir(parents=True,exist_ok=True)
    with NamedTemporaryFile(dir=path.parent,delete=False) as tmp:
        tmp.write(content)
    Path(tmp.name).replace(path)
    print(json.dumps(report))
    return path
