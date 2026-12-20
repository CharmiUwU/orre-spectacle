"""Local Scarlet TRTimeline FlatBuffers. Preserve all command arguments and group conditions."""
import hashlib
from fb import T
def arg(p):
 kind=p.sc(1,'B')
 value=p.table(2)
 if kind==1:return value.sc(0,'i')
 if kind==2:return value.sc(0,'f',0.)
 if kind==3:return bool(value.sc(0,'B'))
 if kind==4:return value.str(0) or ''
 if kind==5:return list(value.scs(0,'fff',(0.,0.,0.)))
 raise ValueError(kind)
# The actor shown is the player in a standard trainer battle. The runtime
# mirrors the opposite camera and routes spreading moves through its target.
def select(cond):
 defaults={
  "Mode":{"Trainer","NoRaid","NoNushi","NoDanBoss"},
  "Rule":{"Single","NoDouble"},
  "SelfOther":{"Self"},"Camera":{"BattleCamera"},
  "PokeSizeCategory":{who+size for who in ('Atk','Def') for size in ('SizeM','NoSizeS','NoSizeL','NoSizeLL')},
  "PokeNushi":{"DefNoNushi","AtkNoNushi"},"PokeRare":{"Poke1NoRare"},
  "DanBoss":{who+'NoDan'+kind for who in ('Atk','Def') for kind in ('Car','Poke')},
  "PokeAnimeState":{"Poke2Ground","Poke1Ground"},"TargetMulti":{"DEF01"},
  "TargetPosition":{"AttackerForward","DefenderForward"}
 }
 return all(v in defaults.get(k,()) for k,v in cond.items())
def decode(n,path,buf):
 root=T.root(buf)
 cmds=[]; groups=[]
 for gindex,g in enumerate(root.vtables(0)):
  name=g.str(0)
  conditions=[(p.str(0),p.str(1)) for p in g.vtables(3)]
  conditions={k:v for k,v in conditions if v not in ('None','',None)}
  groups.append(dict(index=gindex,name=name,conditions=conditions,selected=select(conditions)))
  for ti,track in enumerate(g.vtables(2)):
   for ci,c in enumerate(track.vtables(2)):
    args={p.str(0):arg(p) for p in c.vtables(9)}
    cmd=dict(group=gindex,selected=select(conditions),owner=name,track=track.str(0),target=c.str(0),command=c.str(1),
        start=c.sc(2,'i'),end=c.sc(3,'i'),flag=c.sc(4,'B'),flag2=c.sc(5,'B'),args=args)
    cmds.append(cmd)
 return dict(national=n,script=path,sha256=hashlib.sha256(buf).hexdigest(),
        frames=root.sc(1,'i'),cue=root.sc(3,'i'),flag=root.sc(4,'B'),groups=groups,events=cmds)

def who(x):
 if x.startswith('ATK'):return 0
 if x.startswith('DEF'):return 1
 return None
def motion(d):
 out=[]
 for c in sorted(d['events'],key=lambda c:(c['start'],c['end'])):
  if not c['selected']:continue
  i=who(c['target'])
  if i is None:continue
  a=c['args'];cmd=c['command']
  r=dict(who=i,start=c['start'],end=c['end'],ease=a.get('EasingType',0))
  if cmd=='GameObject/SetTranslation':
   xyz=[round(x*100.,4) for x in a['Translation']]
   ref=who(a['Target'])
   if ref is not None:r['ref']=ref
   if a['Node']=='eff_front01':
    xyz[1]+=60.
    xyz[2]+=32.
   elif a['Node']=='eff_overhead01':
    xyz[1]+=120.
   r.update(kind='offset',xyz=xyz)
  elif cmd=='Title/Battle/ResetPosition':
   r.update(kind='offset',xyz=[0.,0.,0.],ref=i)
  elif cmd=='GameObject/SetRotation':
   r.update(kind='rotation',xyz=a['Rotation'],relative=a['isRelative'])
  elif cmd=='GameObject/SetScale':
   r.update(kind='scale',xyz=[round(x,5) for x in a['Scale']])
  elif cmd=='Title/Battle/AttackMotion':
   r.update(kind='attack',motion=a['MotionType'])
  elif cmd=='Animation/SetTrigger' and a['Trigger']=='damage_trigger':
   r.update(kind='hit')
  else:continue
  out.append(r)
 return out
def convert(n,d):
 return dict(national=n,events=motion(d),frames=d['frames'])

def active(d):
 return sorted([c for c in d['events'] if c['selected']],key=lambda c:c['start'])
def refactor(name):
 if name.startswith('ATK'):return 0
 if name.startswith('DEF'):return 1
 return None
def triggers(q):
 return sorted(set(c['start'] for c in q if c['args'].get('Trigger')=='damage_trigger' and refactor(c['target'])==1))

def read(fs,key,stem):
 path=f'effect/battle_ew/{stem[:6]}/{stem}.trtml'
 data=fs.read(path)
 if not data:raise ValueError(f'Missing Scarlet update script {path}')
 return decode(key,stem,data)

def vector(x):return list(x) if type(x) in (tuple,list) else [x]*3

class Actors:
 def __init__(self,n):self.data=dict(national=n,events=[])
 def add(self,kind,a,b,who=0,ease=0,**kw):
  self.data['events'].append(dict(who=who,start=a,end=b,kind=kind,ease=ease,**kw))
 def offset(self,a,b,xyz,ref=0,ease=3):self.add('offset',a,b,xyz=xyz,ref=ref,ease=ease)
 def scale(self,a,b,size):self.add('scale',a,b,xyz=vector(size),ease=3)
 def hit(self,t):self.add('hit',t,t+1,who=1)
 def attack(self,t):self.add('attack',t,t+50,motion=1)

def population(fs):
 scripts=[read(fs,860,f'ew0860_{i}') for i in range(1,11)]
 actors=Actors(860);actors.attack(0)
 actors.offset(8,25,[0,0,-54],ease=2);actors.offset(26,49,[0,108,445],ease=1)
 actors.offset(49,70,[0,0,192],1,ease=2)
 actors.scale(18,27,[1.06,.89,1.06]);actors.scale(27,42,[.96,1.04,.96]);actors.scale(58,70,1)
 # Keep the event delta from each source's contact to the next flinch. The original
 # engine callbacks are separate. XD's inherited script dispatches once, at startup.
 hits=[]
 for j,(script,t) in enumerate(zip(scripts,[71,84,96,108,119,130,140,150,160,173])):
  q=active(script)
  a=next(e['start'] for e in q if e['command']=='Particle/Emit')
  h=triggers(q)[0]+t-a
  hits.append(h);actors.hit(h)
  sign=1 if j%2 else -1
  # Reach the defender on the hit cue and recoil during each short rest.
  actors.offset(t,h,[sign*14,3,139],1,ease=1)
  if j<9:
   actors.offset(h,t+10,[sign*35,21,216],1,ease=2)
  if j in (3,7):actors.attack(t-16)
 actors.offset(180,192,[0,106,591],0,ease=2);actors.offset(192,209,[0,0,0])
 return actors.data

def dive(fs):
 scripts=[read(fs,865,f'ew0865_{i}') for i in range(1,4)]
 actors=Actors(865)
 actors.offset(10,22,[0,-32,0]);actors.scale(14,23,.04)
 for j,(script,offset) in enumerate(zip(scripts,[0,66,132])):
  q=active(script)
  h=triggers(q)[0]+offset;actors.hit(h)
  lx=(-112,106,-76)[j];lz=(233,246,217)[j]
  actors.attack(20+offset)
  actors.offset(26+offset,27+offset,[lx,-36,lz],1)
  actors.offset(39+offset,56+offset,[lx,99,lz],1,ease=2)
  actors.scale(38+offset,50+offset,1)
  actors.offset(56+offset,82+offset,[lx*.11,0,148],1,ease=1)
  if j<2:
   actors.offset(83+offset,90+offset,[lx*.11,-37,165],1)
   actors.scale(84+offset,90+offset,.04)
 actors.offset(236,253,[0,-31,182],1);actors.scale(242,257,.04)
 actors.offset(262,264,[0,-31,0]);actors.scale(276,292,1)
 actors.offset(276,292,[0,0,0])
 return actors.data

def track(fs,key,stem):
 if key==860:return population(fs)
 if key==865:return dive(fs)
 data=read(fs,key,stem)
 if key not in (851,906,907,30906):return convert(key,data)
 q=active(data)
 t=next(e['start'] for e in q if e['command']=='Title/Battle/AttackMotion' and refactor(e['target'])==0)
 actor=Actors(key)
 actor.add('attack',t,t+50,motion=3)
 for h in triggers(q):actor.hit(h)
 return actor.data
