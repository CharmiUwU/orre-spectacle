"""Read only the supplied Scarlet base and update files for the planned moves."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from locate import *
import vfxb,prims,textures
from collections import Counter, defaultdict
for d in ('work/tr','work/vfxb'):Path(d).mkdir(parents=True,exist_ok=True)
dirs=['scarlet-upd','scarlet']
fs={s:arc(s) for s in dirs}
def fetch(path):
 for s,u in fs.items():
  if u.has(path):
   data=u.read(path)
   if data:return data,dict(path=path,source=s,available=[a for a,f in fs.items() if f.has(path)],sha256=hashlib.sha256(data).hexdigest(),bytes=len(data))
 return None,None
keys={}
owners={}
missing=[]
index=defaultdict(list)
kinds=Counter()
files={}
def emitters(e):
 yield e
 for kid in e['children']:yield from emitters(kid)
for row in plan:
 k=row['national']; b=f'ew{k:04d}'; base='effect/battle_ew/'+b+'/'+b
 req=set(); templates={}
 for ext in ['_%d.trsot'%j for j in range(8)]+['.trsot','.trtml']:
  d,info=fetch(base+ext)
  if not d:continue
  Path('work/tr/'+b+ext).write_bytes(d)
  info['ptcl']=paths(d)
  req.update(info['ptcl']);templates[ext]=info
 keys[k]=dict(name=row['name'],templates=templates,packs=[])
 for path in sorted(req):
  name=Path(path).stem
  if len(name.encode())>47 or name in owners and owners[name]!=path:name=name[:36]+'_'+hashlib.sha1(path.encode()).hexdigest()[:8]
  assert not ('/' in name or '..' in name)
  if name in files:keys[k]['packs'].append(name);continue
  owners[name]=path
  d,info=fetch(path)
  if not d:missing.append([k,path,'file']);continue
  Path('work/vfxb/'+name+'.vfxb').write_bytes(d)
  info['key']=name
  keys[k]['packs'].append(name);files[name]=info
  try:
   v=vfxb.load(d); meshes=prims.load_all(d)
   ee=[q for s in v['sets'] for e in s['emitters'] for q in emitters(e)]
   tids={sm['texture_id'] for e in ee for sm in e['samplers']}-{2**64-1}
   mids={e['particle']['primitive_id'] for e in ee}-{2**64-1}
   tt=list(textures.brtis(v['bntx'])) if v['bntx'] else []
   kinds.update(t['type'] for t in tt)
   names={t['name'] for t in tt}
   for tid,tn in v['textures'].items():
    if tn in names:index[tid].append([name,tn])
   info.update(version=v['version'],sets=[s['name'] for s in v['sets']],emitters=len(ee),meshes=len(meshes),tids=sorted(tids),mids=sorted(mids),no_mesh=sorted(mids-set(meshes)),tex=len(tt),tex_count=len(v['textures']))
   if info['no_mesh']:missing.append([k,path,'mesh',info['no_mesh']])
  except Exception as ex:
   missing.append([k,path,repr(ex)]);info['error']=repr(ex)
   if k==834:import traceback;traceback.print_exc()
 if not keys[k]['packs']:missing.append([k,'no ptcl'])
 print(k,len(keys[k]['packs']),len(files),len(missing),flush=True)
 if k==834:
  json.dump(keys,open('work/keys_834.json','w'))
  json.dump({f'{tid:x}':l for tid,l in index.items()},open('work/texindex_834.json','w'))
absent={n:[f'{t:x}' for t in i.get('tids',[]) if t not in index] for n,i in files.items()}
absent={k:v for k,v in absent.items() if v}
print('kinds',kinds,'missing',len(missing),len(absent),'tex ids',len(index),'biggest',max(index) if index else None)
json.dump(dict(keys=keys,files=files,missing=missing,absent=absent,kinds=dict(kinds)),open('work/catalog.json','w'),indent=1)
json.dump({f'{tid:x}':l for tid,l in index.items()},open('work/texindex.json','w'))
