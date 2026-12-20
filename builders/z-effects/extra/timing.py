"""Map Ultra Sun SESD action, sound and contact cues to XD's ordinary 60 Hz player."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))

from common import *
from functools import lru_cache

# Status moves have no HP tick. Let the battle script advance on their
# visible application cue, using the accompanying sound and VFX onsets.
APPLY={357:26,373:74,377:18,381:37,382:33,391:74,445:57,456:51,464:75,
       477:45,516:33,563:49,569:35,600:17,671:45,672:65}
UNARY={381,456,569}
SPREAD={377,445,464,485,547,563}

@lru_cache(None)
def meta(i):
 n=507 if i==1040 else i
 m=MOVES[n]
 if i==507:n=10507
 t,rs=selected(i)
 hp=next((r.first for r in rs if r.command==0x74),None)
 reactions=sorted({r.first for r in rs if r.command==0xe and r.i(0)==1 and r.i(1)==16})
 cues=sorted({r.first for r in rs if r.command==0x12 and r.i(0)==0})
 # The source sometimes plays a windup far ahead of the first reaction.
 # Keep the source damage cue separate from every visible damage flinch.
 special={507:53,1040:59,665:18}
 hit=APPLY.get(i,special.get(i,hp))
 assert hit is not None,(i,m)
 attack=cues[0] if cues else 0
 acts=[(2*f,2*f,2,0,1) for f in cues or [0]]
 dmg=m['category']!='status' and i!=507
 if dmg:
  if not reactions:reactions=[hit]
  acts.extend((2*f,2*f,2,1,2) for f in reactions)
 states=[1,1]; off={};hides=[]
 held=False
 for r in rs:
  f=2*r.first
  if r.first>=t:continue
  if r.command==0x13 and r.i(0)==0 and r.first>=attack:
   value=bool(r.f(1))
   if held==value:
    acts.append((f,f,3,0,int(value)));held=not value
  if r.command!=0xa or r.i(0) not in (0,1):continue
  who,vis=r.i(0),int(bool(r.i(1)))
  if states[who]==vis:continue
  states[who]=vis
  if not vis:off[who]=f
  else:hides.append({'who':who,'from':off.pop(who),'to':f})
  # The final eight ticks of the 3DS charge script are a scene reset.
  # Keep the archival visibility intervals in move.json. The game owns
  # the actual between-turn disappearance and restores on the landing.
  if not (i==507 and r.first==76 and vis):acts.append((f,f,1,who,vis))
 if held:acts.append((2*t-2,2*t-2,3,0,1))
 for who,start in off.items():hides.append({'who':who,'from':start,'to':2*t})
 acts.sort(key=lambda q:q[0])
 notes='Owner-supplied Ultra Sun GARC /a/0/8/8. '
 if i==507:notes+='Opening phase of Sky Drop, no damage. The target leaves the frame at the application cue. '
 elif i in APPLY:notes+='Status timing follows the visual application. '
 elif i==1040:notes+='The second turn uses its ground contact effect. Opening script 507 is keyed separately. '
 elif i==665:notes+='Ice Hammer lands on the ground burst before the delayed reaction. '
 else:notes+='HP timing follows SESD 0x74. Target reaction times are separate. '
 item=dict(national=n,key=f'move-{n}',source='usum',source_name=f'a/0/8/8 #{i}',script=i,zfx=20000+n,
           frames=t*2,hit=2*hit,hits=[2*hit],source_hp=None if hp is None else 2*hp,
           user_motion=dict(frame=2*attack,kind=m['category']),
           target_motion=dict(frame=2*reactions[0] if dmg else 0,kind='damage' if dmg else None),
           hide=hides,spread=n in SPREAD,self_only=n in UNARY,self=n in UNARY,
           attack_cues=[2*x for x in cues],reaction_cues=[2*x for x in reactions],notes=notes.strip())
 return item,b''.join(struct.pack('>HHIII',*a) for a in acts)
def actions(i):
 item,b=meta(i)
 return item['hit'],b
