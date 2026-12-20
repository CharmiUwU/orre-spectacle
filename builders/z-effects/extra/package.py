"""Assemble MGFX scene chunks and the 60Hz index and choreography in ZFX1."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import *
from zcamera import timeline,vec,point,node
from scene import scene_events
import zmotion, locators, exposure
from timing import actions,meta
import argparse
import numpy as np
from megafx import EV_PSET,EV_PPLACE,EV_PSCALE,EV_PTURN,EV_PSTOP,KEY_SCALE,KEY_TURN,KEY_COLOUR,KEY_PLACE
def related(recs,k):
 r=recs[k]; stop=(0x32,0x34) if r.command==0x32 else (0x45,0x47)
 for q in recs[k+1:]:
  if (q.group&65535)!=(r.group&65535):continue
  if q.first>r.last:break
  if q.command in stop:break
  yield q
def clampvec(v,radius):
 import math
 ratio=min(1,radius/max(.001,math.sqrt(sum(x*x for x in v))))
 return tuple(x*ratio for x in v)
def model_instances(i,recs,parts):
 out=[]
 for k,r in enumerate(recs):
  if r.command!=0x45:continue
  model=r.i(0);kind=r.i(2)
  if kind in (6,11) or model==6047 or (model in (6860,6861,6477) and r.first==r.last):continue
  seq=list(related(recs,k))
  motions=[(q.first,q.i(0)) for q in seq if q.command==0x58] or [(r.first,None)]
  nd,off=7,(0.,0.,0. if i>=966 else 200.)
  anchor=False;keys=[]
  for q in seq:
   c=q.command; s,e=q.first,q.last
   if c in (0x4b,0x4c):
    keys.append((s,e,KEY_SCALE if c==0x4b else KEY_TURN,0,None,(*vec(q,0),0.)))
   elif c==0x56:
    keys.append((s,e,KEY_COLOUR,q.i(8),q.name(),tuple(q.f(j) for j in range(9,13))))
   elif c in (0x48,0x49,0x51,0x52):
    if c==0x52:
     if not q.i(0):continue
     n,v=4,vec(q,13)
    elif c==0x51:
     if not q.i(0):continue
     n,v=node(q.i(1),q.i(2)),vec(q,3)
    elif c==0x49:
     n,v=node(q.i(0),q.i(1)),vec(q,2)
    else:n,v=7,vec(q,0)+[0,0,0 if i>=966 else 200]
    if not anchor and s==r.first and e==s:
     nd,off=n,tuple(v);anchor=True
    else:
     dest=v+point(n)-point(nd)
     keys.append((s,e,KEY_PLACE,0,None,(*clampvec(dest,850),0.)))
  # Preserve cuts between motions on a shared model. A zero-length c45 in
  # script marks a persistent entry, usually UI art. Do not draw UI in 3D.
  for j,(mf,mo) in enumerate(motions):
   first=mf if j else r.first
   last=motions[j+1][0]-1 if j+1<len(motions) else r.last
   if first>last:continue
   assert (model,mo) in parts,(i,model,mo)
   index,bp=parts[model,mo]
   instance_keys=list(keys)
   # Keep detached props in the original actor frame when the actor
   # subsequently moves. Projectile and hand locators share that frame.
   if i in (621,537,464,593):
    nd={0:7,1:9,2:8,3:10}.get(nd,nd)
   if i==621 and model==5464:
    # Center the dark background on the field, behind the impact path.
    nd,off=8,(-200.,-70.,350.)
   if model in (5479,5130):
    # The outstretched fist and hand should fit a native 4:3 impact view.
    factor=.58 if model==5479 else .74
    instance_keys=[(s,e,d,k,m,tuple(y*factor for y in v) if d==KEY_SCALE else v) for s,e,d,k,m,v in instance_keys]
   out.append(dict(group=r.group&65535,idx=index,entry=model,motion=mo,first=first,last=last,motion_at=mf,
      node=nd,offset=off,kind=kind,turned=r.i(3)==4,loop=bp['loop'],keys=instance_keys,bp=bp,sequence=seq))
 # Rototiller creates a field of GFModel instances using 85 and 88.
 # Stagger soil clods across the same 30-frame sweep as its dust sets.
 for r in recs:
  if r.command!=0x85:continue
  model,mo=r.i(0),r.i(1);index,bp=parts[model,mo]
  for row in range(6):
   for col in range(4):
    first=r.first+5*row+(col%2)
    off=((col-1.5)*97.+(row%2)*23.,-4.,-82.+row*112.)
    sz=2.4+.28*((row*5+col*7)%6)
    ks=[(first,first,KEY_SCALE,0,None,(sz,sz*.7,sz,0.)),(first,first,KEY_TURN,0,None,(0.,float((col+4*row)*137%360),0.,0.))]
    out.append(dict(group=r.group&65535,idx=index,entry=model,motion=mo,first=first,last=min(r.last,first+49),motion_at=first,node=7,offset=off,kind=1,turned=False,loop=False,keys=ks,bp=bp,sequence=[]))
 locators.attach_models(out)
 return out
def particle_events(i,recs,ptcs,models):
 events=[];run=0
 for k,r in enumerate(recs):
  if r.command!=0x32:continue
  nd=0;mode=r.i(3);res=r.i(0)
  assert res in ptcs
  keys=[];placed=False
  seq=list(related(recs,k))
  for j,q in enumerate(seq):
   c=q.command;s,e=q.first,q.last
   if c in (0x35,0x36,0x3d,0x3e,0x3f):
    if c==0x35:n,v=7,vec(q,0)+([0,0,0] if mode==1 or i>=966 else [0,0,200])
    elif c==0x36:n,v=node(q.i(0),q.i(1)),vec(q,2)
    elif c==0x3f:
     if not q.i(0):continue
     n=6 if q.params[8:40].split(b"\0")[0] in (b"Bngl",b"LHand",b"Ref:EndLHand") else 4;v=vec(q,12)
    elif c==0x3e:
     if not q.i(0):continue
     n,v=node(q.i(1),q.i(2)),vec(q,3)
    else:
     for n,first,values in locators.resolve(seq,j,models,r.last):
      if not placed:nd=n
      placed=True
      delta=point(n)-point(nd)
      previous=None
      for f,val in enumerate(values):
       if previous is not None and sum((val-previous)**2)<.04:continue
       keys.append((first+f,first+f,EV_PPLACE,tuple(val+delta)))
       previous=val
     continue
    if i==563 and c==0x36:v=v*[.71,1.,.4]+[0.,0.,80.]
    if i==449 and c==0x36 and q.i(0)==0 and v[1]>100:v[1]*=.59
    if i==507 and res==2919:
     if c==0x36:n,v=8,np.array([0.,52.,0.])
     elif c==0x35:n,v=8,v*[1.,.81,1.]+[0.,52.,0.]

    if not placed:nd=n
    placed=True
    # The stock MGFX particle player samples position as a sequence of steps.
    dest=clampvec(v+point(n)-point(nd),1000)
    if e>s:
     begin=next((a[-1] for a in reversed(keys) if a[2]==EV_PPLACE),(0.,0.,0.))
     for f in range(s,e+1):
      weight=(f-s)/(e-s)
      v0=np.array(begin)+(np.array(dest)-begin)*weight
      arc=next((g for g in seq if g.command==0x43 and g.first<=s<=g.last),None)
      if arc is not None:v0+=vec(arc,0)*4*weight*(1-weight)*.65
      keys.append((f,f,EV_PPLACE,tuple(v0)))
    else:keys.append((s,e,EV_PPLACE,dest))
   elif c==0x39:
    scale={563:.57,665:.75,621:.81,465:.84,358:.82}.get(i,1.)
    keys.append((s,e,EV_PSCALE,tuple(vec(q,0)*scale)))
   elif c==0x3a:keys.append((s,e,EV_PTURN,tuple(vec(q,0))))
   elif c==0x33:keys.append((s,s,EV_PSTOP,()))
  if not placed and mode!=1:
   nd=2 if r.first>0.60*recs[-1].last else 0
  events.append((r.first,r.last,EV_PSET,run,mode,nd,0,(ptcs[res],)))
  events.extend((s,e,ev,run,0,0,0,v) for s,e,ev,v in keys)
  run+=1
 # 86 spawns a sampled group rather than a direct effect. Preserve
 # each actual SPBD, its cue, spread, scale and authoring lifetime.
 for k,r in enumerate(recs):
  if r.command!=0x86:continue
  res=r.i(0);seq=[q for q in recs[k+1:] if q.group==r.group and r.first<=q.first<=r.last]
  at=next((q for q in seq if q.command==0x88),None)
  nd=node(at.i(0),at.i(1)) if at else 3
  radius=vec(r,11)
  base=vec(at,2) if at else np.zeros(3)
  spread=next((q for q in seq if q.command==0x90),None)
  count=min(10,max(1,r.i(3)))
  for p in range(count):
   f=r.first+(p*min(12,r.last-r.first)//count)
   u=(p+.5)/count;angle=np.pi*2*u
   v=base+radius*[np.cos(angle),.45*np.sin(2*angle),np.sin(angle)]
   factor=(vec(spread,0)*(1.-u)+vec(spread,3)*u) if spread else np.ones(3)
   if res in (2842,2844):v=base+np.array([np.cos(angle),.45,np.sin(angle)])*43.
   if res==2504:v[0]+=22.*np.cos(angle)
   events.extend([(f,r.last,EV_PSET,run,0,nd,0,(ptcs[res],)),(f,f,EV_PPLACE,run,0,0,0,tuple(v)),
                  (f,f,EV_PSCALE,run,0,0,0,tuple(factor)),(f,f,EV_PTURN,run,0,0,0,(0.,0.,u*160.-80.))])
   run+=1
 assert run<48
 return events
def mgfx(i):
 t,recs=selected(i)
 d=W/'models'/('%04d'%i)
 assets=json.loads((d/'parts.json').read_text())
 parts={(o['model'],o['motion']):(k,o) for k,o in enumerate(assets['parts'])}
 ptc,ptcs=megafx.read_ptc(str(W/'particles'/('%04d.bin'%i)))
 ptc,exposure_stats=exposure.adapt(ptc,i)
 models=model_instances(i,recs,parts)
 events=scene_events(i,recs)+particle_events(i,recs,ptcs,models)
 b=bytearray(0x60);tl=len(b);b+=bytes(24);io=len(b);b+=bytes(32*len(models))
 for k,m in enumerate(models):
  ko=len(b)
  for start,end,kind,konst,mat,v in sorted(m['keys'],key=lambda q:q[0]):
   mi=m['bp']['mats'].index(mat) if mat in m['bp']['mats'] else 65535
   b+=struct.pack('>HHBBH4f',2*start,2*end,kind,konst&255,mi,*v)
  struct.pack_into('>4H4B3fIHH',b,io+32*k,m['idx'],2*m['first'],2*m['last']+1,2*m['motion_at'] if m['motion'] else 65535,
                   m['node'],int(m['turned']),m['kind'],int(m['loop']),*m['offset'],ko,len(m['keys']),0)
 eo=len(b)
 for start,end,kind,a,p,c,f,v in sorted(events,key=lambda q:q[0]):
  b+=struct.pack('>HH5B3x9f',2*start,2*end,kind,a,p,c,f,*(list(v)+[0.]*9)[:9])
 struct.pack_into('>HHIIHHHHf',b,tl,len(models),len(events),io,eo,t*2,65535,65535,0,0.)
 struct.pack_into('>6HI',b,0x40,0,len(parts),65535,t*2,0,0,tl)
 megafx.align(b)
 po=len(b);b+=bytes(4*len(parts));megafx.align(b)
 to=len(b);b+=bytes(16*len(assets['textures']));megafx.align(b)
 for k,bp in enumerate(assets['parts']):
  struct.pack_into('>I',b,po+4*k,len(b));b+=(d/bp['file']).read_bytes();megafx.align(b)
 for k,tex in enumerate(assets['textures']):
  struct.pack_into('>HHIBBHI',b,to+16*k,tex['width'],tex['height'],6,tex['ws'],tex['wt'],0,len(b))
  b+=(d/tex['file']).read_bytes();megafx.align(b)
 pts=len(b);b+=ptc;megafx.align(b)
 struct.pack_into('>4s15I',b,0,b'MGFX',5,len(parts),po,len(assets['textures']),to,1,0x40,0,0,0,0,len(b),pts,len(ptc),0)
 return b,dict(parts=len(parts),instances=len(models),events=len(events),textures=len(assets['textures']),sets=len(ptcs),bytes=len(b),**exposure_stats)
def package(outpath,wanted):
 index=sorted((nat,i) for nat,i in ALL.items() if i in wanted)
 # Preserve the complete original payload. Its absolute top-level
 # offsets move by the size of the appended 64-byte index slots.
 base=HERE.parent/'signature/zfx-4.bin'
 old=base.read_bytes()
 import hashlib
 assert hashlib.sha256(old).hexdigest()=='ecb32fa59dc93e0383f7b5ee5d7e3d6f28e30c6029e1f72954f5570343462aed'
 nold=struct.unpack_from('>I',old,8)[0];assert nold==71
 start=32+64*nold;extra=len(index)*64
 b=bytearray(old[:start]);b+=bytes(extra);b+=old[start:]
 for j in range(nold):
  for p in (4,6,8,10):
   off=32+64*j+4*p
   v=struct.unpack_from('>I',b,off)[0]
   if v:struct.pack_into('>I',b,off,v+extra)
 changes=exposure.fix_fire(b,extra)
 loc={};reports={}
 for j,(nat,i) in enumerate(index):
  if i not in loc:
   motion=zmotion.poses(i)
   actor=zmotion.binary(motion)
   blob,meta=mgfx(i);cam=timeline(i,motion);hit,acts=actions(i)
   mo=len(b);b+=blob;megafx.align(b)
   co=len(b);b+=cam;megafx.align(b)
   ao=len(b);b+=acts;megafx.align(b)
   vo=len(b);b+=actor;megafx.align(b)
   t=selected(i)[0]
   loc[i]=[t*2,hit,mo,len(blob),co if cam else 0,len(cam)//32,vo if actor else 0,len(actor)//32,ao if acts else 0,len(acts)//16,0,0,0,0]
   reports[i]=dict(meta,frames=t*2,hit=hit,cams=len(cam)//32,body=len(actor)//32,actions=len(acts)//16,national=[])
   print(i,meta,flush=True)
  reports[i]['national'].append(nat)
  struct.pack_into('>16I',b,start+j*64,nat,i,*loc[i])
 struct.pack_into('>4s7I',b,0,b'ZFX1',1,nold+len(index),32,len(b),0,0,0)
 outpath.with_suffix('.fire.json').write_text(json.dumps(dict(keys=[640,641],script=957,indexShift=extra,bytes=changes),indent=2)+'\n')
 tmp=outpath.with_suffix('.tmp');tmp.write_bytes(b);tmp.replace(outpath)
 outpath.with_suffix('.json').write_text(json.dumps(reports,indent=1)+'\n')
 print('wrote',outpath.name,nold+len(index),'rows',len(b),'bytes')
if __name__=='__main__':
 parser=argparse.ArgumentParser()
 parser.add_argument('output',type=Path);parser.add_argument('scripts',nargs='*',type=int)
 args=parser.parse_args();package(args.output,args.scripts or seqs())
