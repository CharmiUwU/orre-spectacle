"""Read our dump's skeletal tracks and battle camera data at a 60 Hz sample clock."""
import sys
from pathlib import Path
import math
import struct
import numpy as np
import functools
import measure
from tools.gcdisc import Disc, Fsys
import rom3ds, gfmodel, gfmotion

def data():
    rom = cartridge
    raw = rom3ds.parse_mini(rom.garc('/a/1/7/4').get_entry(0))[1][0]
    model_offset = struct.unpack_from('<I',raw,24)[0]
    offset = struct.unpack_from('<I',raw,model_offset+1+raw[model_offset])[0]
    skel = gfmodel.read_gfmodel(raw[offset:])['skeleton']
    return skel,rom.garc('/a/0/8/7')

def camera(d,ts):
    """Decode GFMotion camera, angles in radians, position in local cm."""
    n=struct.unpack_from('<I',d,4)[0]
    sections={kind:(length,off) for kind,length,off in struct.iter_unpack('<III',d[8:8+n*12])}
    frames=struct.unpack_from('<I',d,sections[0][1])[0]
    size,p=sections[9]
    nb,names=struct.unpack_from('<II',d,p)
    assert nb==1
    ch,_,nbytes=struct.unpack_from('<III',d,p+8+names)
    pos=p+8+names+12
    channels=[]
    for j in range(10):
        track,pos=gfmotion._decode_keyframe_list(d,pos,(ch>>(j*3))&7,frames)
        channels.append(gfmotion.evaluate_timeline(track,ts,0.0))
    assert pos==p+size
    return np.array(channels).T

def xyz(rot):
    x,y,z=rot.T
    sx,sy,sz=np.sin([x,y,z])
    cx,cy,cz=np.cos([x,y,z])
    return np.stack([cy*cz, sx*sy*cz-cx*sz, cx*sy*cz+sx*sz, cy*sz, sx*sy*sz+cx*cz, cx*sy*sz-sx*cz,-sy,sx*cy,cx*cy],-1).reshape(-1,3,3)

def axis(half):
    mag=np.linalg.norm(half,axis=1)
    x,y,z=(half*np.sinc(mag[:,None]/np.pi)).T
    w=np.cos(mag)
    return np.stack([1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)],-1).reshape(-1,3,3)

def mv(m,v):
    return np.einsum('...ij,...j->...i',m,v)

def poses(bones,motion,ts):
    """World matrices in Ultra Sun's trainer space. All animation curves evaluated with source Hermite slopes."""
    # GF Euler tracks can wrap by 2π within a single 30 Hz interval.
    # Sample integer poses and interpolate on SO(3), prior to world composition.
    tt=np.arange(int(np.ceil(np.max(ts)))+2)
    i=ts.astype(int)
    u=ts-i
    q,ref={},{}
    for b in bones:
        name,parent=b['name'],b['parent']
        if name.startswith(('Upper','Lower','RUpper','LUpper','LLower','RLower','RSide','LSide','LBag','RBag','LFinger','RFinger')):continue
        track=motion['bones'].get(name,{})
        flag=track.get('is_axis_angle',False)
        channels=track.get('tracks',[[]]*9)
        if not any(channels[3:6]):flag=False
        rot=(0.,0.,0.) if flag else b['rotation']
        default=list(rot)+list(b['translation'])
        values=np.array([gfmotion.evaluate_timeline(ch,tt,v) for ch,v in zip(channels[3:9],default)]).T
        basis=(axis if flag else xyz)(values[:,:3])
        rel=basis[i].swapaxes(1,2)@basis[i+1]
        c=np.clip((np.trace(rel,axis1=1,axis2=2)-1)*.5,-1.,1.)
        spin=rel[:,[2,0,1],[1,2,0]]-rel[:,[1,2,0],[2,0,1]]
        half=u*.5*np.arccos(c)/np.maximum(1.e-9,np.linalg.norm(spin,axis=1))
        basis=basis[i]@axis(spin*half[:,None])
        offset=values[i,3:]+u[:,None]*(values[i+1,3:]-values[i,3:])
        if parent in q:
            offset=q[parent]+mv(ref[parent],offset)
            basis=ref[parent]@basis
        q[name],ref[name]=offset,basis
    return q,ref

def clip(ar,num):
    return gfmotion.read_gfmotion(rom3ds.parse_mini(ar.get_entry(num))[1][0])


@functools.lru_cache(maxsize=2)
def xd(name):
    """Read the two battle trainer rigs from XD. The engine appends a root socket."""
    which={'michael':('rinto_0101',84,59,19.5,16),'wes':('ken_a1',62,9,10,23)}
    model,count,animation,frame,pelvis=which[name]
    fs=Fsys(disc.read(f'pkx_{model}.fsys'))
    data=fs.extract(fs.entries[0])
    arc,_,_=measure.split(data)
    actor=measure.hsd_read.Reader(arc).read(False)
    if len(actor.joints)!=count:
        raise ValueError(f'Unsupported XD trainer skeleton {name}')
    parents=np.asarray([j.parent for j in actor.joints]+[0])
    pose=measure.pose(actor,actor.animations[animation],frame)
    rest=pose[0,:,:3].T@(pose-pose[0,:,3,None]*np.array([0,0,0,1]))
    # Remove source scale before solving the limb rotations. Keep member lengths
    # in XD units and add the run-time attachment in root space.
    u,_,vt=np.linalg.svd(rest[:,:,:3])
    rest[:,:,:3]=u@vt
    socket=np.eye(4)[:3].copy()
    socket[:,3]=rest[pelvis,:,3]
    return np.concatenate((rest,socket[None])), parents
