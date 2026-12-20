from pathlib import Path
import struct,sys,json
import numpy as np
from fb import T
import sword,gfpak,bntx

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

def model(mid):
 p=gfpak.GFPak(str(ROM/(mid+'.gfpak')))
 read=lambda f:p.read('bin/pokemon/%s/%s'%(mid,f))
 m=sword.read_model(read('mdl/%s.gfbmdl'%mid))
 motion=lambda n:read('anm/%s_%s.gfbanm'%(mid,n))
 return m,motion

def layout(nat,folder='gigantamax'):
 b=(MODELS/'forms-b'/str(nat)/('forms/'+folder+'/model.pkx')).read_bytes()
 def u(p):return struct.unpack_from('>I',b,p)[0]
 top=0x60+u(0x44)+4*u(0x48)
 p=top
 for _ in range(4):p=0x60+u(p)
 names=[];parents=[];trs=[];flags=[]
 def walk(p,parent):
  while p!=0x60:
   i=len(names)
   q=u(p)+0x60
   name=b[q:b.find(b'\0',q)].decode()
   names.append(name);parents.append(parent);flags.append(u(p+4))
   trs.append(struct.unpack_from('>9f',b,p+20))
   walk(0x60+u(p+8),i)
   p=0x60+u(p+12)
 walk(p,-1)
 return names,parents,np.array(trs),flags

def quatrot(q):
 x,y,z,w=(q/np.linalg.norm(q,axis=1,keepdims=True)).T
 return np.stack([1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)],-1).reshape(-1,3,3)

def raw(data):
 obj=T.root(data)
 info=obj.table(0)
 frames=info.sc(1,'I')
 assert (info.sc(2,'I') or 30)==60
 vec=lambda b,o:struct.unpack_from('<3f',b,o)
 quat=lambda b,o:sword.quat(*struct.unpack_from('<3H',b,o))
 out={}
 for node in obj.table(1).vtables(0):
  tracks=[sword._track(node.table(k+1) if node.has(k+1) else None,node.sc(k,'B'),frames,unpack,size) for k,unpack,size in [(1,vec,12),(3,quat,6),(5,vec,12)]]
  out[node.str(0)]=tracks
 return frames,out

def bake(names,parents,trs,flags,data,compensate=False):
 n,tracks=raw(data)
 world=np.tile(np.eye(4),(n,len(names),1,1))
 scales=[]
 for i,(name,p,srt) in enumerate(zip(names,parents,trs)):
  s,r,t=tracks.get(name,(None,None,None))
  scale=np.array(s) if s else srt[3:6]
  rot=quatrot(np.array(r)) if r else xyz(srt[None,:3])
  scales.append(np.broadcast_to(scale,(n,3)))
  trans=np.array(t)*.1 if t else srt[6:9]
  world[:,i,:3,:3]=rot*scale[...,None,:]
  world[:,i,:3,3]=trans
  if p>=0 and compensate:
   world[:,i,:3,:3]/=np.where(np.abs(scales[p])>.0001,scales[p],1.)[:,:,None]
  if p>=0:world[:,i]=world[:,p]@world[:,i]
 return world[:,:,:3].copy()


import hashlib
records={815:('fireball',0,150),3:('vinelash',0,302),9:('cannonade',0,302),812:('drumsolo',0,180),818:('hydrosnipe',16,208),849:('stunshock',0,205)}
def sample(source,t):
 """Linear translation and shortest-path orientation interpolation between source frames."""
 t=np.clip(t,0,len(source)-1);i=t.astype(int);v=t-i
 a=source[i];b=source[np.minimum(i+1,len(source)-1)]
 out=a+(b-a)*v[:,None,None,None]
 # Preserve the scale of each rotated basis vector at fractional frames.
 def mag(x):return np.linalg.norm(x[:,:,:,:3],axis=2,keepdims=True)
 m=mag(a)*(1-v[:,None,None,None])+mag(b)*v[:,None,None,None]
 out[:,:,:,:3]*=m/np.maximum(mag(out),1e-8)
 return out
def take(nat,rec):
 key,start,end=records[nat]
 names,parents,trs,flags=layout(nat)
 m,read=model(rec['sword_model'])
 assert len(m['skeleton'])==len(names)
 for b in m['skeleton']:
  i=names.index(b['name']);p=parents[i]
  assert (not b['parent'] or b['parent']==names[p])
  assert np.max(abs(np.array(b['translation'])*.1-trs[i,6:9]))<.001
 # Each channel scales its own bone segment. Without cancelling its
 # parent's scale, the trailing vine joints grew more than a hundredfold.
 clips=[bake(names,parents,trs,flags,read(f'ba50_wideuse0{j}'),compensate=True) for j in (1,2,3) if read(f'ba50_wideuse0{j}')]
 t=np.arange(start,end)
 if nat==815:
  # Clip 01 is a somersault. The original 36-frame action occupies
  # 74 BSEQ ticks. Clip 02 is its loop. Clip 03 makes contact at 119.
  a=sample(clips[0],np.maximum(np.arange(77)-3,0)*36./73)
  b=sample(clips[1],np.arange(26)%24)
  c=sample(clips[2],np.arange(end-103))
  result=np.concatenate([a,b,c])
  # All 3 visibility tracks explicitly disable the skins on the standing
  # ball. They exclusively use 3..44, with no character vertices. Collapse
  # these bones into the torso for this pass only; the FX draw owns the ball.
  hidden={3+i for i in range(42)}
  for mesh in m['meshes']:
   weights={j for group in mesh['weights'] for j,w in group if w>.0001}
   assert (weights<=hidden if mesh['bone'] in (174,175,177) else weights.isdisjoint(hidden))
  result[:,3:45,:,:3]=np.eye(3)*.0001
  result[:,3:45,:,3]=result[:,45:46,:,3]
  # The lowest point of the opening crouch is just below ground. Raise
  # the trainer-independent actor for the airborne part of the rotation.
  result[:,:,1,3]+=(.42+3.8*np.sin(np.pi*np.clip((t-13)/47.,0,1))**2)[:,None]
  result[:,:,:,:]*=1.7
 elif nat==9:
  result=np.concatenate([sample(clips[0],np.interp(t[:186],[0,40,56,112,185],[0,40,40,68,68])),sample(clips[1],t[186:]-186)])
 elif nat==812:
  result=sample(clips[0],np.interp(t,[0,36,46,64,154,180],[0,36,41,45.5,113,126]))
 elif nat==849:
  result=sample(clips[0],np.interp(t,[0,2,4,205],[0,2,30,130.5]))
 elif nat==3:
  result=sample(clips[0],np.interp(t,[0,31,118,125,143,148,163,302],[0,62,149,152.5,156.1,158.6,161.6,300.6]))
 else:
  result=sample(clips[0],t-start)
 assert len(result)==end-start and np.isfinite(result).all()
 print(key,len(names),len(result),[len(c) for c in clips],np.round(np.max(abs(result[:,:,:,3]),axis=(0,1)),1),flush=True)
 return names,parents,result,[len(c) for c in clips]
def main():
 forms=FORMS
 index=[]
 tmp=D/'wideuse.tmp'
 with tmp.open('wb') as f:
  f.write(struct.pack('<4s3I',b'WIDE',1,len(records),0))
  for nat,(key,start,end) in records.items():
   names,p,m,counts=take(nat,forms[nat])
   name='gmax-'+key
   f.write(struct.pack('<24s4I',name.encode(),nat,start,end,len(names)))
   f.write(np.asarray(p,'<i4').tobytes())
   f.write(m.astype('<f4').tobytes())
   index.append(dict(key=name,national=nat,frames=[start,end-1],tracks=counts,joints=len(names)))
 path=D/'wideuse-2.bin'
 tmp.replace(path)

 print(hashlib.sha256(path.read_bytes()).hexdigest())

def source_prop(nat,mid,suffix):
 names,p,srt,_=layout(nat)
 m,_=model(mid)
 mesh,=[g for g in m['meshes'] if m['skeleton'][g['bone']]['name'].endswith(suffix)]
 assert max(len(w) for w in mesh['weights'])<=4
 bind=np.tile(np.eye(4),(len(p),1,1))
 bind[:,:3,:3]=xyz(srt[:,:3])*srt[:,None,3:6]
 bind[:,:3,3]=srt[:,6:9]
 for i,j in enumerate(p):
  if j>=0:bind[i]=bind[j]@bind[i]
 v=np.array(mesh['positions'])*.1
 c=np.ones((len(v),4)); c[:,:3]=v
 mat=m['materials'][mesh['material']]
 name=mat['maps']['Col0Tex']
 pk=gfpak.GFPak(str(ROM/(mid+'.gfpak')))
 src=pk.read(f'bin/pokemon/{mid}/mdl/{name}.bntx')
 w,h,rgba=bntx.decode(bntx.textures(src)[0],1024)
 tex=np.frombuffer(rgba,dtype=np.uint8).reshape(h,w,4)
 uv=np.array(mesh['uv0'])
 uv[:,0]=1.-np.abs(1.-((uv[:,0]*mat['values']['ColorUVScaleU'])%2.))
 uv[:,1]=uv[:,1]%1.
 u,t=np.clip(np.rint(uv*[w-1,h-1]).astype(int),0,[w-1,h-1]).T
 print(nat,mesh['name'],len(v),len(mesh['triangles']),np.mean(tex[t,u,:3],0).round(1),np.mean(tex[h-1-t,u,:3],0).round(1))
 colour=tex[t,u,:3].astype(float)
 # Give curved surfaces depth before the world-space accent pass.
 if nat==3:
  normal=np.array(mesh['normals'])
  colour*=np.clip(.89+.20*normal[:,1:2]+.09*normal[:,2:3],.65,1.15)
 inv=np.linalg.inv(bind)
 joints=np.zeros((len(c),4),np.int32)
 point=np.zeros((len(c),4,4))
 for i,ws in enumerate(mesh['weights']):
  for j,(k,wgt) in enumerate(ws):
   n=names.index(m['skeleton'][k]['name'])
   joints[i,j]=n
   point[i,j]=(inv[n]@c[i])*wgt/sum(w for _,w in ws)
 assert np.max(abs((bind[joints]@point[:,:,:,None])[:,:,:,0].sum(1)-c))<1.e-5
 return np.clip(colour,0,255).astype('uint8'),joints,point,np.array(mesh['triangles'])
def emit(out,nat,mid,suffix):
 colour,joints,point,tris=source_prop(nat,mid,suffix)
 out.write(f'static const XdpVertex xdp_v{nat}[]={{\n')
 for c,js,qs in zip(colour,joints,point):
  out.write('{0x%02x%02x%02xu,{'%tuple(c)+','.join(map(str,js))+'},{')
  out.write(','.join('{'+','.join(('%.7f'%x)+'f' if x else '0' for x in q)+'}' for q in qs))
  out.write('}},\n')
 out.write('};\n')
 out.write(f'static const u16 xdp_t{nat}[]={{\n')
 for i in range(0,len(tris),12):out.write(','.join(map(str,tris[i:i+12].ravel()))+',\n')
 out.write('};\n')

def generate(rom,models,dest,generated,targets):
 global ROM,MODELS,D,FORMS
 ROM=rom/'bin/archive/pokemon'
 MODELS=models
 D=dest
 FORMS={x['national']:{'sword_model':x['model']} for x in targets}
 main()
 generated.mkdir(parents=True,exist_ok=True)
 with (generated/'xd_prop_data.inc').open('w') as out:
  out.write('/* Owner’s local Sword meshes. Generated by kick/props.py */\n')
  for nat,suffix in [(3,'BodyDSkin'),(849,'GuitarSkin')]:emit(out,nat,FORMS[nat]['sword_model'],suffix)
