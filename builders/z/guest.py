"""Extend ZDNC v2 with the visible trainer actions in the attack scripts."""
from dance import *
# National, first retrace, first hidden retrace, script's cA1 motion.
# The Catastropika and Eevee closeups cut to the partner before c9B.
GUESTS=[
 (658,0,136,1269),(658,352,412,1270),(702,0,206,1256),
 (701,730,772,1259),(700,0,110,1277),(700,414,478,1278),
 (696,0,82,1293),(696,422,470,1294),(697,1074,1140,1253),
 (698,756,828,1289),(699,0,60,1263),(719,0,120,1281),
 (719,780,1040,1282),(726,0,148,1242),(726,1024,1110,1244),(727,968,1022,1247)
]
def main(out):
 base=(out/'trainer-z.bin').read_bytes()
 assert struct.unpack_from('<4sII',base)==(b'ZDNC',2,35)
 bones,ar=data()
 report=[]
 tmp=out/'trainer-z3.bin.tmp'
 with tmp.open('wb') as f:
  f.write(struct.pack('<4sII',b'ZDNC',3,35+len(GUESTS)))
  f.write(base[12:])
  for nat,start,end,key in GUESTS:
   script=SPECIAL[nat][0]+1
   q,r=take(bones,ar,key,end-start)
   f.write(struct.pack('<5I',nat,script,key,end-start,start))
   for name in ('michael','wes'):
    m,stats=adapt(name,q,r)
    f.write(m.astype('<f4').tobytes())
    report.append(dict(move=nat,script=script,clip=key,first=start,end=end,name=name,**stats))
    print(nat,key,name,round(stats['worst_deg'],2),stats['step_at'],flush=True)
 tmp.replace(out/'trainer-z3.bin')
 (out/'guest-report.json').write_text(json.dumps(report,indent=2))
 print(hashlib.sha256((out/'trainer-z3.bin').read_bytes()).hexdigest())
