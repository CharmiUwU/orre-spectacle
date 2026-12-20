"""Bake USUM signature-attack body animation for the installed 3DS battle models.

Use the same named DFS and Maya scale compensation as the PKX importer.
Each output joint is its own HSD object-space matrix, decimetres. SE's
actor path and our renderer already carry the long jumps and lateral travel.
"""
from pathlib import Path
import sys, struct, json
import numpy as np
from battle import rom3ds,gfmodel,gfmotion,MAPPING,asset,selected
# Regular and alternate species bound to an existing signature move. More
# than one row per key is allowed, but each must match an exact parent tree.
bindings=[
 (695,724,0),(696,727,0),(697,730,0),
 (698,785,0),(698,786,0),(698,787,0),(698,788,0),
 (699,802,0),(700,26,1),(723,800,3),(724,791,0),(725,792,0),
 (726,778,0),(727,745,0),(728,784,0),
 (726,778,1),(727,745,1),(727,745,2),(724,800,1),(725,800,2),
 # Optional USUM replacement models. The supplied Pikachu GF rigs for
 # either sex are identical, as are all cap forms except Partner.
 (658,25,0),(702,133,0),(701,143,0),(703,151,0),(719,25,1),(719,25,7)]
alternate={(726,778,1):991,(727,745,1):999,(727,745,2):1001,(724,800,1):1009,(725,800,2):1005}
def order_bones(bones):
    kids={b['name']:[] for b in bones}
    roots=[]
    for b in bones:kids.get(b['parent'],roots).append(b)
    ordered=[];parents=[]
    def walk(b,p):
        index=len(ordered);ordered.append(b);parents.append(p)
        for c in kids[b['name']]:walk(c,index)
    for b in roots:walk(b,-1)
    assert len(roots)==1 and len(ordered)==len(bones)
    return ordered,np.array(parents,dtype='<i4')
def rotations(r,axis):
    # GFMotion stores half-angle axis vectors, otherwise HSD XYZ angles.
    a=np.empty((len(r),3,3))
    if axis:
        half=np.linalg.norm(r,axis=1)
        x,y,z=(r*np.sinc(half[:,None]/np.pi)).T
        w=np.cos(half)
        a[:,0,0]=1-2*(y*y+z*z);a[:,0,1]=2*(x*y-w*z);a[:,0,2]=2*(x*z+w*y)
        a[:,1,0]=2*(x*y+w*z);a[:,1,1]=1-2*(x*x+z*z);a[:,1,2]=2*(y*z-w*x)
        a[:,2,0]=2*(x*z-w*y);a[:,2,1]=2*(y*z+w*x);a[:,2,2]=1-2*(x*x+y*y)
    else:
        cx,cy,cz=np.cos(r).T;sx,sy,sz=np.sin(r).T
        a[:,0,0]=cy*cz;a[:,0,1]=sx*sy*cz-cx*sz;a[:,0,2]=cx*sy*cz+sx*sz
        a[:,1,0]=cy*sz;a[:,1,1]=sx*sy*sz+cx*cz;a[:,1,2]=cx*sy*sz-sx*cz
        a[:,2,0]=-sy;a[:,2,1]=sx*cy;a[:,2,2]=cx*cy
    return a
def sample(bones,parents,motion,n):
    time=np.minimum(np.arange(n,dtype=float),float(motion['frames']))
    scales=[]
    a=np.empty((n,len(bones),3,4),dtype=np.float64)
    for i,b in enumerate(bones):
        name=b['name'];p=int(parents[i])
        t=b['translation'];s=b['scale'];r=b['rotation']
        m=motion['bones'].get(name) if p>=0 else None
        tr=m['tracks'] if m else [None]*9
        axis=m and m['is_axis_angle'] and any(tr[3:6])
        def vector(start,base):
            return np.stack([gfmotion.evaluate_timeline(tr[start+j],time,base[j]) for j in range(3)],axis=1)
        scale=vector(0,s)
        scales.append(scale)
        rot=rotations(vector(3,(0.,0.,0.) if axis else r),axis)
        local=rot*scale[:,None,:]
        shift=vector(6,t)*.1
        if name in ('Origin','Waist') or p<0:shift[:]=np.array(t)*.1
        if p>=0:
            if b.get('flags',0)&1:
                local/=np.where(np.abs(scales[p])>1.e-4,scales[p],1.)[:,:,None]
            a[:,i,:,:3]=a[:,p,:,:3]@local
            a[:,i,:,3]=a[:,p,:,3]+(a[:,p,:,:3]@shift[:,:,None])[:,:,0]
        else:
            a[:,i,:,:3]=local
            a[:,i,:,3]=shift
    assert np.isfinite(a).all() and np.abs(a).max()<10000
    return a.astype('<f4')
def bake(rom,z,dex,form):
    entry=rom.read_pokemon_slot(dex,form)
    g=gfmodel.read_gfmodel(entry['model_pc'][0])
    b,par=order_bones(g['skeleton'])
    names={q['name'] for q in b}
    script=alternate.get((z,dex,form), MAPPING[z])
    frames,seq=selected(script)
    clips=[(r.first,r.i(1)) for r in seq if r.command==15 and r.i(0)==0]
    if z==698:clips=[(r.first,r.i(1+dex-785)) for r in seq if r.command==16 and r.i(0)==0]
    assert clips and clips[0][0]==0
    end=min([r.first for r in seq if r.command==14 and r.i(0)==0 and r.first>clips[-1][0]]+[frames])
    pose=np.empty((end,len(b),3,4),dtype='<f4')
    report=[]
    for i,(first,clip) in enumerate(clips):
        motion=gfmotion.read_gfmotion(asset(clip))
        stop=clips[i+1][0] if i+1<len(clips) else end
        matched=names.intersection(motion['bones'])
        assert len(matched)>=.65*len(motion['bones']), (z,dex,clip,sorted(set(motion['bones'])-names))
        pose[first:stop]=sample(b,par,motion,stop-first)
        report.append(dict(clip=clip,start=first,end=stop-1,motion_frames=motion['frames'],
             joints_used=len(matched),unmapped=sorted(set(motion['bones'])-names)))
    print(z,dex,form,b[0]['name'],len(b),end,'bones',max(len(c['unmapped']) for c in report),'unmapped',flush=True)
    return (z,dex,par,pose,2 if z==726 and form else 0),dict(zmove=z,national=dex,form=form,name=b[0]['name'],script=script,
                        joints=len(b),frames=end,clips=report)
def write(path,rows):
    buf=bytearray(32+32*len(rows))
    for i,(z,dex,par,pose,flags) in enumerate(rows):
        assert len(par)<=256 and pose.shape[1:]==(len(par),3,4)
        p=len(buf);buf+=par.astype('<i4').tobytes()
        q=len(buf);buf+=pose.astype('<f4').tobytes()
        struct.pack_into('<8I',buf,32+32*i,z,len(par),len(pose),p,q,dex,flags,0)
    struct.pack_into('<4s7I',buf,0,b'ZBP1',1,len(rows),32,len(buf),0,0,0)
    path.write_bytes(buf)
def read(path):
    b=Path(path).read_bytes()
    magic,v,n,t,size,*_=struct.unpack_from('<4s7I',b)
    assert (magic,v,t,size)==(b'ZBP1',1,32,len(b))
    rows=[]
    for i in range(n):
        z,joints,frames,p,q,dex,flags,_=struct.unpack_from('<8I',b,t+32*i)
        par=np.frombuffer(b,dtype='<i4',count=joints,offset=p)
        pose=np.frombuffer(b,dtype='<f4',count=12*joints*frames,offset=q).reshape(frames,joints,3,4)
        assert 0<joints<=256 and 0<frames<=1800 and np.isfinite(pose).all() and np.abs(pose).max()<1.e4
        assert par[0]==-1 and all(0<=x<i for i,x in enumerate(par[1:],1))
        rows.append((z,dex,par,pose,flags))
    return rows
