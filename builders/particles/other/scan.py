"""Locate the selected multi-stage Scarlet and Z-A scripts."""
from pathlib import Path
import sys,json,re,hashlib,os
D=Path(os.environ['ORRE_RUN'])/'ordinary/other'
B=Path(__file__).resolve().parents[2]
sys.path.extend(str(B/f) for f in ('motion','gmax-models'))
import trpfs, scarlet
rows={n:{'category':kind} for kind,ids in json.loads((B/'ordinary/kinds.json').read_text()).items() for n in ids}
def read(fs,path,s):
 raw=fs.read(path)
 if not raw:return None,None
 return raw,dict(name=Path(path).name,source=s,path=path)
def archive(s):
 return trpfs.FS(Path(os.environ[{'scarlet-upd':'ORRE_SCARLET','za-upd':'ORRE_ZA'}[s]])/'arc')
def extract():
 from prep import scope
 for f in ['work/baked','work/scripts','work/vfxb','deliver/events']:
  (D/f).mkdir(exist_ok=True,parents=True)
 sv=archive('scarlet-upd')
 for stem in scope:
  if stem=='ew0920':continue
  for side in (0,1):
   name=f'{stem}_{side}.trsot'
   (D/'work/scripts'/name).write_bytes(sv.read(f'effect/battle_ew/{stem[:6]}/{name}'))
 stems=['ew0851_00','ew0906_1','ew0906_poke_only_2','ew0907_2','ew0920']
 for prefix,count in [('ew0860',10),('ew0865',3),('ew0888',2),('ew0911_poke_only',2)]:
  stems.extend(f'{prefix}_{k+1}' for k in range(count))
 for stem in stems:
  n=int(stem[2:6])
  if n==920:
   evt=scarlet.decode(n,stem,archive('za-upd').read('ik_effect/data/battle/ew09/ew0920/ew0920.trtml'))
  else:evt=scarlet.read(sv,n,stem)
  evt['script']=stem+'.trtml'
  (D/'deliver/events'/(stem+'.json')).write_text(json.dumps(evt))
