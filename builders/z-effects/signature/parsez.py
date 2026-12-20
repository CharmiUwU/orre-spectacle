"""Decode the Ultra Sun Z-power scripts with their own fixed-width command table."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from sizes import *
MAPPING={0:929, **{622+n:948+n//2 for n in range(36)}, 658:967,702:969,701:971,703:973,695:975,696:977,697:979,700:981,698:983,699:985,719:987,726:989,728:993,727:997,725:1003,724:1007,723:1011}
def load(i):
 d=read(i); z=sz()
 h,st,o=stats(z,d)
 assert st=='ok',(i,st,h[-2:])
 recs,err=sesd.parse(d,z)
 assert not err,err
 return struct.unpack_from('<I',d,12)[0],recs
def fmt(p):
 out=[]
 for o in range(0,len(p),4):
  i=struct.unpack_from('<i',p,o)[0]; f=struct.unpack_from('<f',p,o)[0]
  if -4096<=i<65536:out.append(str(i))
  elif 1e-6<abs(f)<1e6:out.append('%gf'%round(f,6))
  else:out.append('%08x'%(i&0xffffffff))
 return ' '.join(out)
if __name__=='__main__':
 W=HERE/'work'/'scripts';W.mkdir(exist_ok=True)
 totals=collections.Counter()
 for i in range(929,1012):
  t,recs=load(i);totals.update(x[4] for x in recs)
  lines=['%03d-%03d g%02d cond%02d %s%02x  %s'%(s,e,g&65535,g>>16,'*' if f else ' ',c,fmt(p)) for s,e,g,f,c,p in recs]
  (W/('%04d.txt'%i)).write_text('\n'.join(lines)+'\n')
  if any(c==0 for _,_,_,_,c,_ in recs):print('cmd 0',i,sum(c==0 for _,_,_,_,c,_ in recs))
 (HERE/'work'/'sizes.json').write_text(json.dumps({'%02x'%k:v for k,v in sorted(sz().items())},indent=1)+'\n')
 (HERE/'work'/'mapping.json').write_text(json.dumps(MAPPING,indent=1)+'\n')
 print({hex(k):v for k,v in sorted(totals.items())})
