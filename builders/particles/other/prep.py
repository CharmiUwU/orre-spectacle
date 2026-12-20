"""Extract every directly referenced Scarlet particle and all eight of Z-A's 0920 sets; verify paths by FNV-1a."""
from pathlib import Path
import sys, collections, hashlib
sys.path.insert(0,str(Path(__file__).resolve().parent))
from scan import *
import vfxb,textures,prims
scope='ew0851_00 ew0860_1 ew0865_1 ew0888_1 ew0906_1 ew0907_1 ew0911_1 ew0920'.split()
def allrows():
 for key in scope:
  n=int(key[2:6]);game='za-upd' if n==920 else 'scarlet-upd'
  if n==920:
   names=['ik_effect/data/battle/ew09/ew0920/ew0920_'+k+'.ptcl' for k in ['charge','charge2','muzzle','muzzle2','wind','bullet','impact','end']]
   names.append('ik_effect/data/battle/cmn/ready/cmn_ready_foot_tp15_01.ptcl')
  else:
   raw=[(D/'work/scripts'/(key+f'_{side}.trsot')).read_bytes() for side in (0,1)]
   names=sorted(set(s.decode() for d in raw for s in re.findall(rb'[a-zA-Z0-9_./-]+\.ptcl',d)))
  yield n,game,names
def emitters(e):
 yield e
 for kid in e['children']:yield from emitters(kid)
def prep():
 index=collections.defaultdict(list)
 variants=collections.defaultdict(set)
 files={};missing=[];keys={}
 archives={}
 for n,s,paths in allrows():
  if s not in archives:archives[s]=archive(s)
  fs=archives[s]
  keys[n]=[]
  for path in paths:
   name=Path(path).stem
   d,info=read(fs,path,s)
   if not d:missing.append((n,path));continue
   assert len(name)<48 and name not in files
   info['fnv1a64']=hex(trpfs.fnv1a64(path))
   files[name]=info
   keys[n].append(name)
   (D/'work/vfxb'/(name+'.vfxb')).write_bytes(d)
   vv=vfxb.load(d);meshes=prims.load_all(d)
   ee=[x for a in vv['sets'] for top in a['emitters'] for x in emitters(top)]
   tids={sm['texture_id'] for e in ee for sm in e['samplers']}-{2**64-1}
   mids={e['particle']['primitive_id'] for e in ee}-{2**64-1}
   tt={t['name']:t for t in textures.brtis(vv['bntx'])} if vv['bntx'] else {}
   for tid,tn in vv['textures'].items():
    if tn in tt:
     t=tt[tn]
     index[tid].append([name,tn])
     variants[tid].add((tn,t['w'],t['h'],t['swizzle'],hashlib.sha256(t['mip0']).hexdigest()))
   info.update(version=vv['version'],sets=[a['name'] for a in vv['sets']],emitters=len(ee),meshes=len(meshes),tids=sorted(tids),mids=sorted(mids),no_mesh=sorted(mids-set(meshes)),tex=len(tt),tex_count=len(vv['textures']))
   if info['no_mesh']:missing.append((n,path,'mesh',info['no_mesh']))
  print(n,keys[n],flush=True)
 absent={n:[f'{t:x}' for t in i.get('tids',[]) if t not in index] for n,i in files.items()}
 absent={n:a for n,a in absent.items() if a}
 print('missing',missing,'absent',absent,'textures',len(index),'variants',[(t,len(v)) for t,v in variants.items() if len(v)>1][:12])
 json.dump(dict(keys=keys,files=files,missing=missing,absent=absent),open(D/'work/catalog.json','w'),indent=1)
 json.dump({f'{tid:x}':v for tid,v in index.items()},open(D/'work/texindex.json','w'))
if __name__=='__main__':prep()
