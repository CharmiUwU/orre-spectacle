from pathlib import Path
import struct,sys
import os
R=Path(os.environ['ORRE_RUN'])
P=R/'max-7.bin'
focus='goldrush cuddle replenish steelsurge meltdown foamburst windrage snooze guard chistrike oneblow'.split()
def get(d,o,f):
 return struct.unpack_from('>'+f,d,o)
def name(d,o,n=48):return bytes(d[o:o+n]).split(b'\0')[0].decode()
class Pack:
 def __init__(self,path=P):
  d=self.d=bytearray(path.read_bytes())
  self.nk,self.ko,self.nt,self.to,self.po,self.ps=get(d,8,'6I')
  self.blobs={name(d,k,32):k for k in range(self.ko,self.ko+64*self.nk,64)}
  n,o=get(d,self.po+8,'II')
  self.keys={name(d,p,32):p for p in range(self.po+o,self.po+o+48*n,48)}
 def sets(self,key):
  n,o=get(self.d,self.keys[key]+32,'II')
  for i in range(n):
   off=self.po+o+80*i
   yield name(self.d,off),off
 def tracks(self,setoff):
  n=self.d[setoff+56]
  o=get(self.d,setoff+60,'I')[0]+self.po
  return [get(self.d,o+28*i,'hhBBBBfffhBBB3x') for i in range(n)]
 def scales(self,setoff):
  n=self.d[setoff+57]
  o=get(self.d,setoff+64,'I')[0]+self.po
  return [get(self.d,o+20*i,'hhfffB3x') for i in range(n)]
 def emitters(self,key):
  d=self.d
  bo=get(d,self.blobs[key]+32,'I')[0]
  if d[bo:bo+4]!=b'MPTC': return
  n,s,_,e,_,_,_,_,stride=get(d,bo+8,'9I')
  for i in range(n):
   so=bo+s+i*64
   fe,ne=get(d,so+48,'HH')
   for j in range(fe,fe+ne):
    eo=bo+e+stride*j
    yield name(d,so),name(d,eo,32),eo
if __name__=='__main__':
 p=Pack()
 d=p.d
 for k,v in p.keys.items():
  if not any(k.endswith('-'+n) or k.endswith('-'+n+'-shock') for n in (sys.argv[1:] or focus)):continue
  print('\n'+k)
  for pk,st in p.sets(k):
   a,b,stop,ts,skip=get(d,st+48,'hhhBB')
   print(' *' if skip else '  ',pk,a,b,stop,ts, ' '.join(f"{t[0]}..{t[1]} k{t[2]},n{t[3]}w{t[4]}p{t[5]} [{t[6]:g},{t[7]:g},{t[8]:g}]"+(' xgiant' if t[10] else '') for t in p.tracks(st)),p.scales(st) or '')
