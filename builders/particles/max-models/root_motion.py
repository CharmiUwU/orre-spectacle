"""Recover the four Drum Solo skinning tables from the supplied Sword motion files."""
from check import *

import gmm
from functools import lru_cache

MOTIONS=('root_at','root0_df','root2_df','root_df')
@lru_cache(None)
def rebake(motion):
 # These Maya joint chains use segment scale compensation. Keep the parent's
 # scaling on the vector from the parent joint to the child. The orientation
 # of the next segment only inherits the rotation, since its own width and
 # length are explicitly keyed. Compounding widths by up to 6 on 15 bones
 # produced model-space coordinates larger than 10^11.
 mdl='eg773_0812_root'+('2' if motion=='root2_df' else '')+'_mesh'
 root=Path(gmm.ROM)
 model=gmm.sword.read_model((root/mdl/(mdl+'.gfbmdl')).read_bytes())
 seq=gmm.sword.read_motion((root/'anm'/('eg773_0812_'+motion+'_anm.gfbanm')).read_bytes(),fps_out=60)
 sk=model['skeleton']
 used=[]
 for me in model['meshes']:
  for wt in me['weights']:
   for b,w in sorted(wt,key=lambda x:-x[1])[:4]:
    if b not in used:used.append(b)
 assert len(used)==15
 inv=np.linalg.inv(np.array(gmm.world(sk,[gmm.srt(b['scale'],b['rotation'],b['translation']) for b in sk])))
 old=[];new=[]
 for frame in range(seq['frames']+1):
  accum=[];raw=[]
  for i,b in enumerate(sk):
   tr=seq['bones'].get(b['name'])
   data=list(b['scale'])+list(b['rotation'])+list(b['translation'])
   if tr:
    for j,keys in enumerate(tr['tracks']):
     if keys:data[j]=keys[min(frame,len(keys)-1)][1]
   local=gmm.srt(data[:3],data[3:6],data[6:9])
   par=b['parent_index']
   if par<0 or par>=i:
    accum.append(local);raw.append(local);continue
   full=accum[par]@local
   parent=accum[par][:3,:3]
   full[:3,:3]=(parent/np.maximum(np.linalg.norm(parent,axis=0),1.e-8))@local[:3,:3]
   accum.append(full);raw.append(raw[par]@local)
  old.append([(raw[i]@inv[i])[:3,:4] for i in used])
  new.append([(accum[i]@inv[i])[:3,:4] for i in used])
 old=np.asarray(old,'>f4');new=np.asarray(new,'>f4')
 assert np.max(np.abs(new))<3000 and np.isfinite(new).all()
 return old,new

def recover_roots(d):
 m=get(d,44,'I')[0];nm,mo=get(d,m+8,'II')
 for i,motion in enumerate(MOTIONS):
  md=m+mo+i*80
  assert name(d,md,32).startswith('eg773_0812_root')
  nb,nf,ns,lo=get(d,md+36,'4I')
  a=m+lo+get(d,m+lo+12,'I')[0];b=a+nb*nf*48
  old,new=rebake(motion)
  assert (nf,nb,3,4)==new.shape
  assert np.allclose(np.frombuffer(d,'>f4',new.size,a).reshape(new.shape),old,rtol=1.e-4,atol=.0001),motion
  d[a:b]=new.tobytes()
  print('root',motion,'frames',nf,'max abs transform',np.max(np.abs(old)),'->',np.max(np.abs(new)))
if __name__=='__main__':
 p=Pack();recover_roots(p.d);Path(sys.argv[1]).write_bytes(p.d)
