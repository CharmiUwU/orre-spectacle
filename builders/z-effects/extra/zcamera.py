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

def timeline(i,poses):
 from timing import meta
 data=meta(i)[0];ticks=data['frames'];hit=data['hit'];_,recs=selected(i)
 cen=poses[:,:,:3]+np.asarray([point(1),point(3)])
 cuts={0};f=np.arange(ticks)
 # The nominal battlefield is 400 cm. Default 4:3 side view keeps
 # the larger actor away from the HUD at the two edges of the screen.
 wide=np.array([.51,1.,.32,-.66,570.,47.,0.,-8.,5.])
 if data['self_only']:wide=np.array([0.,.7,.23,.85,368.,40.,0.,0.,0.])
 cam=np.tile(wide,(ticks,1))
 def transition(start,end,target):
  end=min(end,ticks-1)
  if end<=start:cuts.add(start)
  else:
   u=np.linspace(0.,1.,end-start+1)[:,None]
   u=u*u*(3.-2.*u)
   cam[start:end+1]=cam[start]*(1-u)+target*u
  cam[end:]=target
 # Source camera 22 defines a local eye and aim, anchored on either
 # actor. Interpolate the orientation and the focus in 60 Hz space.
 for r in recs:
  if r.first*2>=ticks:continue
  if r.command==0x24 and r.first>0 and r.first*2<ticks-8:
   # Restore the ordinary two-shot when the source exits a close-up.
   transition(r.first*2,r.last*2,wide)
  if r.command not in (0x22,0x23):continue
  at=2 if r.command==0x22 else 1
  side=int(r.i(0)==1 and not data['self_only'])
  eye=vec(r,at);aim=vec(r,at+3)
  delta=eye-aim
  if side:delta[2]*=-1.
  if abs(delta[0])<45:delta[0]=45 if delta[0]>=0 else -45
  distance=np.clip(np.linalg.norm(delta)*1.16,282.,592.)
  direction=normalize(delta)
  direction[1]=np.clip(direction[1],-.2,.63)
  eyeheight=np.clip(aim[1]*.22,-16.,20.)
  if i==1040:eyeheight=0.
  angle=float(r.f(at+6)) or 41.
  target=np.r_[side,direction,distance,np.clip(angle,35.,52.),np.clip(aim[0],-36.,36.),eyeheight,np.clip(aim[2],-46.,46.)]
  transition(2*r.first,2*r.last,target)
 # Draw the eye from the charge to the struck actor for the 3DS battle
 # camera's field and multi-target presets. Never alter the HP cue.
 close=np.array([1.,.89,.20,-.79,371.,41.,0.,0.,-9.])
 if i in (363,376,377,382,445,466,485,516,547):
  start,end={363:(112,158),376:(31,64),377:(0,24),382:(106,132),445:(61,109),
             466:(48,116),485:(48,83),516:(39,64),547:(230,258)}[i]
  endpose=close.copy()
  if i==382:endpose[0]=0.;endpose[3]=.72
  if i==466:endpose[4]=436.;endpose[5]=43.
  if i==445:endpose[4]=322.
  transition(start,end,endpose)
  if i in (363,445):transition(ticks-18,ticks-1,wide)
 if i==498:
  # The source cuts to the target at the end of its six-tick iris.
  transition(70,70,[.89,.87,.16,.53,410.,43.,0.,-2.,0.])
  transition(110,144,wide)
 if i==671:transition(82,105,[1.,.73,.12,-1.,334.,41.,0.,14.,0.])
 if i==477:transition(160,189,wide)
 if i==537:transition(182,208,wide)
 out=[]
 for t,(w,x,y,z,d,a,dx,dy,dz) in enumerate(cam):
  goal=(1-w)*cen[t,0]+w*cen[t,1]+[dx,dy,dz]
  if i in (381,456):goal=cen[t,0]
  if i==563:goal=np.array([0.,50.,186.]);x,y,z,d,a=1,.55,-.54,553.,49.
  elif i==569:goal=np.array([0.,42.,99.]);x,y,z,d,a=.88,.46,-.69,433.,48.
  elif i==449 and 66<=t<=205:
   # Judgment's orb rises to 1000 cm. Hold it in view through the split
   # and follow the rays down onto the target, using the real source keys.
   u=np.interp(t,[66,72,96,117,146,175,188,205],[75.,99.,480.,610.,585.,415.,289.,75.])
   focus=np.clip((t-141.)/64.,0.,1.)
   goal=np.array([0.,u,400.*focus])
   d=549.;a=48.;x,y,z=.64,-.2,-.76
  elif i==507 and 30<=t<107:
   # In XD the user can have a very broad wingspan. Center its approach
   # and then follow the opponent as both vanish into the blue launch.
   k=np.clip((t-32.)/9.,0.,1.)*np.clip((82.-t)/11.,0.,1.)
   goal=cen[t,1]+[0.,-5.,0.]
   goal+=k*(.45*(cen[t,0]-cen[t,1])+[0.,38.,0.])
   x,y,z,d,a=.97,.25,-.53,347.+123.*k,43.+4.*k
  elif i==507 and 107<=t<152:
   rise=min(1.,(t-107.)/23.)
   goal=np.array([0.,330.+144.*rise,363.]);x,y,z,d,a=.88,-.48,-.64,413.,42.
  elif i==665 and 22<=t<=80:
   goal=cen[t,1]+[0.,29.,0.];x,y,z,d,a=.85,.26,-.68,396.,45.
  elif i==358 and 26<=t<110:d=max(d,435.)
  elif i==386 and 27<=t<=62:
   goal=cen[t,1]+[0.,45.,0.];d=max(d,428.)
  elif i==1040 and t<128:
   u=np.clip((t-26.)/26.,0.,1.)
   goal=cen[t,1]*u+(1.-u)*np.array([0.,439.,400.])
   d=331.;a=43.;x,y,z=.65,-.59+.79*u,-1.
  elif i==621 and 159<=t<358:
   k=np.clip((t-196.)/20.,0.,1.)*np.clip((338.-t)/15.,0.,1.)
   goal=cen[t,1]+[0.,24.+35.*k,-35.-48.*k]
   x,y,z,d,a=.8,.17,-.66,438.+94.*k,46.
  elif i==593 and 146<=t<262:
   goal=.30*cen[t,0]+.70*cen[t,1];x,y,z,d,a=.79,.25,.62,405.,44.
  elif i==431 and 81<=t<116:
   goal=.3*cen[t,0]+.7*cen[t,1];x,y,z,d,a=.98,.18,-.34,407.,45.
  elif i in (477,357,600) and hit<t<ticks-30:goal=cen[t,1]+[0.,5.,0.]
  if .17<w<.83:d=max(d,450.)
  if i in (376,377,382,391,445,466,485,516,547,569) and .20<w<.80:d=max(d,525.)
  pos=goal+normalize(np.array([x,y,z]))*d;pos[1]=max(27.,pos[1])
  if np.linalg.norm((pos-goal)[[0,2]])<50:pos[0]+=82
  for c in cen[t]:
   sep=pos-c
   if np.linalg.norm(sep)<130:pos=c+normalize(sep)*130
  out.append(np.r_[pos,goal,a])
 for r in recs:
  if r.command!=0x28:continue
  start=r.first*2;end=min(ticks-1,r.last*2)
  for f in range(start,end+1):
   u=(f-start)/max(1,end-start);amp=min((1-u)*r.f(0)+u*r.f(1),12)*.50
   phase=(f-start)*max(.2,min(1.35,r.f(2)*.10))
   out[f][3:5]+=np.array([math.sin(phase),math.sin(phase*1.61)])*amp
 assert np.isfinite(np.asarray(out)).all()
 return b''.join(struct.pack('>HH7f',t,int(t in cuts),*v) for t,v in enumerate(out))
