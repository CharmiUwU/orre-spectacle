"""Adapt shot exposure and emitter-size curves for the native XD renderer."""
from common import *
from math import sqrt
def restrict_cells(b,pt=0):
 # The authored GX-compatible atlas has one mirrored tile. A stale table
 # of eight offsets is present even for non-atlas textures. Stepping
 # vertically by an odd number reverses a quadrant toward the two edges,
 # exposing a conspicuous square. Leave real multi-cell atlases intact.
 nset,sets,nem,emitters=struct.unpack_from('>4I',b,pt+8)
 changes=[]
 for k in range(nset):
  res,first,n=struct.unpack_from('>I2H',b,pt+sets+k*64)
  for j in range(first,first+n):
   e=pt+emitters+j*1024
   for t in range(2):
    if struct.unpack_from('>h',b,e+0x2a+2*t)[0]<0:continue
    s=e+0x240+t*0x40
    dx,dy,mode,cnt=b[s:s+4]
    if dx!=1 or dy!=1 or mode not in (1,2,4) or cnt<=1 or b[s+0x25]!=2:continue
    pat=b[s+0x2c:s+0x2c+min(cnt,16)]
    if not any(v&1 for v in pat):continue
    assert not pat[0]
    b[s+3]=1
    changes.append(dict(offset=s+3,source=res,emitter=j-first,texture=t,old=cnt,new=1))
 return changes

def fix_fire(b,shift):
 # The source package remains immutable. Physical and Special Fire share
 # the very same timeline, and only four mask-count bytes may differ.
 rows=[struct.unpack_from('>16I',b,32+64*j) for j in range(71)]
 fire=[r for r in rows if r[1]==957]
 assert [r[0] for r in fire]==[640,641] and fire[0][1:]==fire[1][1:]
 mo=fire[0][4]
 assert mo==41982784+shift
 pt=mo+struct.unpack_from('>I',b,mo+0x34)[0]
 assert b[pt:pt+4]==b'MPTC'
 changes=restrict_cells(b,pt)
 assert [q['offset']-shift for q in changes]==[43911875,43912899,43938499,43939523]
 assert [q['source'] for q in changes]==[3757,3757,3762,3762]
 assert all((q['texture'],q['old'],q['new'])==(0,8,1) for q in changes)
 return changes

def adapt(data,i):
 b=bytearray(data)
 def u32(p):return struct.unpack_from('>I',b,p)[0]
 def f(p):return struct.unpack_from('>f',b,p)[0]
 def put(p,v):struct.pack_into('>f',b,p,v)
 nset,sets,_,emitters=struct.unpack_from('>4I',b,8)
 stats=collections.Counter()
 changes=restrict_cells(b)
 if changes:stats["invalidMirrorPatterns"]=len(changes)
 alpha_from_second_red=set()
 for k in range(nset):
  res,first,n=struct.unpack_from('>I2H',b,sets+k*64)
  for j in range(first,first+n):
   e=emitters+1024*j
   size=[f(e+0x100),f(e+0x104)]
   # Ultra Sun effect track 17/18 carries absolute dimensions. MGFX was based on
   # Mega Evolution's relative tracks. Set multiplicand to unity per curve.
   q=u32(e+0x1ec)
   for _ in range(u32(e+0x1e8)):
    kind,_,__,count=struct.unpack_from('>4I',b,q)
    if kind in (17,18) and count:
     slot=kind-17
     size[slot]=max(abs(f(q+20+x*8)) for x in range(count))
     put(e+0x100+slot*4,1.)
     stats['absoluteSizeTracks']+=1
    q+=16+8*count
   # Broad continuous additive sprites stacked on a narrow 4:3 shot can
   # completely obscure the actor. Keep sparks bright and thin. Fade only
   # the large overlapping layers in the converted material.
   width=sqrt(abs(size[0]*size[1]))
   life=max(1,u32(e+0x44))
   overlap=life*f(e+0x40)/max(1,u32(e+0x38)+1)
   blend=b[e+0x24];bill=b[e+0x20]
   gain=1.
   # These shaders read the red channel of the second texture for
   # coverage and the first texture's own alpha in one PICA stage. MPTC
   # v1 shares a swap table, so store intensity in alpha on the IA8 mask.
   src,op,comb=struct.unpack_from('>3I',b,e+0x2c8)
   if ((src>>20)&15,(op>>16)&7)==(4,2) and not b[e+0x28]&2 and b[e+0x3e0] in (1,2):
    assert ((comb>>16)&15)==b[e+0x3e0]
    alpha_from_second_red.add(e)
   if blend==1:
    area=min(1.,max(0.,(width-40.)/175.))
    density=min(1.,overlap/7.)
    gain=(1.-area*.6)*(.87-density*.30)
    if bill==2:gain=max(.53,gain)
   elif blend==0 and width>100 and overlap>2:
    gain=.83
   if i==665 and blend==1:gain*=.57
   if res==3392:gain*=.46
   if res==2920:gain*=.67
   if gain<1.:
    put(e+0x1e0,f(e+0x1e0)*gain)
    stats['attenuatedEmitters']+=1
 if alpha_from_second_red:
  ntex,to=struct.unpack_from('>2I',b,24)
  for t in {struct.unpack_from('>h',b,e+0x2c)[0] for e in alpha_from_second_red}:
   assert 0<=t<ntex
   for ei in range(u32(16)):
    e=emitters+ei*1024
    a,c=struct.unpack_from('>2h',b,e+0x2a)
    # A primary use already drawing from red is unchanged.
    assert (a!=t or b[e+0x28]&2) and (c!=t or e in alpha_from_second_red)
   w,h,fmt,_,__,___,off=struct.unpack_from('>HHIBBHI',b,to+16*t)
   assert fmt==3 and off+2*w*h<=len(b)
   b[off:off+2*w*h:2]=b[off+1:off+2*w*h:2]
   stats['secondaryRedMasks']+=1
 return bytes(b),dict(stats)
