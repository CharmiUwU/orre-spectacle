"""Merge the source strike timelines into the two single-call XD attacks."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from key import *
class Actors:
 def __init__(self,s):self.data=dict(national=s.num,frames=s.frames,events=[])
 def add(self,kind,a,b,who=0,ease=0,**kw):
  self.data['events'].append(dict(who=who,start=a,end=b,kind=kind,ease=ease,**kw))
 def offset(self,a,b,xyz,ref=0,ease=3):self.add('offset',a,b,xyz=xyz,ref=ref,ease=ease)
 def scale(self,a,b,size):self.add('scale',a,b,xyz=vector(size),ease=3)
 def hit(self,t):self.add('hit',t,t+1,who=1)
 def attack(self,t):self.add('attack',t,t+50,motion=1)
 def save(self):
  self.data['events'].sort(key=lambda x:x['start'])
  dump(D/f'deliver/events/{self.data["national"]}.json',self.data)
def population():
 s=Scene(860,[f'ew0860_{i}' for i in range(1,11)],231)
 actors=Actors(s);actors.attack(0)
 actors.offset(8,25,[0,0,-54],ease=2);actors.offset(26,49,[0,108,445],ease=1)
 actors.offset(49,70,[0,0,192],1,ease=2)
 actors.scale(18,27,[1.06,.89,1.06]);actors.scale(27,42,[.96,1.04,.96]);actors.scale(58,70,1)
 # Keep the event delta from each source's contact to the next flinch. The original
 # engine callbacks are separate. XD's inherited script dispatches once, at startup.
 hits=[]
 for j,(script,t) in enumerate(zip(s.scripts,[71,84,96,108,119,130,140,150,160,173])):
  q=compose.active(script)
  a=next(e['start'] for e in q if e['command']=='Particle/Emit')
  h=compose.triggers(q)[0]+t-a
  hits.append(h);actors.hit(h)
  snd=next(e for e in q if e['command'].startswith('Audio/'))
  s.cue(t+snd['start']-a,snd['args']['EventName'],'DEF')
  sign=1 if j%2 else -1
  x=[0,-43,37,22,-39,32,-29,38,-31,0][j];y=[2,35,-16,42,1,30,-12,28,14,1][j]
  s.place('ew0860_hit',t,1,1,(x,y,36),92 if j<9 else 136,end=t+53,rot=(0,0,sign*14),obj=f'hit_{j+1}')
  # Reach the defender on the hit cue and recoil during each short rest.
  actors.offset(t,h,[sign*14,3,139],1,ease=1)
  if j<9:
   actors.offset(h,t+10,[sign*35,21,216],1,ease=2)
  if j in (3,7):actors.attack(t-16)
 actors.offset(180,192,[0,106,591],0,ease=2);actors.offset(192,209,[0,0,0])
 actors.save()
 s.shot(0,0,(393,162,936),(0,69,1350),45)
 s.shot(7,27,(343,127,962),(0,78,1360),44)
 s.shot(27,54,(845,256,1048),(0,130,805),53)
 s.shot(54,70,(573,242,382),(0,92,142),46)
 s.shot(72,162,(471,157,388),(0,89,107),44)
 s.shot(165,173,(376,172,414),(0,87,87),41)
 s.shot(174,180,(520,242,560),(0,86,141),48)
 s.shot(181,218,(783,326,1174),(0,88,415),48)
 s.flash(173,(1,.76,.47),.10,8)
 s.write(0,hits,'Scarlet. All ten distinct strike scripts interleaved into one call. Ten motion and impact cues with shortened rests and small lateral offsets. The battle retains its existing single resolution.')
def dive():
 s=Scene(865,[f'ew0865_{i}' for i in (1,2,3)],332)
 actors=Actors(s);hits=[];hide=[]
 def entry(t,x,z,who=1,sz=95):
  s.place('ew0865_in',t,who,0,(x,2,z),sz,stop=t+29,end=t+68,obj='in')
 def wake(t,x,z,who=1):
  s.place('ew0865_body',t,who,1,(x,0,z),74,stop=t+22,end=t+46,obj='body')
 entry(10,0,0,0,113);s.cue(10,'PLAY_EW0865_01','ATK')
 actors.offset(10,22,[0,-32,0]);actors.scale(14,23,.04)
 hide.append({'who':0,'from':23,'to':30})
 for j,(script,offset) in enumerate(zip(s.scripts,[0,66,132])):
  q=compose.active(script)
  sounds={e['start']:e['args']['EventName'] for e in q if e['command'].startswith('Audio/')}
  h=compose.triggers(q)[0]+offset;hits.append(h);actors.hit(h)
  lx=(-112,106,-76)[j];lz=(233,246,217)[j]
  actors.attack(20+offset)
  actors.offset(26+offset,27+offset,[lx,-36,lz],1)
  actors.offset(39+offset,56+offset,[lx,99,lz],1,ease=2)
  actors.scale(38+offset,50+offset,1)
  actors.offset(56+offset,82+offset,[lx*.11,0,148],1,ease=1)
  entry(38+offset,lx,lz);wake(41+offset,lx,lz)
  s.cue(38+offset,sounds[38],'DEF')
  s.place('ew0865_hit',80+offset,1,1,(0,0,32),108 if j<2 else 132,rot=(0,180,0),end=142+offset,obj='hit')
  s.cue(80+offset,sounds[80],'DEF')
  if j<2:
   actors.offset(83+offset,90+offset,[lx*.11,-37,165],1)
   actors.scale(84+offset,90+offset,.04)
   entry(84+offset,0,162,1,86);s.cue(84+offset,sounds[112],'DEF')
   hide.append({'who':0,'from':90+offset,'to':96+offset})
 actors.offset(236,253,[0,-31,182],1);actors.scale(242,257,.04)
 entry(244,0,182);s.cue(244,'PLAY_EW0865_01','DEF')
 actors.offset(262,264,[0,-31,0]);actors.scale(276,292,1)
 actors.offset(276,292,[0,0,0]);hide.append({'who':0,'from':257,'to':276})
 wake(284,0,0,0);entry(285,0,0,0);s.cue(285,'PLAY_EW0865_02','ATK')
 actors.save()
 s.shot(0,0,(356,187,974),(0,69,1370),45)
 s.shot(10,24,(402,281,961),(0,54,1360),46)
 s.shot(26,26,(540,228,468),(0,77,125),52)
 s.shot(29,60,(474,166,424),(-43,119,148),48)
 s.shot(60,86,(464,196,455),(0,86,104),48)
 s.shot(90,124,(480,180,512),(48,113,162),48)
 s.shot(125,151,(458,235,433),(0,85,96),46)
 s.shot(155,192,(430,149,443),(-23,117,132),48)
 s.shot(195,216,(422,201,457),(0,84,89),46)
 s.shot(217,246,(504,222,448),(0,84,117),47)
 s.shot(248,261,(960,366,1160),(0,88,710),52)
 s.shot(269,286,(513,205,951),(0,85,1308),47)
 s.shot(292,324,(485,202,958),(0,72,1358),44)
 s.flash(212,(.67,.91,1),.11)
 s.write(20,hits,'Scarlet. All three ground-state strikes combined into one single-use XD scene, shortening the return-to-home intervals between attacks. Dives and re-entry use native actor motion, source splash and body sets. Existing battle resolution retained.',hide=hide)
if __name__=='__main__':population();dive()
