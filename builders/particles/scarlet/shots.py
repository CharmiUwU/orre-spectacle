"""Trinity composition keys, camera impacts and environment cues to ordinary 60 Hz camera rows."""
from pathlib import Path
import sys,json,math
import numpy as np
D=Path(__file__).resolve().parents[1]
def mix(a,b,t):return a+(b-a)*t
def ease(t,k):
 # Preserve each authored duration. Approximate the engine's easing family.
 t=max(0.,min(t,1.))
 if k==0:return t
 mode=(k-1)%3
 exp=min(5,2+(k-1)//3)
 if mode==0:return t**exp
 if mode==1:return 1-(1-t)**exp
 return .5*(2*t)**exp if t<.5 else 1-.5*(2-2*t)**exp
def norm(x):return x/max(1.e-7,np.linalg.norm(x))
def camconfig(a):
 # Local 1.2 m rig, DEF at 0, ATK at +14m looking at DEF. Front
 # compositions are object-relative. RatioX and Y locate the landmark.
 name=a.get('Target','DEF')
 node=a.get('Node','')
 actor=name.startswith('ATK')
 center=name=='CenterPosition'
 forward=-1 if actor else 1
 anchor=np.array([0.,60.,1400. if actor else 700. if center else 0.])
 if node in ('eff_headcenter01','Head'):anchor[1]=96.
 if node.startswith(('eff_front','eff_attack','eff_rangeattack')):
  anchor[2]+=forward*32.
  anchor[1]=66.
 if name=='front_cast':
  anchor[2]+=60.
  anchor[1]=64.
 fovy=a.get('fovy') or 36.
 pitch=math.radians(-a.get('RotateX',0.))
 yaw=math.radians(a.get('RotateY',0.))+(math.pi if actor else 0.)
 local_length=a.get('Length')
 if local_length is None:
  lo,hi=a['MinLength'],a['MaxLength']
  local_length=hi if 'LimitTarget' in a else .5*(lo+hi)
 length=max(200.,100.*local_length)
 return np.array([*anchor,pitch,yaw,length,fovy,a.get('RatioX',.5),a.get('RatioY',.5),float(center)])
def render(state):
 x,y,z,px,py,length,fov,u,v,lock=state
 pivot=np.array([x,y,z])
 unit=np.array([math.sin(py)*math.cos(px),math.sin(px),math.cos(py)*math.cos(px)])
 eye=pivot+length*unit
 eye[1]=max(16.,eye[1])
 right=norm(np.cross(np.array([0.,1.,0.]),unit))
 up=norm(np.cross(unit,right))
 vh=2.*length*math.tan(math.radians(fov/2))
 goal=pivot+right*vh*4/3*(.5-min(.78,max(.22,u)))+up*vh*(min(.79,max(.21,v))-.5)
 return np.array([*eye,*goal,fov,round(lock)])
def screen(q):
 out=[]
 for c in q:
  name=c['command'];a=c['args'];cmd=0
  vals=[0.]*5
  if name=='Title/Fade/SetFadeOut':
   cmd=197;vals[:4]=[min(max(x/255.,0.),1.) for x in a['FadeColor']+[a['Alpha']]]
  elif name=='Title/Fade/SetFadeIn':cmd=196
  elif name=='Title/PostEffect/FieldColorParam':
   # Source multiplies an HDR field. The XD dimmer alpha blends. Map
   # brightness to attenuation and retain the source chroma.
   rgb=np.clip(np.array(a['RGB']),0,1)
   dark=max(0.,1.-float(min(rgb)))
   vals[:3]=((rgb-rgb.min())*.3).tolist()
   vals[3]=min(.8,dark*.92)
   cmd=333
  elif name=='Light/ResetDirectApplier':
   cmd=333
  if cmd:
   out.append(dict(command=cmd,size=0,ease=0,mode=0,mask=0,i0=0,i1=0,v=vals,**{'from':c['start'],'to':c['end']}))
 return out
def bake(d):
 n=d['frames']
 q=sorted([e for e in d['events'] if e['selected']],key=lambda c:c['start'])
 keys=[e for e in q if 'CompositionCamera' in e['command'] or e['command'].endswith('ResetBattleCamera')]
 # The unkeyed intro, outro and battle-camera-only rows defer to the
 # ordinary director's moving two-shot.
 rows=np.tile(np.array([715.,325.,1480.,0.,74.,635.,36.,2.]),(n,1))
 last=None
 for k,e in enumerate(keys):
  start=max(0,e['start']);end=max(start,e['end']);dst=keys[k+1]['start'] if k+1<len(keys) else n
  if e['command'].endswith('ResetBattleCamera'):
   last=None;continue
  target=camconfig(e['args'])
  old=target.copy() if last is None or end-start<2 else last.copy()
  # Interpolate the azimuth along its shortest arc. This also prevents
  # the eye crossing the pivot when switching ends of the battlefield.
  old[4]=target[4]+(old[4]-target[4]+math.pi)%(2*math.pi)-math.pi
  for f in range(start,min(dst,n)):
   u=ease((f-start+1)/max(1,end-start),e['args'].get('EasingType',0))
   current=mix(old,target,u)
   rows[f]=render(current)
   last=current
 for e in q:
  if e['command'].split('/')[-1] not in ('CameraShake','CameraShakeFade'):continue
  a=e['args']; power=a.get('ShakeValue',a.get('EndValue',0.))
  if not power:continue
  start=e['start'];end=min(n,e['end'])
  for f in range(start,end):
   if rows[f,7]==2:continue
   eye=rows[f,:3];target=rows[f,3:6];direction=norm(eye-target)
   right=norm(np.cross([0.,1.,0.],direction))
   up=norm(np.cross(direction,right))
   u=(f-start)/max(1,end-start)
   t=(f-start)+6.7*e['group']
   # A 50 cm source displacement in one frame is excessive in 4 by 3.
   # Bound the displacement by its projected size and soften the end.
   strength=min(power*75.,np.linalg.norm(eye-target)*.045)*(.55+.45*math.cos(math.pi*u))
   delta=(right*math.sin(1.64*t)+up*(.74*math.cos(2.31*t)))*strength
   rows[f,3:6]+=delta*.38
   rows[f,:3]+=delta
   rows[f,1]=max(13.,rows[f,1])
 assert np.isfinite(rows).all() and np.min(np.linalg.norm(rows[:,:3]-rows[:,3:6],axis=1))>75
 desc=dict(frame_rate=60,frames=n,kind=0,record='>8f',count=len(keys),source=d['script'],
  space='Sword cm, target feet at origin, +Z toward user',
  columns=['eyeX','eyeY','eyeZ','aimX','aimY','aimZ','vfov','behavior'],
  behavior={'0':'compose actor','1':'field center','2':'ordinary director'},
  notes='Camera events and shakes retain their source times. Zero fovy uses 36 degrees. Height, composition bounds, shake envelopes, field tint and easing are adapted to the XD camera.',
  key_events=keys)
 return rows,dict(cameras=[],screen=screen(q),objects=[],camrows=desc)
def save(d,dst):
 dst=Path(dst);dst.mkdir(parents=True,exist_ok=True)
 rows,info=bake(d)
 (dst/'shots.json').write_text(json.dumps(info,indent=1))
 (dst/'camrows.bin').write_bytes(rows.astype('>f4').tobytes())
 return info
