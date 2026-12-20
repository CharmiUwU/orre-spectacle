"""ZA 0920. Use the two supplied moves at charge, trigger the original bullet and sound banks at shoot."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from key import *
def build():
 s=Scene(920,['ew0920'],189)
 root=s.scripts[0]
 cue=next(c for c in root['events'] if c['command']=='Title/Bullet/Shoot')
 assert cue['args']['BulletID']==321 and cue['args']['OverwriteWazaID']==1920
 fire=cue['start'];hit=fire+24
 first={q['target']:q['start'] for q in root['events'] if q['command']=='Particle/Emit'}
 stops={q['target']:q['start'] for q in root['events'] if q['command']=='Particle/Stop'}
 for k,point,offset,size in [
   ('ready',0,(0,2,0),86),('ew0920_charge2',8,(0,0,0),58),('ew0920_charge',6,(0,5,64),48),
   ('ew0920_muzzle',6,(0,5,80),56),('ew0920_muzzle2',6,(0,5,105),65),('ew0920_wind',6,(0,5,210),75)]:
  a,b=first[k],stops[k]
  s.place('cmn_ready_foot_tp15_01' if k=='ready' else k,a,point=point,offset=offset,size=size,stop=b,end=b+46,obj=k,
    scales=[(b+14,b+38,.01)] if k=='ew0920_charge' else ())
 # The mixed scene has no field projectile controller. Keep the VFXB cylinder's head anchored
 # to the moving endpoint. The tail is 1.0 m behind the endpoint and grows across the gap.
 s.place('ew0920_bullet',fire,0,6,(0,5,100),[50,50,96],stop=116,end=126,group=0x5007,
   moves=[(fire,hit,1,1,(0,0,6))],scales=[(115,126,[.01,.01,96])])
 s.place('ew0920_impact',hit,1,1,(0,0,24),78,stop=hit+4,end=hit+56)
 s.place('ew0920_end',116,1,1,(0,0,6),[50,50,96],stop=143,end=148,group=0x5009)
 s.shot(0,0,(420,200,943),(0,84,1370),44)
 s.shot(6,56,(310,125,945),(0,82,1340),42)
 s.shot(58,70,(420,105,850),(0,95,1230),47)
 s.shot(71,71,(1060,350,1210),(0,100,730),50)
 s.shot(72,87,(980,245,840),(0,99,565),50)
 s.shot(88,88,(405,196,460),(0,77,65),48)
 s.shot(90,93,(456,225,494),(0,72,62),49,1)
 s.shot(94,116,(429,191,488),(0,84,54),48)
 s.shot(116,166,(548,190,455),(0,77,66),45)
 s.dim(0,36,118,154,(.05,.02,.13),.38)
 s.flash(fire,(.63,.75,1),.12,6);s.flash(hit,(1,.69,.94),.18,8)
 # No Audio/PostEvent records in the Legends field timeline. Use matching move IDs
 # in PM_SKILLS and align them to source animation, muzzle and bullet contact.
 for t,i,who in [(10,1,'ATK'),(30,3,'ATK'),(fire,4,'ATK'),(hit,5,'DEF')]:
  s.cue(t,f'PLAY_EW0920_{i:02d}',who)
 s.write(10,[hit],'Z-A ew0920. All 8 move VFXB sets and shared ready effect. Exact charge triggers and frame 66 projectile spawn. Rebuilt travel and contact over the XD field. Timed four PM_SKILLS events to the animation because the Z-A scene uses external audio cues. Camera, exposure, emitter radius and locator offsets adapted to XD.')
if __name__=='__main__':build()
