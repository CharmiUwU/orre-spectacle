from survey import *
sys.path.append(str(Path(__file__).resolve().parents[1]/'max'))
import rec, numpy as np
def read(p,k,s,expr='.*'):
 d=p.d
 bo=get(d,p.blobs[k]+32,'I')[0]
 mo=get(d,bo+36,'I')[0]
 for pk,nm,o in p.emitters(k):
  if s and pk!=s:continue
  if not re.search(expr,nm):continue
  r=rec.unpack(d[o:o+0xbe0])
  m=r['mesh']; ms=''
  if m>=0:
   m0=bo+mo+32*m
   vn,ic,vo,co,io,hc,pid=get(d,m0,'7I')
   xyz=np.frombuffer(d,'>f4',vn*10,bo+vo).reshape(-1,10)[:,:3]
   ms=f"m{m}v{vn} {str(np.round(xyz.min(axis=0)*r['size'],1))}..{str(np.round(xyz.max(axis=0)*r['size'],1))}"
  else: ms='Q'+str(np.round(r['size'],2))
  print(nm,ms, 't',r['tex'],'c',r['custom'],'time', r['emit_start'],r['emit_duration'],r['life'], 'rate',round(r['rate'],2),'vol',r['volume'], 'R',np.round(r['radius'],1),'V',r['vel_dir_scale'], np.round(r['vel_dir'],1),r['vel_all'],'up',np.round(r['em_trans'],1),'G',np.round(r['gravity'],2))
  if len(sys.argv)>3 and sys.argv[3]=='all':
   for key,v in r.items():
    if key=='anim':
     for i in range(0,len(v),36):
      if v[i]<0:continue
      print('ea',v[i],v[i+4:i+4+4*int(v[i+2])])
    elif key=='curves':
     for i in range(0,len(v),32):
      if any(v[i:i+32]):print('c',i//32,v[i:i+32])
    elif v:print(key,v)
if __name__=='__main__':
 import re
 p=Pack()
 for k in p.keys:
  if not any(k.endswith('-'+n) or k.endswith('-'+n+'-shock') for n in (sys.argv[1].split(',') if len(sys.argv)>1 else focus)):continue
  allsets=[pk for pk,st in p.sets(k)]
  if k.endswith('-shock') and len(sys.argv)<3:allsets=[pk for pk in allsets if pk not in [pp for pp,_ in p.sets(k[:-6])]]
  for pk in dict.fromkeys(allsets):
   if len(sys.argv)>2 and not re.search(sys.argv[2],pk):continue
   print(k,pk)
   read(p,k,pk)
