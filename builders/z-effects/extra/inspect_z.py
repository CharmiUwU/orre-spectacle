from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import *
from bakeassets import read_matc
def dump():
 (W/'resources').mkdir(exist_ok=True)
 (W/'spbd').mkdir(exist_ok=True)
 wanted=collections.defaultdict(set); allsets={}
 for i in SCRIPTS:
  length,recs=selected(i)
  for r in recs:
   if r.command==0x86:wanted[r.i(0)].add(0x32)
   if r.command==0x85:
    wanted[r.i(0)].add(0x45)
    wanted[r.i(1)].add(0x58)
   if r.command==0x10:
    for j in (1,2,3,4):wanted[r.i(j)].add(0x10)
   if r.command in (0x32,0x45,0x58,0xf,0x29,0x2a,0x2b):
    if r.command!=0xf:wanted[r.i(0)].add(r.command)
    if r.command in (0xf,0x29,0x2a,0x2b): wanted[r.i(1)].add(r.command)
 with rom3ds.Rom3DS(str(ROM)) as rom:
  g=rom.garc('/a/0/8/7')
  for i in sorted(wanted):
   data=g.get_entry(i); item=W/'resources'/('%04d.bin'%i)
   if not item.exists() or item.read_bytes()!=data:item.write_bytes(data)
   if 0x32 in wanted[i]:
    dst=W/'spbd'/item.name
    if not dst.exists():dst.write_bytes(data)
    try:
     sets=spbd.read_spbd(data)['sets']
     assert len(sets)==1
     allsets[i]=sets[0]
    except Exception as e:print(i,'failed to read',e)
 print(len(wanted),'assets',len(allsets),'SPBD')
 ems=[e for s in allsets.values() for e in s['emitters']]
 print('max emitters',max(len(s['emitters']) for s in allsets.values()))
 print('particles',len(ems),'max runs',max((sum(r.command==0x32 for r in selected(i)[1]),i) for i in seqs()))
 for k in ['type','child_flag','mesh','billboard','vtx_mode','colour_combiner','zbuf','volume','blend']:
  print(k,collections.Counter(e.get(k) for e in ems))
 print('fmt',collections.Counter(t['format'] for e in ems for t in e['tex'] if t))
 print('camera magic',collections.Counter(asset(i)[:4].hex() for i,flags in wanted.items() if 0x29 in flags or 0x2a in flags))
 (W/'resources.json').write_text(json.dumps({i:sorted(v) for i,v in wanted.items()},indent=1))
if __name__=='__main__':dump()
