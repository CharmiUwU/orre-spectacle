"""Build alternate target and reserve Scarlet effects, including the stage midpoint rays."""
import sys,os,json,copy,subprocess
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
os.environ['ORRE_RESERVE']='1'
R=Path(os.environ['ORRE_RUN'])/'ordinary/reserve'
R.mkdir(exist_ok=True,parents=True)
os.chdir(R)
subprocess.run([sys.executable,'-I','-B',here/'extract.py'],check=True)
import locate,shots,place,bake,textures,scarlet
def save(p,data):p.write_text(json.dumps(data))
def broom_setup(scene):
 # Each broom lands on a different vertical ray at battle center. DMPL's ground
 # reference is the user's feet with +Z toward its opponent on a 14 m stage.
 # Attach the flat-floor distance and retain all original physics and camera data.
 rays={x['target']:x['args']['RayStart'] for x in scene['events'] if x['selected'] and x['command']=='Physics/CastRay'}
 for x in scene['events']:
  if not x['selected']:continue
  if x['command']=='Title/Battle/SetCenterPosition':
   assert x['args']=={'CenterType':0}
   tx,_,tz=rays.get(x['target'],[0.,0.,0.])
   x['command']='GameObject/SetTranslation'
   x['args']={'Target':'ATK','Node':'origin','Translation':[tx,0.,7.+tz],'RayCast':True,'CenterType':0}
  elif 'CompositionCamera' in x['command'] and x['args']['Target']=='flash':
   x['args']['Target']='CenterPosition'

def process(n,d,dst,ally=False):
 dst.mkdir(parents=True,exist_ok=True)
 save(dst/'events.json',d)
 staging=copy.deepcopy(d)
 if n==882:broom_setup(staging)
 shots.save(staging,dst)
 old_read=place.read
 try:
  place.read=lambda k:staging
  if ally:place.SIDE['DEF02']=1
  records=place.uset(str(n),n)
 finally:
  place.read=old_read
  place.SIDE.pop('DEF02',None)
 if n==882:
  for item in records['sets']:
   item['center_reference']='Stage midpoint on a flat floor, 700 cm forward from ATK'
   item['ground_ray']=next((x['args'] for x in d['events'] if x['target']==item['source_object'] and x['command']=='Physics/CastRay'),None)
 save(dst/'placements.json',records)

for row in locate.plan:
 n=row['national']
 dst=R/'deliver'/str(n)
 stem=f'ew{n:04d}.trtml'
 d=scarlet.decode(n,stem,(R/'work/tr'/stem).read_bytes())
 process(n,d,dst)
 if n==913:
  for g in d['groups']:
   if g['conditions'].get('TargetMulti')=='DEF02':
    g['selected']=scarlet.select({k:v for k,v in g['conditions'].items() if k!='TargetMulti'})
  for e in d['events']:e['selected']=d['groups'][e['group']]['selected']
  process(n,d,dst/'ally',True)
 bake.bake(place.catalog['keys'][str(n)]['packs'],str(dst/'ptcl.bin'))
 textures._cache.clear()
subprocess.run([sys.executable,'-I','-B',here/'reserve_props.py'],check=True)
