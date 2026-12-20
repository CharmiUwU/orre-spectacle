"""Bake the owner-supplied game assets, independently of the runtime ZFX1 package."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import *
import material_rules as bakefix
import time,traceback
# The Mega-only parser used the length of Mega's longest material command strip.
# Z resources use 39+51 as well as 43+55 words. Use the header for every material.
def read_matc(d,o):
 assert d[o:o+4]==b'MATC'
 n1,n2=struct.unpack_from('<II',d,o+4)
 return {reg:val for reg,val,mask in gfmodel._read_pica_commands(d,o+12,n1+n2)}
spbd.read_matc=read_matc
bake.HERE=str(HERE/'tools')
def bakeparticles(i):
 t,recs=selected(i)
 sets=sorted(set(r.i(0) for r in recs if r.command==0x32))
 bake.RESOURCES=sets
 path=W/'particles'/('%04d.bin'%i)
 return bake.bake(str(path))
def model_list(i):
 t,recs=selected(i); out={}
 for k,r in enumerate(recs):
  if r.command!=0x45:continue
  if r.i(2) in (6,11) or r.i(0)==6047 or (r.i(0) in (6860,6861,6477) and r.first==r.last):continue # localized name texture or unused backdrop
  motions=[]
  for q in recs[k+1:]:
   if q.group&65535!=r.group&65535:continue
   if q.first>r.last or q.command in (0x45,0x47):break
   if q.command==0x58:motions.append(q.i(0))
  for mo in motions or [None]:
   out[(r.i(0),mo)]=None
 return list(out)
def bakemodels(i):
 d=W/'models'/('%04d'%i); d.mkdir(parents=True,exist_ok=True)
 textures,warns={},[]
 bs=[]
 for model,mo in model_list(i):
  pack=asset(model); motion=asset(mo) if mo else None
  try:
   name=megafx.model_pack(pack)[0][0][0]
   local={}
   bp=megafx.bake_part(name,pack,motion,local,warns)
   # Different cut-ins can refer to two different texture files with the
   # same material name. Keep their IDs distinct while sharing true repeats.
   units=[]
   for (token,ws,wt),pixeldata in local.items():
    key=(token,ws,wt)
    if key in textures and textures[key]!=pixeldata:
     key=(token+'#'+str(model),ws,wt)
    if key not in textures:textures[key]=pixeldata
    units.append(list(textures).index(key))
   for mat in bp['mats']:
    mat['units']=[(units[k],tc) for k,tc in mat['units']]
   blob=megafx.write_part(bp,0,0,0)
   label='%04d-%04d.bin'%(model,mo or 0)
   (d/label).write_bytes(blob)
   bs.append(dict(model=model,motion=mo,name=name,frames=bp['frames'],bones=bp['nbones'],loop=bp['loop'],mats=[m['m']['name'] for m in bp['mats']],batches=len(bp['batches']),verts=sum(b['count'] for b in bp['batches']),file=label))
  except Exception as err:
   print('ERROR model',i,model,mo,str(err),flush=True)
   raise
 texs=[]
 for n,((name,ws,wt),(w,h,rgba)) in enumerate(textures.items()):
  fn='T%03d.bin'%n;(d/fn).write_bytes(rgba)
  texs.append(dict(name=name,width=w,height=h,ws=ws,wt=wt,file=fn))
 (d/'parts.json').write_text(json.dumps(dict(parts=bs,textures=texs,warnings=warns),indent=1)+'\n')
 return len(bs),len(texs),len(warns)
if __name__=='__main__':
 (W/'particles').mkdir(exist_ok=True)
 todo=[929,957,948,960,967]+[i for i in seqs() if i not in [929,957,948,960,967]]
 if sys.argv[1:]:todo=list(map(int,sys.argv[1:]))
 for i in todo:
  tm=time.monotonic()
  print('bake',i,flush=True)
  print('ptcl',i,bakeparticles(i),flush=True)
  print('models',i,bakemodels(i),round(time.monotonic()-tm,2),flush=True)
