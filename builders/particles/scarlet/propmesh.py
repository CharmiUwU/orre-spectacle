import os
"""Build the two visible Scarlet prop rigs for DMMD, using the supplied game archives."""
import hashlib, sys, struct, json, math, importlib.util
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import numpy as np
from props import Archive, trinity
s=importlib.util.spec_from_file_location('gxpack',Path(os.environ['ORRE_SCRIPTS'])/'textures.py')
gxpack=importlib.util.module_from_spec(s)
s.loader.exec_module(gxpack)

def aligned(n,base=32):
    return (n+base-1)//base*base

def body_matrices(bones, motion, frame):
    worlds=[]; scales=[]
    for bone in bones:
        x=[*bone['scale'],*bone['rotation'],*bone['translation']]
        if motion:
            for j,t in enumerate(motion['bones'].get(bone['name'],{}).get('tracks',[])):
                if t:x[j]=t[min(frame,len(t)-1)][1]
        sx,sy,sz=[math.sin(a) for a in x[3:6]]
        cx,cy,cz=[math.cos(a) for a in x[3:6]]
        R=np.array([[cy*cz, cz*sx*sy-cx*sz, cx*cz*sy+sx*sz],
                    [cy*sz, cx*cz+sx*sy*sz, -cz*sx+cx*sy*sz],
                    [-sy, cy*sx, cx*cy]])
        W=np.eye(4); W[:3,:3]=R @ np.diag(x[:3]); W[:3,3]=x[6:9]
        parent=bone['parent_index']
        if 0<=parent<len(worlds):
            if bone['flags'] & 1:
                W[:3,:3]=np.diag(1./np.maximum(1e-7,scales[parent])) @ W[:3,:3]
            W=worlds[parent] @ W
        scales.append(np.asarray(x[:3]))
        worlds.append(W)
    return np.stack(worlds)

def render_prop(k,name):
    folder='effect/battle_ew/ew%04d/%s/'%(k,name)
    fs=Archive()
    mdl=trinity.load(fs,folder,name,512)
    data=fs.read(folder+name+'.tranm')
    motion=trinity.read_motion(data, fps_out=60,unit=100.) if data else None
    nf=1+motion['frames'] if motion else 1
    used=sorted({i for me in mdl['meshes'] for w in me['weights'] for i,v in w if v>0})
    assert 1<=len(used)<=64
    nb=len(used); sk=mdl['skeleton']
    inv=np.linalg.inv(body_matrices(sk,None,0)[used])
    anim=np.stack([(body_matrices(sk,motion,f)[used] @ inv)[:,:3,:] for f in range(nf)])
    assert np.isfinite(anim).all()
    skin=bytearray(); pos=[]; nrm=[]; uv=[]; indices=[]
    assert len(mdl['material_textures'])==1
    material,texid=next(iter(mdl['material_textures'].items()))
    for me in mdl['meshes']:
        assert me['material']==material
        n=len(pos)
        pos.extend(me['positions']); nrm.extend(me['normals']); uv.extend(me['uv0'])
        indices.extend(n+i for triangle in me['triangles'] for i in triangle)
        for weights in me['weights']:
            ww=[(used.index(i),v) for i,v in weights if v>0]; ww+=[(0,0.)]*(4-len(ww))
            assert len(ww)==4
            vals=[round(v*255/sum(r for i,r in ww)) for i,v in ww]
            vals[vals.index(max(vals))]+=255-sum(vals)
            skin.extend(bytes([i for i,v in ww]+vals))
    nv=len(pos); assert nv==len(nrm)==len(uv) and len(skin)==nv*8 and max(indices)<nv
    gx=bytearray(np.asarray(uv,'>f4').tobytes())
    gx.extend(bytes(aligned(len(gx))-len(gx)))
    dl=len(gx)
    assert len(indices)<=65535
    gx.extend(struct.pack('>BH',0x97,len(indices)))
    gx.extend(np.repeat(np.asarray(indices,'>u2'),4).astype('>u2').tobytes())
    gx.extend(bytes(aligned(len(gx))-len(gx)))
    tx=len(gx)
    t=mdl['texture_data'][texid]; w=t['width']; h=t['height']
    raw=np.frombuffer(t['rgba'],np.uint8).reshape(h,w,4)
    cmpr=gxpack.encode_cmpr(raw[::-1].tobytes(),w,h)
    gx.extend(cmpr)
    assert len(gx)%32==0
    low=bytearray(0x30)
    def add(block):
        at=len(low); low.extend(block);return at
    p=add(np.asarray(pos,'>f4').tobytes())
    n=add(np.asarray(nrm,'>f4').tobytes())
    u=add(skin)
    low.extend(bytes(aligned(len(low),16)-len(low)))
    a=add(anim.astype('>f4').tobytes())
    att=add(np.eye(4)[:3,:].astype('>f4').tobytes()*nf)
    subs=add(struct.pack('>4I',dl,tx-dl,0,1))
    ramp=bytes(round(255*min(1,max(0,(j/63.-0.29)/0.34))) for j in range(64))
    mat=add(struct.pack('>3f3f3fff3ffi',1.,1.,1.,.50,.49,.55,.24,.21,.30,3.,.35,.08,.07,.10,1.,0)+ramp)
    tex=add(struct.pack('>IHHBBBB',tx,w,h,14,1,1,0)+bytes(52))
    struct.pack_into('>12I',low,0,p,n,u,a,att,subs,mat,tex,1,1,0,0)
    out=Path(f'deliver/keys/move-{k}')
    out.mkdir(parents=True,exist_ok=True)
    (out/(name+'.low')).write_bytes(low)
    (out/(name+'.gx')).write_bytes(gx)
    report=dict(name=name,nv=nv,nb=nb,nf=nf,nsub=1,flags=0,attach=0xffffffff,
                dyn=aligned(nv*20),low=name+'.low',gx=name+'.gx')
    (out/'model.json').write_text(json.dumps(report,indent=1))
    src=dict(files=fs.files,name=name,verts=nv,bones=nb,frames=nf,triangles=len(indices)//3,
             bounds=np.stack([np.min(pos,axis=0),np.max(pos,axis=0)]).tolist(),
             sha256={ext:hashlib.sha256((out/(name+ext)).read_bytes()).hexdigest() for ext in ('.low','.gx')})
    (out/'model-source.json').write_text(json.dumps(src,indent=1))
    print(report,src['bounds'])

if __name__=='__main__':
    for k,name in [(904,'ew0904_weapon01'),(919,'ew0919_chain')]:
        render_prop(k,name)
