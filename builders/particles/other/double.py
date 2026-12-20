"""The two actual per-hit timelines for Twin Beam and Tachyon Cutter."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from key import *
def from_source(s,expected):
 d=s.scripts[0]
 q=compose.active(d)
 assert [a['start'] for a in q if a['command']=='Particle/Emit']==expected
 for e in q:
  if e['command'].startswith('Audio/'):
   s.cue(e['start'],e['args']['EventName'],'DEF' if 'hit' in e['target'] or 'blade' in e['target'] else 'ATK')
 t=compose.timeline(d,s.row)
 return t['user_motion']['frame'],t['hits']
def twin(second):
 s=Scene(888,[f'ew0888_{1+second}'],160 if second else 180,20888 if second else 888)
 a=10 if second else 30
 user,hits=from_source(s,[a,a,a+40,a+40,a+70,a+70,a+90])
 # Both emitters converge on the ranged attack locator while orbiting the actor.
 for j,angle in enumerate([-30,150]):
  s.place('ew0888_charge',a,0,0,(0,0,0),88,a+39+j,a+58,(0,angle,0),
          moves=[(a+1,a+40,0,6,(0,0,68))],scales=[(a+30,a+40,9)],group=0x6001+j,obj=f'charge_{j+1}')
 src=(0,0,68)
 s.place('ew0888_ball',a+40,0,6,src,92,a+106,a+128,scales=[(a+105,a+119,.01)],obj='ball01')
 s.place('ew0888_flash',a+40,0,6,src,90,end=a+115,obj='flash01')
 s.place('ew0888_muzzle',a+70,0,6,src,94,end=a+129,obj='muzzle01')
 s.place('ew0888_beam',a+70,0,6,src,[100,100,100],end=a+109,group=0x4006,obj='beam01')
 s.place('ew0888_hit',a+90,1,1,(0,0,28),108,obj='hit01')
 # Small changes in eyeline on the second hit keep the axis constant.
 s.shot(0,0,(430,198,984),(0,84,1372),48)
 s.shot(a,a+44,(322,142,1010),(0,88,1360),44)
 s.shot(a+51,a+69,(400,131,998),(0,89,1325),44)
 s.shot(a+70,a+70,(1100,318 if not second else 205,1120),(0,97,690),51)
 s.shot(a+71,a+87,(1015,213,904),(0,91,580),50)
 s.shot(a+88,a+88,(352,148,421),(0,80,46),44)
 s.shot(a+90,a+93,(386,180,445),(0,76,42),46,1)
 s.shot(a+95,a+142,(356,157,453),(0,71,43),44)
 s.dim(a,a+36,a+104,a+127,(.064,.02,.1),.26)
 s.flash(a+40,(.9,.67,1),.07);s.flash(a+90,(1,.71,.96),.11)
 s.write(user,hits,'Scarlet. Separate per-strike scripts selected by XD. Two 400 degree source charge orbits converge on the native battler. Beam length tracks actual target. Player camera adapted to 4:3. The first script ends at its non-Tera label.')
def cutter(second):
 s=Scene(911,[f'ew0911_poke_only_{1+second}'],140,20911 if second else 911)
 user,hits=from_source(s,[39,39,60,60,70])
 # Crossing cuts run through the target's front locator. Emissive horns use the
 # original components omitted by the generic species animation in this engine.
 for j,sign in enumerate((-1,1)):
  s.place('ew0911_horn_left' if j==0 else 'ew0911_horn_right',39,0,8,(sign*26,12,12),47,80,110,
          scales=[(39,46,65),(80,92,1)],obj='horn_left' if j==0 else 'horn_right')
  s.place('ew0911_brade_01',60,1,1,(sign*100,0,178),50,79,99,(10,180-sign*20,0),
          moves=[(61,90,1,1,(-sign*100,0,-372))],scales=[(61,74,112),(81,96,.01)],obj=f'blade_{1+j:02d}')
 s.place('ew0911_hit',70,1,1,(0,0,28),82,obj='hit')
 s.shot(0,0,(368,157,968),(0,85,1380),44)
 s.shot(10,48,(302,131,1005),(0,97,1370),42)
 s.shot(50,50,(304,254,497),(0,72,44),48)
 s.shot(50,60,(259,240,452),(0,80,42),46)
 s.shot(70,80,(213,179,372),(0,70,32),46)
 s.shot(85,132,(313,175,479),(0,78,31),45)
 s.dim(10,35,78,104,(.02,.05,.115),.27)
 s.flash(74,(.67,.87,1),.115)
 s.write(user,hits,'Scarlet. Two source crossing blades at 60, target flinch at 70, damage spark trails at 74. Non-Tera scene ends at 140. Source horn components use the closest XD head locators. Native second-strike timeline is separate.')
if __name__=='__main__':
 for i in range(2):twin(i);cutter(i)
