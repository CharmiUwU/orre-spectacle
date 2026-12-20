"""Adapt shot exposure and emitter-size curves for the native XD renderer."""
from common import *
from math import sqrt
def adapt(data,i):
 b=bytearray(data)
 def u32(p):return struct.unpack_from('>I',b,p)[0]
 def f(p):return struct.unpack_from('>f',b,p)[0]
 def put(p,v):struct.pack_into('>f',b,p,v)
 nset,sets,_,emitters=struct.unpack_from('>4I',b,8)
 stats=collections.Counter()
 alpha_from_second_red=set()
 for k in range(nset):
  res,first,n=struct.unpack_from('>I2H',b,sets+k*64)
  for j in range(first,first+n):
   e=emitters+1024*j
   size=[f(e+0x100),f(e+0x104)]
   # Z effect track 17/18 carries absolute dimensions. MGFX was based on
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
   if i in BUILDS:continue
   # Broad continuous additive sprites stacked on a narrow 4:3 shot can
   # completely obscure the actor. Keep sparks bright and thin. Fade only
   # the large overlapping layers in the converted material.
   width=sqrt(abs(size[0]*size[1]))
   life=max(1,u32(e+0x44))
   overlap=life*f(e+0x40)/max(1,u32(e+0x38)+1)
   blend=b[e+0x24];bill=b[e+0x20]
   gain=1.
   # These programs use texture 1's red channel as a mask while texture
   # 0 still needs ordinary alpha. MPTC v1 shares the GX channel swap
   # across both slots. Repack that IA8 mask with I in A for this pass.
   # Without the mask the ring billboards draw as overlapping squares.
   if (res,j-first) in ((3757,1),(3762,1),(3697,2)):
    src,op,comb=struct.unpack_from('>3I',b,e+0x2c8)
    assert ((src>>20)&15,(op>>16)&7,(comb>>16)&15)==(4,2,1)
    assert b[e+0x3e0]==1 and not b[e+0x28]&2
    alpha_from_second_red.add(e)
    if res==3697:
     # The last Poison smoke puffs intersect the floor when the pool
     # fades, so lift this emitter by the radius of the smallest puff.
     put(e+0x6c,f(e+0x6c)+15.)
   if blend==1:
    area=min(1.,max(0.,(width-40.)/175.))
    density=min(1.,overlap/7.)
    gain=(1.-area*.6)*(.87-density*.30)
    if bill==2:gain=max(.53,gain)
   elif blend==0 and width>100 and overlap>2:
    gain=.83
   if res==3765:gain*=.74
   if res==3758:gain*=.73
   if i==987:
    if res in (4202,4203) and blend==2:gain*=.08
    if res in (4208,4209,4211,4213):gain*=.36 if blend!=2 else .10
   if res in (4074,4077) and blend==2:gain*=.045
   # Mew's first emitter is an opaque screen-wide mask. The XD viewport
   # exposes its square perimeter. Leave the rings, burst and stars.
   if res==4114 and j==first:gain*=.035
   if res==4095 and j-first in (0,4,5):gain*=.44
   if res==4093 and j-first in (4,5,6):gain*=.64
   # Camera-relative darkening masks and high-density impact clouds.
   gain*={3873:.06,4008:.12,4071:.035 if blend==2 else .55,3885:.2,3883:.59,3884:.64,3981:.55,3982:.73,
          4243:.66,4252:.65}.get(res,1.)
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
    assert a!=t and (c!=t or e in alpha_from_second_red)
   w,h,fmt,_,__,___,off=struct.unpack_from('>HHIBBHI',b,to+16*t)
   assert fmt==3 and off+2*w*h<=len(b)
   b[off:off+2*w*h:2]=b[off+1:off+2*w*h:2]
   stats['secondaryRedMasks']+=1
 return bytes(b),dict(stats)
