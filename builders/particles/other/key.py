"""Shared, keyed authoring helpers for XD's ordinary move contract."""
from pathlib import Path
import sys,math,hashlib,struct,wave,json,shutil,re
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parent))
from scan import D,rows
import compose
CAT=json.loads((D/'work/catalog.json').read_text())

def event(stem):return json.loads((D/f'deliver/events/{stem}.json').read_text())
def dump(p,d):p.write_text(json.dumps(d,indent=1,ensure_ascii=False)+'\n')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def keyframe(a,b,**kw):return {'from':int(a),'to':int(b),**kw}
def vector(x):return list(x) if type(x) in (tuple,list) else [x]*3
def track(a,b,who,point=1,o=(0,0,0)):
 return keyframe(a,b,kind='ground',node='point '+str(point),side_param=who,offset=list(o),ref=None,cmd='c99',conditions={},move=a!=b)
def scale(a,b,value):return keyframe(a,b,xyz=vector(value),conditions={})
def side(s):return 0 if s=='ATK' else 1
class Scene:
 def __init__(self,n,stems,frames=None,num=None):
  self.n=n;self.num=num or n
  self.row=rows[n]
  self.src='za' if n==920 else 'scarlet'
  self.scripts=[event(i) for i in stems]
  self.filename=self.scripts[0]['script']
  self.frames=frames or self.scripts[0]['frames']
  self.sets=[];self.cameras=[];self.screen=[];self.sounds=[];self.hits=[]; self.source_placements=[]
  self.notes=[]
 def place(self,name,start,who=0,point=1,offset=(0,0,0),size=100,stop=None,end=None,rot=(0,0,0),moves=(),scales=(),obj=None,cmd=None,group=None):
  assert name in CAT['keys'][str(self.n)],name
  end=min(self.frames,int(end or self.frames))
  assert start<end and (stop is None or start<=stop<=end),(name,start,stop,end)
  tr=[track(start,start,who,point,offset)]+[track(*k) for k in moves]
  sc=[scale(start,start,size)]+[scale(*k) for k in scales]
  anchor={k:tr[0][k] for k in ('kind','node','offset','side_param','ref')}
  self.sets.append(dict(pack=name,start=start,end=end,stop=stop,group=group or len(self.sets)+1,
     conditions=dict(target_size=63,side=1),anchor=anchor,track=tr,scale=sc,rotate_deg=vector(rot),
     source_object=obj or name,commands=cmd or []))
 def shot(self,a,b,eye,aim,fov=45,ease=2):
  self.cameras.append(keyframe(a,b,command=47,size=63,ease=ease,eye=list(eye),target=list(aim),fov=fov,rel=0))
 def screenkey(self,a,b,command,v):
  self.screen.append(keyframe(a,b,command=command,size=0,i0=0,i1=0,v=list(v)))
 def flash(self,t,color=(1,1,1),amount=.10,tail=6):
  self.screenkey(t,t,337,[amount,*color]);self.screenkey(t+1,t+tail,337,[0,*color])
 def dim(self,start,on,off,end,rgb=(.03,.025,.08),alpha=.32):
  self.screenkey(start,on,333,[*rgb,alpha]);self.screenkey(off,end,333,[*rgb,0]);self.screenkey(end+1,end+1,341,[0,0,0,0])
 def cue(self,t,name,who):
  self.sounds.append(dict(start=t,end=t+1,target=who,command='Audio/PostEventAtObject',selected=True,args=dict(EventName=name)))
 def write(self,user,hits,notes='',hide=None,spread=False):
  path=D/'deliver/keys'/f'move-{self.num}';path.mkdir(parents=True,exist_ok=True)

  assert self.cameras and self.sounds and self.sets
  shots=dict(cameras=sorted(self.cameras,key=lambda c:c['from']),screen=sorted(self.screen,key=lambda c:c['from']))
  dump(path/'shots.json',shots)
  pp=dict(script=self.filename,frame_rate=60,sets=sorted(self.sets,key=lambda c:c['start']))
  dump(path/'placements.json',pp)
  shutil.copyfile(D/f'work/baked/{self.n}.bin',path/'ptcl.bin')
