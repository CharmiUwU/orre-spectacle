"""Source-synchronized battler motion in XD's bounded arena, two channels per tick.

Attack scripts can reset the field under a cut or run a Pokémon thousands of
centimetres through an isolated skybox. Preserve timing, relative directions,
charge, launch and contact within the actual 400 cm nominal XD stage.
"""
import numpy as np
from common import *

# Thirty Hz SESD cue time followed by x right, y up, z forward, yaw in degrees.
# A row starts on the original cue. Smoothly join swings and arcs with a
# shape-preserving Hermite tangent. Keep planted holds perfectly stationary.
def hermite(keys,ts):
 a=np.array(keys,dtype=float)
 t,v=a[:,0],a[:,1:]
 assert np.all(np.diff(t)>0)
 slope=np.diff(v,axis=0)/np.diff(t)[:,None]
 left,right=slope[:-1],slope[1:]
 m=np.zeros_like(v)
 numer=np.where(left*right>0,2*left*right,0.)
 m[1:-1]=np.divide(numer,left+right,out=np.zeros_like(numer),where=np.abs(left+right)>1e-8)
 i=np.clip(np.searchsorted(t,ts,side='right')-1,0,len(t)-2)
 dt=(t[i+1]-t[i])[:,None]
 u=np.clip((ts-t[i])[:,None]/dt,0.,1.)
 return v[i]+(v[i+1]-v[i])*u*u*(3.-2.*u)+dt*u*(1.-u)*((1.-u)*m[i]-u*m[i+1])


# Relative actor translations over their source intervals, in the 400 cm XD
# grid. 3DS movements through the floor, tunnels and sky can span metres.
CUES={
 378:{1:[(14,0,0,0,0),(18,0,68,0,0),(60,0,65,0,0),(89,0,71,0,-15),(98,0,5,0,10),(106,0,0,0,0)]},
 431:{0:[(26,0,0,0,0),(45,0,0,132,0),(48,0,0,259,0),(52,0,73,333,0),(55,0,172,359,0),(62,0,0,0,0)]},
 464:{1:[(100,0,0,0,0),(121,0,-105,0,0),(147,0,-105,0,0),(157,0,0,0,0)]},
 477:{1:[(44,0,0,0,0),(53,0,113,0,0),(72,0,104,0,0),(80,0,110,0,0),(90,0,0,0,0)]},
 481:{0:[(15,0,0,0,0),(16,0,0,20,0),(20,0,0,4,0),(24,0,0,0,0)]},
 498:{0:[(28,0,0,0,0),(39,0,21,313,0),(43,0,8,287,0),(56,0,0,0,0)]},
 537:{0:[(70,0,0,272,0),(76,0,9,235,0),(91,0,0,72,0),(101,0,0,0,0)]},
 547:{0:[(20,0,0,0,0),(25,15,36,0,10),(31,15,0,0,10),(40,15,0,0,10),
         (46,-25,38,0,-12),(50,-25,0,0,-12),(56,-36,24,0,-6),(62,-36,0,0,-6),
         (73,-36,0,0,-6),(79,25,47,0,10),(85,25,0,0,10),(91,4,36,0,3),(98,0,0,0,0)]},
 593:{0:[(20,0,0,0,0),(40,0,-36,0,0),(49,0,-112,0,0),(78,72,-78,307,-34),(89,92,19,327,-34),
         (108,94,18,330,-35),(125,89,-110,326,-35),(139,0,-55,0,0),(149,0,0,0,0)]},
 621:{0:[(80,0,0,0,0),(108,8,66,178,0),(120,8,43,200,0),(158,5,43,200,0),(164,0,66,150,0),(180,0,0,0,0)]},
 686:{0:[(7,0,0,0,0),(13,14,14,0,38),(18,0,0,0,0),(23,-17,17,0,-44),(29,0,0,0,0),(35,8,21,0,35),(45,0,0,0,0)]},
 507:{0:[(5,0,0,0,0),(9,0,50,30,0),(21,0,40,146,0),(30,0,5,192,0),
          (36,0,9,238,0),(39,0,53,302,0),(54,0,258,313,0),(55,0,0,0,0)],
      1:[(45,0,0,0,0),(52,0,280,0,0),(54,0,0,0,0)]},
 1040:{1:[(26,0,307,0,0),(36,0,268,0,91),(48,0,135,0,245),(58,0,0,0,360),(64,0,0,0,360),(64.1,0,0,0,0)],0:[(65,0,198,0,0),(78,0,29,0,0),(82,0,0,0,0)]}
}
def poses(i):
 from timing import meta
 total,recs=selected(i)
 samples=np.arange(total*2)*.5
 curve=np.zeros((len(samples),2,4))
 data=meta(i)[0]
 hit=data['hit']*.5 if data['target_motion']['kind'] else None
 for r in recs:
  if r.command==0x1a and r.i(0) in (0,1) and r.last>r.first:
   who=r.i(0);a,b=r.first,r.last
   active=(samples>=a)&(samples<=b)
   u=(samples[active]-a)/(b-a)
   amp=np.minimum(np.abs(np.array([r.f(1),r.f(2)])),24.)*.54
   curve[active,who,:2]+=(np.sin(2*np.pi*(samples[active]-a)/4.5)*(1-u))[:,None]*amp
 for who,keys in CUES.get(i,{}).items():
  active=samples>=keys[0][0]
  curve[active,who]+=hermite(keys,samples[active])
 if i in (378,445,531,547,686):
  # 06 is the relative turn over the listed frame range. Accumulate the
  # unwrapped deltas before normalizing, preserving every revolution.
  # Keep all translations, including Relic Song's authored jump accents.
  curve[:,:,3]=0.
  for r in recs:
   if r.command!=6 or r.i(0) not in (0,1):continue
   assert not r.f(1) and not r.f(3)
   u=np.clip((samples-r.first)/max(r.last-r.first,.5),0.,1.)
   if abs(r.f(2))<=180:u=u*u*(3.-2.*u)
   curve[:,r.i(0),3]+=u*r.f(2)
 if i==621:
  # Original target staggers face the successive portal punches.
  curve[:,1,3]+=hermite([(115,0),(120,90),(130,90),(135,-90),(145,-90),(150,0)],samples)[:,0]
 if hit:
  # A small recoil at contact, spring back while damage animation is live.
  u=np.maximum(0,(samples-hit)/4.5)
  impulse=u*np.exp(1.-u)
  curve[:,1,2]+=impulse*27.
  curve[:,1,1]+=impulse*6.
  curve[:,1,3]+=impulse*4.
 # End on the same coordinates the live actors will inherit. During a scene
 # reset use the last few source frames before the field returns.
 reset=min([r.first for r in recs if r.command in (3,4) and r.first>total*.83]+[total])
 u=np.clip((samples-(reset-10))/10.,0.,1.)
 if i in (378,445,531,547,686):
  # Completed turns are back at their exact original yaw. Multiplying a
  # whole revolution by the return ramp would turn it backwards.
  tail=curve[-1,:,3].copy()
  assert np.max(np.abs((tail+180.)%360.-180.))<4.01
  curve[:,:,3]-=(tail-360.*np.round(tail/360.))*(u*u*(3.-2.*u))[:,None]
  curve[:,:,:3]*=1.-(u*u*(3.-2.*u))[:,None,None]
 else:curve*=1.-(u*u*(3.-2.*u))[:,None,None]
 curve[:,:,3]=(curve[:,:,3]+180.)%360.-180.
 curve[-1]=0.
 assert np.isfinite(curve).all()
 return curve

def binary(curve):
 return curve.astype('>f4').tobytes() if np.any(curve) else b''
