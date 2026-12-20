"""Convert SESD frame ranges and GFMotion cameras into 60Hz, 4:3 battle views."""
import math
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import *
import numpy as np
from zsource import camera,xyz
VX=np.array([1.,0.,0.]); VY=np.array([0.,1.,0.]); VZ=np.array([0.,0.,1.])
def vec(r,o):return np.asarray([r.f(j) if abs(r.i(j))>4096 else float(r.i(j)) for j in range(o,o+3)])
def node(who,what):return 2*(who==1)+(what not in (0,16))
def point(n):
 if n>=7:n=(n-7)*2 if n<=8 else (n-9)*2+1
 return np.asarray([0.,75.*(n%2),400.*(n//2 if n<4 else 0)])
def normalize(x):
 d=np.linalg.norm(x)
 return x/d if d>1e-5 else VX
def timeline(i,poses=None):
 length,recs=selected(i)
 ticks=length*2
 if i in BUILDS:return b''
 if poses is None:
  from zmotion import poses as getposes
  poses=getposes(i)
 centers=poses[:,:,:3]+np.asarray([point(1),point(3)])

 cuts=set([0]); raw=np.empty((ticks,7));raw[:]=[225,90,270,0,70,0,36]
 # A near-side script uses its own footage for a move. Camera 29 is relative to a
 # Pokémon bone, 2a uses a neutral scene, 22 is an implicit pan from the last key.
 for r in recs:
  c=r.command;p=r.first*2
  if c not in (0x29,0x2a,0x22,0x23,0x21) or p>=ticks:continue
  if c in (0x29,0x2a):
   data=asset(r.i(1)); frames=struct.unpack_from('<I',data,struct.unpack_from('<I',data,16)[0])[0]
   end=min(ticks,p+2*frames+1)
   values=camera(data,np.arange(end-p)*.5)
   anchor=(point(node(r.i(2),r.i(3)))+vec(r,4)) if c==0x29 else np.array([0.,0.,200.])
   if c==0x29:
    anchor=anchor+poses[p:end,int(r.i(2)==1),:3]
   elif i>=966:
    anchor=np.zeros(3)
   eye=values[:,7:]+anchor; direction=-xyz(values[:,4:7])[:,:,2]
   dst=np.maximum(100,np.einsum('ij,ij->i',anchor+VY*45-eye,direction))
   aim=eye+direction*dst[:,None]
   raw[p:end]=np.column_stack([eye,aim,np.degrees(values[:,2])])
   raw[end:]=raw[end-1]; cuts.add(p)
  else:
   off={0x21:0,0x22:2,0x23:1}[c]
   origin=point(node(r.i(0),r.i(1) if c==0x22 else 0)) if off else VZ*200
   eye,aim=vec(r,off)+origin,vec(r,off+3)+origin
   fov=r.f(off+6) or raw[p,6]
   end=min(ticks-1,r.last*2);a=np.r_[eye,aim,fov]
   if np.linalg.norm(eye-aim)<1e-2:continue
   if end>p:
    x=np.arange(end-p+1)/(end-p);ease=r.i(len(r.params)//4-1)
    if ease==1:x=x*x
    if ease==2:x=(2-x)*x
    if ease==3:x=x*x*(3-2*x)
    raw[p:end+1]=raw[p]+(a-raw[p])*x[:,None]
   else:cuts.add(p)
   raw[end:]=a
 # Use full authored cameras when body doubles and eye/beam locator
 # models share a calibrated space. In the opening shot Eevee is originally
 # perched on a trainer, so recenter that segment on the standing XD actor.
 if i==969:
  return evoboost(raw,poses,cuts)
 # Reframe to the visible actor and current canvas. The theatrical USUM shot
 # assumes isolated background geometry with no walls or spectators behind it.
 # Use source distance and angles, limit its flight, and keep a readable subject.
 shown=np.ones((ticks,2),dtype=bool)
 for r in recs:
  if r.command==0xa and r.i(0) in (0,1):shown[2*r.first:,r.i(0)]=bool(r.i(1))
 hit=next((r.first*2 for r in recs if r.command==0x74),int(ticks*.74))
 out=[]; lastdiff=None
 for t,s in enumerate(raw):
  eye,aim,angle=s[:3],s[3:6],s[6]; offset=eye-aim; norm=np.linalg.norm(offset)
  if t and np.linalg.norm(eye-raw[t-1,:3])>135:cuts.add(t)
  intended=0 if t<hit*.68 or i==969 else 1
  if shown[t].sum()==1:intended=int(shown[t,1])
  if not shown[t].any() and t>=hit*.68:intended=1
  if t>0 and np.max(np.linalg.norm(poses[t,:,:3]-poses[t-1,:,:3],axis=1))>46:cuts.add(t)
  if i==967 and t<478:intended=0
  anchor=centers[t,intended]
  # Prioritize target visibility at impact even if source art completely
  # covers the target. Retain the authored pan with a soft length limit.
  rel=aim-anchor;rel[1]*=.78
  if i>=966 and intended==0:
   # Signature shots with original GF camera travel can exceed the floor
   # displacement we can stage in XD. Follow the translated subject.
   rel*=min(1,38/max(.001,np.linalg.norm(rel)))
  else:
   rel*=min(1,62/max(.001,np.linalg.norm(rel)))
  rel[1]=min(rel[1],18.)
  target=anchor+rel
  if t not in cuts and lastdiff is not None:target=out[-1][3:6]+(target-out[-1][3:6])*.27
  angle=np.clip(2*math.degrees(math.atan(math.tan(math.radians(np.clip(angle,16,83))*.5)*1.22)),32.,65.)
  dist=np.clip(norm,108/math.tan(math.radians(angle*.5)),620)
  if i==967 and t<478:
   # Close-up on the charge and the attached electric ball until launch.
   dist=min(dist,270. if t<130 else 360.)
  if shown[t].all() and t<hit*.95 and i!=969:
   sep=np.linalg.norm(centers[t,1]-centers[t,0])
   if sep<290:
    # Widen the composition into a two-shot through a physical approach.
    weight=min(1.,(290.-sep)/85.)
    target=target*(1.-weight)+np.mean(centers[t],axis=0)*weight
    dist=max(dist,(100.+.28*sep)/math.tan(math.radians(angle*.5)))
  if i==948 and 412<=t<530:
   # Follow the dash laterally. At field scale the original 90 degree,
   # long dolly would superimpose the two characters.
   u=(t-412)/118.
   target=centers[t,0]*.47+centers[t,1]*.53
   offset=np.array([.98-.32*u,.11+.14*u,.25+.55*u])
   angle=46.-5.*u
   dist=410.-84.*u
  if i==967:
   if 332<=t<430:
    # The ball replaces the user at 352, surviving a background cut. Follow
    # the same point through the switch and keep the orb above the floor.
    u=(t-332)/98.
    target=centers[t,0]+[0.,-32.,0.]
    offset=np.array([-.44+.13*u,-.12+.2*u,.87])
    dist=360.-34.*u
    angle=38.+6.*u
   elif 478<=t<510 or t>=670:
    target=centers[t,1]+[0.,-6.,0.]
    dist=264. if t>=670 else 312.
    angle=37.
    if t>=670:offset=np.array([-.72,.17,-.64])
  if i==949:
   if 416<=t<502:
    target=centers[t,1]
    angle,dist=42.,403.
    offset=np.array([.87,.46,.16])
   if 502<=t<686:
    u=(t-502)/184.
    target=np.array([0.,38.,400.])
    angle,dist=46.,524.+91.*u
    offset=np.array([.86,.36+.44*u,-.38])
  if i==950:
   if 220<=t<322:
    # The opponent looks into the sky before the dive. Keep the floor
    # out of the shot and the lifted user clear of the horizon.
    target=centers[t,1]
    offset=np.array([.48,-.16,-.82])
    angle,dist=44.,316.
   elif 322<=t<412:
    u=(t-322)/90.
    target=.5*(centers[t,0]+centers[t,1])
    offset=np.array([.94,.24-.23*u,.19])
    angle,dist=46.,588.-188.*u
   elif 412<=t<546:
    u=(t-412)/134.
    target=centers[t,1]
    offset=np.array([.77,.28+.58*u,.49])
    angle,dist=43.,452.+114.*u
  if i==951 and t<224:
   u=np.clip((t-139)/64.,0.,1.)
   target=centers[t,0]*(1.-u)+centers[t,1]*u
   offset=np.array([.73,.38+.19*u,.61-.93*u])
   angle,dist=44.,362.+82.*u
  if i==952:
   if 226<=t<438:
    u=(t-226)/212.
    target=centers[t,1]+[0.,13.,0.]
    offset=np.array([.16+.28*u,.11,.88])
    angle,dist=48.,326.+98.*u
   elif 438<=t<586:
    u=(t-438)/148.
    target=centers[t,1]+[0.,17.,0.]
    offset=np.array([.49,.26+.28*u,.86])
    angle,dist=44.,362.+166.*u
  if i==953:
   if 160<=t<220:
    target=centers[t,0]
    angle,dist=44.,405.
   elif 220<=t<600:
    u=np.clip((t-450.)/44.,0.,1.)
    target=centers[t,1]+[0.,65.-65.*u,52.-52.*u]
    offset=np.array([.76,.18+.19*u,-.75])
    angle,dist=42.,541.-68.*u
  if i==954 and 154<=t<660:
   # Keep the cocoon in frame even while the enclosed actor is hidden.
   u=(t-154)/506.
   target=centers[t,1]+[0.,-4.,0.]
   offset=np.array([.8,.21+.31*u,-.52+.79*u])
   angle,dist=40.,354.+119.*u
  if i==956 and 236<=t<550:
   u=(t-236)/314.
   target=.68*centers[t,1]+.32*centers[t,0]
   offset=np.array([.80,.76-.55*u,.48-.94*u])
   angle,dist=44.,382.+59.*u
  if i==957:
   if t<240:
    u=t/240.
    target=centers[t,0]+[0.,6.,26.]
    offset=np.array([.58+.35*u,.24,.73-.48*u])
    angle,dist=39.,371.+78.*u
   elif t<290:
    u=(t-240)/50.
    target=centers[t,0]+[0.,8.,45.+178.*u]
    offset=np.array([.89,.19,.27-.51*u])
    angle,dist=43.,436.
   elif t<430:
    u=(t-290)/140.
    target=centers[t,1]+[0.,3.,-97.+89.*u]
    offset=np.array([.69,.15+.19*u,.54])
    angle,dist=43.,503.-86.*u
  if i==961 and 488<=t<610:
   target=centers[t,1]
   offset=np.array([.30,.15,.87])
   angle,dist=43.,372.
  if i==962 and 108<=t<212:
   target=centers[t,0]+[0.,-42.,0.]
   offset=np.array([.84,.42,.29])
   angle,dist=46.,436.
  if i==963 and 230<=t<358:
   u=(t-230)/128.
   target=np.array([-44.,81.+61.*math.sin(math.pi*u),326.-240.*u])
   offset=np.array([.86,.15+.12*u,-.13-.51*u])
   angle,dist=44.,472.-69.*u
  if i==964 and 190<=t<590:
   u=(t-190)/400.
   target=np.array([0.,106.+104.*u,364.])
   offset=np.array([.79,.11+.16*u,.47])
   angle,dist=45.,452.+97.*u
  if i==971 and (t<596 or 656<=t<932):
   target=centers[t,0]+[0.,-14.,0.]
   angle,dist=40.,365.
  if i==973 and t<910:
   target=centers[t,0]+[0.,-16.,0.]
   angle,dist=39.,263.+119.*(t/910.)
  if i==981:
   if t<532:
    target=centers[t,0]+[0.,-14.,0.]
    angle,dist=40.,304.
   elif 580<=t<798:
    u=(t-580)/218.
    target=.5*(centers[t,0]+centers[t,1]) if t>=646 else centers[t,1]
    offset=np.array([.84,.18+.36*u,-.38])
    angle,dist=43.,421.+125.*u
  if i==975 and 620<=t<896:
   # Frame the impact across the arrow line, clear of the user's back.
   u=(t-620)/276.
   target=centers[t,1]
   offset=np.array([.86,.19-.08*u,-.45+.21*u])
   angle,dist=41.,412.+59.*u
  if i==977:
   if 470<=t<608:
    # Watch the full arc over the rope. Keep the lens outside the ring.
    u=(t-470)/138.
    target=centers[t,0]
    offset=np.array([.59-.61*u,.41-.44*u,.87])
    angle,dist=41.,412.-53.*u
   elif 632<=t<766:
    u=(t-632)/134.
    target=centers[t,1]
    offset=np.array([-.77-.23*u,.37,-.35+.36*u])
    angle,dist=45.,384.+170.*u
  if i==979 and t<684:
   # Leave room for the suspended bubble while keeping Primarina's
   # entire body visible during the close pass.
   u=np.clip((t-218.)/124.,0.,1.)
   target=centers[t,0]+[0.,5.-14.*u,0.]
   offset=normalize(offset)
   offset[1]=np.clip(offset[1],-.16,.24)
   angle,dist=43.,417.-117.*u
  if i==983:
   # The guardian and the summoner share one pose space. Hold both in
   # view through the rising debris, then pull back to show the full body.
   if 238<=t<532:
    u=(t-238)/294.
    target=np.array([17.-29.*u,67.+69.*u,87.+53.*u])
    offset=np.array([.13-.43*u,-.08,.98])
    angle,dist=43.,434.+186.*u
   elif 532<=t<676 or 828<=t<848:
    u=min(1.,max(0.,(t-532)/144.))
    target=np.array([73.,224.-82.*u,142.])
    offset=np.array([-.27+.21*u,.08-.23*u,.94])
    angle,dist=42.,281.+275.*u
   elif 888<=t<1060:
    target=np.array([0.,105.,380.])
    offset=np.array([-.83,.21,.59])
    angle,dist=45.,512.+min(1.,(t-888)/160.)*87.
  if i==987:
   if t in (120,480,590,648,780,900):cuts.add(t)
   if 120<=t<480:
    # Follow the same push toward Pikachu as the authored camera with
    # room for the cap, the aura and the cloud light above it.
    u=np.clip((t-205.)/253.,0.,1.)
    u=u*u*(3.-2.*u)
    target=centers[t,0]+[0.,-14.,0.]
    offset=np.array([-.25+.20*u,-.11+.13*u,1.])
    angle,dist=39.-5.*u,316.-162.*u
   elif 480<=t<590:
    u=(t-480)/110.
    target=centers[t,0]+[0.,6.+34.*u,16.*u]
    offset=np.array([-.085-.21*u,-.02,1.])
    angle,dist=43.+5.*u,375.+157.*u
   elif 590<=t<648:
    # Track the average trajectory of the seven lightning channels.
    u=(t-590)/58.
    target=np.array([27.+77.*u,305.-162.*u,145.+468.*u])
    offset=np.array([-.93,.08+.21*u,.40-.76*u])
    angle,dist=43.,463.-108.*u
   elif 648<=t<780:
    u=np.clip((t-652.)/19.,0.,1.)
    target=centers[t,1]+[0.,105.-100.*u,61.-61.*u]
    offset=np.array([.8,.32,-.57])
    angle,dist=46.,558.-115.*u+max(0,t-694)*1.75
   elif 900<=t<1040:
    offset=np.array([.42,.06,.98])
    angle,dist=41.,360.
  if i==997:
   if t<1078:
    target=centers[t,0]+[0.,-17.,0.]
    offset=normalize(offset)
    offset[1]=np.clip(offset[1],-.27,.43)
    angle=39.
    dist=280. if t<520 or t>=690 else 320.
   elif t<1400:
    u=(t-1078)/322.
    target=centers[t,1]
    angle,dist=43.,306.+191.*u
  if i==1011 and 1440<=t<1764:
   u=(t-1440)/324.
   target=centers[t,1]+[0.,30.+38.*u,0.]
   angle,dist=46.,474.+169.*u
   offset=np.array([.85,.14+.20*u,-.45])
  offset=normalize(offset)*dist;offset[1]=max(23-target[1],offset[1])
  pos=target+offset
  if np.linalg.norm(offset[[0,2]])<35:pos[0]+=70
  # Keep the camera out of either Pokémon. The in-game camera may refine
  # this from the live stadium hull and actual model bounds.
  for a in range(2):
   if not shown[t,a]:continue
   cen=centers[t,a];v=pos-cen;d=np.linalg.norm(v)
   if d<130:pos+=normalize(v)*(130-d)
  lastdiff=offset;out.append(np.r_[pos,target,angle])
 for r in recs:
  if r.command!=0x28:continue
  start=r.first*2;end=min(ticks-1,r.last*2)
  for f in range(start,end+1):
   u=(f-start)/max(1,end-start);amp=min((1-u)*r.f(0)+u*r.f(1),12)*.50
   phase=(f-start)*max(.2,min(1.35,r.f(2)*.10))
   out[f][3:5]+=np.array([math.sin(phase),math.sin(phase*1.61)])*amp
 assert np.isfinite(np.asarray(out)).all()
 return b''.join(struct.pack('>HH7f',t,int(t in cuts),*v) for t,v in enumerate(out))
def evoboost(raw,poses,cuts):
 out=[]
 for t,a in enumerate(raw):
  eye,aim,angle=a[:3].copy(),a[3:6].copy(),float(a[6])
  if t and np.linalg.norm(eye-raw[t-1,:3])>90:cuts.add(t)
  if t<220:
   u=t/220.
   u=u*u*(3.-2.*u)
   aim=poses[t,0,:3]+[0.,62.,0.]
   direction=normalize(eye-a[3:6])
   eye=aim+direction*(196.+96.*u)
   eye[1]=max(54.,eye[1])
   angle=32.+5.*u
  elif 770<=t<968 or t>=1168:
   # Return to the receiving actor without clipping through the model.
   aim=poses[t,0,:3]+[0.,28.,0.]
   eye=aim+normalize(eye-a[3:6])*max(140.,np.linalg.norm(eye-aim))
   angle=max(28.,angle*1.20)
  else:
   angle=np.clip(angle*1.21,25.,77.)
  eye[1]=max(13.,eye[1])
  out.append(struct.pack('>HH7f',t,int(t in cuts),*eye,*aim,angle))
 return b''.join(out)

if __name__=='__main__':
 for i in seqs():
  try:print(i,len(timeline(i)))
  except Exception as e:print(i,e)
