"""Resolve source model-to-model and model-to-emitter attachments in centimetres."""
from functools import lru_cache
import numpy as np
from common import *
from zcamera import point,vec
from zsource import xyz,axis,mv

@lru_cache(64)
def rig(model):
 d=asset(model)
 gf=gfmodel.read_gfmodel(d[megafx.model_pack(d)[0][0][1]:])
 return {b['name']:b for b in gf['skeleton']}

@lru_cache(48)
def movement(motion):
 return gfmotion.read_gfmotion(asset(motion)) if motion else {}

def local(m,ts,locator,off):
 bones=rig(m['entry'])
 mo=movement(m['motion'])
 frames=mo.get('frames',0)
 time=np.maximum(ts-m['motion_at'],0.)
 time=np.remainder(time,frames) if frames and m['loop'] else np.minimum(time,frames)
 value=np.tile(off,(len(ts),1))
 if locator=='-1':return value
 assert locator in bones,(m['entry'],locator)
 while locator in bones:
  b=bones[locator]
  mb=mo.get('bones',{}).get(locator,{})
  flag=mb.get('is_axis_angle') and any(mb['tracks'][3:6])
  base=tuple(b['scale'])+((0.,0.,0.) if flag else tuple(b['rotation']))+tuple(b['translation'])
  pose=np.array([gfmotion.evaluate_timeline(ch,time,x) for ch,x in zip(mb.get('tracks',[[]]*9),base)]).T
  value=mv((axis if flag else xyz)(pose[:,3:6]),pose[:,:3]*value)+pose[:,6:9]
  locator=b['parent']
 return value

def key_at(model,kind,ts,base):
 val=np.tile(np.asarray(base,dtype=float),(len(ts),1))
 for s,e,k,_,__,v in model['keys']:
  if k!=kind:continue
  t=np.clip((ts-s)/float(e-s),0.,1.) if e>s else (ts>=s).astype(float)
  val+=(np.asarray(v[:3])-val)*t[:,None]
 return val

def resolve(seq,k,models,end):
 q=seq[k]
 if q.i(0)<0:return
 name=q.params[4:36].split(b'\0')[0].decode('ascii')
 end=min([p.first-1 for p in seq[k+1:] if p.command==q.command]+[end])
 for m in models:
  if m['group']!=q.i(0):continue
  lo=max(q.first,m['first']);hi=min(m['last'],end)
  if lo>hi:continue
  times=np.arange(lo,hi+1,dtype=float)
  v=local(m,times,name,vec(q,12))
  scales=key_at(m,megafx.KEY_SCALE,times,[1.,1.,1.])
  turns=key_at(m,megafx.KEY_TURN,times,[0.,0.,0.])
  offsets=key_at(m,megafx.KEY_PLACE,times,m['offset'])
  value=mv(xyz(np.deg2rad(turns)),scales*v)+offsets
  # Very distant field locators in full-bleed sky shots are allowed to leave
  # the frame. Keep coordinates within XD's safely projectable world.
  value*=np.minimum(1.,1250./np.maximum(.0001,np.linalg.norm(value,axis=1)))[:,None]
  assert np.isfinite(value).all()
  yield m['node'],lo,value

def simplify(data,tol=.2):
 """Pick the fewest linear-looking segments to within a fraction of a cm."""
 stack=[(0,len(data)-1)]
 keep={0,len(data)-1}
 while stack:
  a,b=stack.pop()
  if b-a<=1:continue
  lerped=np.linspace(data[a],data[b],b-a+1)
  err=np.linalg.norm(data[a:b+1]-lerped,axis=1)
  j=int(np.argmax(err))
  if err[j]<=tol:continue
  k=j+a
  keep.add(k);stack.extend([(a,k),(k,b)])
 return sorted(keep)

def attach_models(models):
 # 0x50 binds the visible mesh to a named animated joint of another model.
 for m in models:
  seq=m['sequence']
  for j,q in enumerate(seq):
   if q.command!=0x50:continue
   for n,first,values in resolve(seq,j,models,m['last']):
    if first<=m['first']:
     m['node']=n
    values=values+point(n)-point(m['node'])
    last=first
    for f in simplify(values):
     m['keys'].append((last,first+f,megafx.KEY_PLACE,0,None,(*values[f],0.)))
     last=first+f
  m['keys'].sort(key=lambda x:x[0])
