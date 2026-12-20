import sys, struct, os,json, collections
from pathlib import Path
HERE=Path.cwd()
LIB=Path(__file__).resolve().parents[2]
MSRC=LIB/'usum'
sys.path[1:1]=[str(MSRC),str(Path(os.environ['ORRE_SCRIPTS'])),str(LIB/'z'),str(LIB/'z-body'),str(LIB.parent)]
import sound_commands as sesd
MOVES={465: {'category': 'special'}, 593: {'category': 'special'}, 686: {'category': 'special'}, 466: {'category': 'special'}, 621: {'category': 'physical'}, 429: {'category': 'special'}, 449: {'category': 'special'}, 547: {'category': 'special'}, 665: {'category': 'physical'}, 464: {'category': 'status'}, 426: {'category': 'special'}, 443: {'category': 'physical'}, 378: {'category': 'special'}, 386: {'category': 'physical'}, 357: {'category': 'status'}, 358: {'category': 'physical'}, 363: {'category': 'physical'}, 373: {'category': 'status'}, 376: {'category': 'special'}, 377: {'category': 'status'}, 381: {'category': 'status'}, 382: {'category': 'status'}, 391: {'category': 'status'}, 431: {'category': 'physical'}, 445: {'category': 'status'}, 448: {'category': 'special'}, 456: {'category': 'status'}, 477: {'category': 'status'}, 481: {'category': 'special'}, 485: {'category': 'special'}, 498: {'category': 'physical'}, 507: {'category': 'physical'}, 516: {'category': 'status'}, 531: {'category': 'physical'}, 537: {'category': 'physical'}, 563: {'category': 'status'}, 569: {'category': 'status'}, 600: {'category': 'status'}, 617: {'category': 'special'}, 671: {'category': 'status'}, 672: {'category': 'status'}, 690: {'category': 'physical'}}
SCRIPTS=sorted([*MOVES,1040])
def read(i):
 p=HERE/'work/sesd'/('%04d.bin'%i)
 d=p.read_bytes()
 return d[:-4] if d.endswith(b'\xff'*4) else d
def sz():
 z={int(c,16):n for c,n in json.loads((Path(__file__).with_name('widths.json')).read_text()).items()}
 z.update({0x2b:72,0x80:20,0x83:20,0x50:72,0x3f:76,0x1b:4,0x10:28,0x18:76,0x93:80,0x9a:20,0x52:84,0xa2:8,0x70:16,0x57:20,0x88:44})
 return z
def ok(d,o,T):
 if o==len(d): return True
 if o+16>len(d): return False
 s,e,g,h,f,c=struct.unpack_from('<II4H',d,o)
 return s<=e<=T and g<=255 and h<=100 and f<=1 and c<=0xc0
def stats(z,d):
 T=struct.unpack_from('<I',d,12)[0]
 o=16; hist=[]
 while o<len(d):
  if not ok(d,o,T):return (hist,'bad',o)
  s,e,g,f,c=sesd.hdr(d,o)
  hist.append((o,c))
  if c not in z:return (hist,'missing',o)
  o+=16+z[c]
 return (hist,'ok' if o==len(d) else 'bad',o)
if __name__=='__main__':
 z=sz();z.update({int(k,16):int(v) for k,v in [a.split(':') for a in sys.argv[1:]]}); bad=collections.defaultdict(list)
 for i in SCRIPTS:
  d=read(i); h,st,o=stats(z,d)
  if st=='ok':continue
  bad[h[-1][1]].append((i,h,st,o))
 for c,l in bad.items():
  i,h,st,o=l[0]; d=read(i);T=struct.unpack_from('<I',d,12)[0]
  print('%02x'%c,len(l),i,st,hex(o),[('%04x'%p,'%02x'%cmd) for p,cmd in h[-4:]])
  for p,cmd in h[-3:]:
   poss=[]
   for k in range(0,212,4):
    a=p+16+k; b=a; n=0
    while b<len(d) and ok(d,b,T) and n<20:
     e=sesd.hdr(d,b)[-1]
     if e not in z:break
     n+=1
     b+=16+z[e]
    if n or a==len(d):poss.append((k,n if b!=len(d) else 99))
   print('%02x'%cmd, z.get(cmd),sorted(poss,key=lambda a:-a[1])[:5])
