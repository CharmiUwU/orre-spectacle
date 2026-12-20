"""Assemble MGFX scene chunks and the 60Hz index and choreography in ZFX1."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import *
from zcamera import timeline,vec,point,node
from scene import scene_events
import zmotion, locators, exposure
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
   # The common skybox has a raised pink floor rising to 94 cm. Keep it
   # below the trainer's shoes, not across the lower legs.
   if model in (6477,6860,6861):
    off=(off[0],off[1]-108.,off[2])
   if model in (5598,5617,5627,5655,5654,5658,5659,5680,5727,5730,5776,5777,5817,5820,5823,5855,5861,5865,5863):
    # The script uses a one-shot 0x49 position, not a live attachment.
    # A jumping Pokémon must never lift its field, sky or takeoff debris.
    nd={0:7,1:9,2:8,3:10}.get(nd,nd)
    if model==5598:off=(0.,-16.,0.)
   if model==5598:
    # The finishing strike's terrain and two associated impact locators
    # move up and forward with the 3DS camera. Remove that common shift
    # so the impact remains at the opponent's home position in XD.
    times=np.arange(first,last+1,dtype=float)
    inst=dict(entry=model,motion=mo,motion_at=mf,loop=bp['loop'])
    travel=locators.local(inst,times,'inport_pos_trs_floor',np.zeros(3))
    prev=first
    for kf in locators.simplify(travel):
     instance_keys.append((prev,first+kf,KEY_PLACE,0,None,(*(off-.5*travel[kf]),0.)))
     prev=first+kf
   if model==5596:
    # The first punch crosses the field. The second follows in the
    # impact view. Do not add the attacker's dash twice.
    nd,off=9,(0.,0.,-180.)
    instance_keys=[q for q in instance_keys if q[2]!=KEY_PLACE]
    end=232 if first==212 else 281
    instance_keys.append((first,end,KEY_PLACE,0,None,(0.,0.,400.,0.)))
    if first==212:instance_keys.append((end,249,KEY_PLACE,0,None,(0.,0.,710.,0.)))
   if model==5692:
    # Keep the silk above ground, fixed on the captive while the attacker
    # breaks away. Ground cracks and debris follow the same root.
    nd,off=8,(0.,75.,0.)
    instance_keys=[q for q in instance_keys if q[2]!=KEY_PLACE]
    instance_keys.append((144,153,KEY_PLACE,0,None,(0.,68.,0.,0.)))
   if model==5860:
    # This locator drives the bullet, the singularity, its flare and
    # particles. Compress the entire 15 m flight as one trajectory.
    nd,off=8,(0.,0.,-80.)
   if model==5682:
    # Rockfall cuts between a distant establishing plate and a closer
    # impact shot. Maintain the high entry angle in the shorter arena.
    off=tuple(x*.31 for x in off)
    instance_keys=[(s,e,k,a,n,tuple(x*.31 for x in v) if k==KEY_PLACE else v) for s,e,k,a,n,v in instance_keys]
   if model==5834:
    # The original locator flies 26 metres through the tunnel. Scale
    # its depth and height separately so the dragon stays in frame.
    instance_keys=[(s,e,k,a,n,tuple(x*f for x,f in zip(v,(.35,.47,.17,1.))) if k==KEY_SCALE else v) for s,e,k,a,n,v in instance_keys]
   if model in (5660,5661):
    # The tunnel is a side-on set. Slide the foreground and rear wall
    # together behind the falling actor while preserving the opening.
    nd,off=8,(-50. if model==5660 else 0.,-15.,-204.)
   if model in (5597,5595,5697,5698):
    nd,off=8,(0.,0.,0.)
   if model==5802:
    # A shattering background belongs just beyond the target, not at
    # the camera. Retain its broken shards throughout the pullback.
    nd,off=8,(0.,70.,-222.)
    instance_keys=[q for q in instance_keys if q[2]!=KEY_PLACE]
   if model in (5739,5737,5743):
    # Fire uses the 3DS mouth locator. XD's shared skeleton-independent
    # anchor is the actor center, so place the orb just in front of it.
    off=(off[0],off[1]+19.,off[2]+65.)
   if model==5737:
    # 0x49 on the opposing Pokémon uses its facing, so a negative
    # target-local Z sends the ball away from the user, toward +Z.
    instance_keys=[q for q in instance_keys if q[2]!=KEY_PLACE]
    instance_keys.append((123,144,KEY_PLACE,0,None,(0.,33.,366.,0.)))
   if model==5738:
    # Its matching arrival clip starts 40 metres behind the opponent.
    # Turn it into our shared field basis and keep the aura bound to
    # the moving ball rather than letting the camera enter its center.
    nd,off=2,(0.,12.,-31.)
    instance_keys.append((first,first,KEY_TURN,0,None,(0.,180.,0.,0.)))
   if model==5742:
    nd,off=2,(0.,0.,0.)
   # A few isolated stages, explosions and flying rocks use scales up to
   # several thousand cm across. Keep the full animation and bring the
   # physical geometry into the 400 cm battle grid.
   if model==6780:
    nd,off=7,(0.,0.,0.)
    instance_keys=[q for q in instance_keys if q[2]!=KEY_PLACE]
    for f,y,z in [(338,-900,0),(414,0,0),(424,-900,0),(436,0,0),(444,0,400)]:
     if first<=f<=last:instance_keys.append((f,f,KEY_PLACE,0,None,(0.,y,z,0.)))
   if model in (6828,5906,5907):nd,off=2,(0.,0.,0.)
   if i==987:
    if model in (6734,6738):
     # The airborne turn cuts to the reverse angle at frame 324,
     # when the origin moves from the attacker to the target.
     instance_keys.append((324,324,KEY_PLACE,0,None,(0.,0.,400.,0.)))
    if model in (6740,6741):nd,off=8,(0.,0.,0.)
    if model==6742:
     # The camera now looks back at the trainer. Keep the column
     # on the far side of the pair, clear of their silhouettes.
     nd,off=7,(0.,0.,-284.)
   if model in (6825,6826):
    # Ring canvas is at local Y=174.225 cm, with a second +7.3 cm
    # entrance lift on the ring joint. Set the top, not the base of
    # this raised platform, just above XD's floor and align the ropes.
    nd,off=7,(0.,-180. if model==6825 else -173.,130.)
    instance_keys.append((first,first,KEY_SCALE,0,None,(1.17,1.,1.17,0.)))
   gain={5595:.62,5596:.69,5597:.44,5622:.54,5619:.64,5643:.32,5644:.72,5656:.55,5663:.61,5682:.27,5683:.105,5692:.76,5696:.76,
         5714:.71,5737:.48,5738:.28,5739:.60,5743:.71,5742:.33,5780:.30,5781:.58,5802:.71,6780:.42,6770:.42,6771:.42,6828:.245,5906:.21,5907:.53,
         5823:.25,5821:.65,5836:.67,5838:.52,5839:.35,5840:.16,5841:.41,5856:.28,5857:.46,5860:.16,5863:.65,5861:.16,5862:.28,
         6198:.65,6200:.65,6665:.81,6705:.39}.get(model)
   if i==987:
    gain={6732:.56,6734:.56,6736:.56,6737:.56,6738:.56,6740:.46,6741:.28,6742:.37}.get(model,gain)
   if gain:
    if not any(q[2]==KEY_SCALE and q[0]<=first for q in instance_keys):
     instance_keys.insert(0,(first,first,KEY_SCALE,0,None,(1.,1.,1.,0.)))
    instance_keys=[(s,e,k,a,n,tuple(x*gain for x in v) if k==KEY_SCALE else v) for s,e,k,a,n,v in instance_keys]
   if model==5692:
    # The silk is reeled over 60 metres on joint7. Move the film's
    # coordinate frame with it, preserving the original direction and
    # acceleration on each arc without sending the subject past the
    # stadium. Dependent trails and debris use these same frame keys.
    times=np.arange(first,last+1,dtype=float)
    inst=dict(entry=model,motion=mo,motion_at=mf,loop=bp['loop'],keys=instance_keys)
    center=locators.local(inst,times,'joint7_cocoon',np.zeros(3))
    travel=center*locators.key_at(inst,KEY_SCALE,times,[1.,1.,1.])
    subject=np.tanh(center/[750.,790.,980.])*[102.,81.,92.]
    positions=locators.key_at(inst,KEY_PLACE,times,off)+subject-travel
    instance_keys=[q for q in instance_keys if q[2]!=KEY_PLACE]
    prev=first
    for kf in locators.simplify(positions):
     instance_keys.append((prev,first+kf,KEY_PLACE,0,None,(*positions[kf],0.)))
     prev=first+kf
   out.append(dict(group=r.group&65535,idx=index,entry=model,motion=mo,first=first,last=last,motion_at=mf,
      node=nd,offset=off,kind=kind,turned=r.i(3)==4,loop=bp['loop'],keys=instance_keys,bp=bp,sequence=seq))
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
    if res==3765 and c==0x36:v=v+[0.,19.,34.]
    if res==4093 and c==0x36:v=v*[1.,1.,.29]
    if not placed:nd=n
    placed=True
    # The stock MGFX particle player samples position as a sequence of steps.
    dest=clampvec(v+point(n)-point(nd),1000)
    if e>s:
     begin=next((a[-1] for a in reversed(keys) if a[2]==EV_PPLACE),(0.,0.,0.))
     for f in range(s,e+1):
      weight=(f-s)/(e-s)
      keys.append((f,f,EV_PPLACE,tuple(a+(b-a)*weight for a,b in zip(begin,dest))))
    else:keys.append((s,e,EV_PPLACE,dest))
   elif c==0x39:
    scale={3665:.61,3695:.6,3697:.56,3758:.235,3765:.75,3787:.56,3788:.46,3789:.55,3795:.76,4093:.44,4095:.60,
           3884:.23,3883:.55,3881:.5,3981:.46,3982:.67,
           4220:.68,4230:.5,4245:.53,4228:.6,4229:.6,4256:.73}.get(res,1.)
    keys.append((s,e,EV_PSCALE,tuple(vec(q,0)*scale)))
   elif c==0x3a:keys.append((s,e,EV_PTURN,tuple(vec(q,0))))
   elif c==0x33:keys.append((s,s,EV_PSTOP,()))
  if i==987 and res in (4206,4207,4212,4213,4210):
   # The two cuts in the source relocate the actors instead of moving
   # the stage. The ground burst and aftermath follow their new marks.
   nd=8 if res in (4206,4207,4212) else 7
   pos={4213:(0.,0.,-228.),4210:(0.,0.,-18.)}.get(res,(0.,0.,0.))
   factor={4206:.38,4207:.19,4212:.57,4213:.37,4210:.42}[res]
   keys=[(s,e,z,tuple(a*factor for a in v) if z==EV_PSCALE else v)
         for s,e,z,v in keys if z!=EV_PPLACE]
   keys.insert(0,(r.first,r.first,EV_PPLACE,pos))
   placed=True
  if res in (3761,3762) and not any(x[2]==EV_PSCALE for x in keys):
   keys.append((r.first,r.first,EV_PSCALE,(.52,.52,.52)))
  if not placed and mode!=1:
   nd=2 if r.first>0.60*recs[-1].last else 0
  events.append((r.first,r.last,EV_PSET,run,mode,nd,0,(ptcs[res],)))
  events.extend((s,e,ev,run,0,0,0,v) for s,e,ev,v in keys)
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
def actions(i):
 t,recs=selected(i)
 hit=next((r.first for r in recs if r.command==0x74),t-1)
 if i in BUILDS:return 2*hit,b''
 attack=next((r.first for r in recs if r.command in (0xe,0xf) and r.i(0)==0 and r.first<hit),min(15,hit//4))
 if 948<=i<=965:
  cues=[r for r in recs if r.command in (0xe,0x12) and r.i(0)==0 and r.i(1) and r.first<hit]
  attack=cues[0].first if cues else next(r.first for r in recs if r.command==0x1f and r.i(0)==0)
  holds=[r for r in recs if r.command==0x13 and r.i(0)==0 and not r.f(1)]
  if holds:
   nearby=[r.first for r in cues if r.command==0x12 and 0<=holds[0].first-r.first<=10 and r.first-attack<=15]
   if nearby:attack=nearby[-1]
 acts=[(2*attack,2*attack,2,0,1)]
 if i!=969:acts.append((2*hit,2*hit,2,1,2))
 states=[1,1]
 if i==975:
  # Exit the shot as the arrow lands. The original cut assumes the user
  # has cleared the camera. XD's bounded root motion can leave it in front.
  acts.extend([(620,620,1,0,0),(896,896,1,0,1)])
 if i==989:
  # The USUM body descends below the floor while its material double
  # takes over. XD keeps actors on the ground. Hide that duplicate.
  acts.extend([(770,770,1,0,0),(1278,1278,1,0,1)])
 for r in recs:
  if 948<=i<=965 and r.command==0x13 and r.i(0)==0 and attack<=r.first<t:
   assert r.f(1) in (0.,1.)
   acts.append((2*r.first,2*r.first,3,0,int(r.f(1))))
  if r.command==0xa and r.i(0) in (0,1) and r.first<t:
   who,visible=r.i(0),int(bool(r.i(1)))
   if i==957 and who==1 and r.first==205:continue
   if states[who]==visible:continue
   states[who]=visible
   acts.append((2*r.first,2*r.first,1,who,visible))
 acts.sort(key=lambda q:q[0])
 return hit*2,b''.join(struct.pack('>HHIII',*a) for a in acts)
def package(outpath,wanted):
 index=sorted((nat,i) for nat,i in ALL.items() if i in wanted)
 b=bytearray(32+64*len(index));loc={};reports={}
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
  struct.pack_into('>16I',b,32+j*64,nat,i,*loc[i])
 struct.pack_into('>4s7I',b,0,b'ZFX1',1,len(index),32,len(b),0,0,0)
 tmp=outpath.with_suffix('.tmp');tmp.write_bytes(b);tmp.replace(outpath)
 outpath.with_suffix('.json').write_text(json.dumps(reports,indent=1)+'\n')
 print('wrote',outpath.name,len(index),'rows',len(b),'bytes')
if __name__=='__main__':
 parser=argparse.ArgumentParser()
 parser.add_argument('output',type=Path);parser.add_argument('scripts',nargs='*',type=int)
 args=parser.parse_args();package(args.output,args.scripts or seqs())
