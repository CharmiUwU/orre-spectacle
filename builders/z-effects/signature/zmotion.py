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
CUES={
948:{
 0:[(75,0,0,0,0),(104,8,8,152,4),(105,-13,0,4,-5),(148,-10,6,75,2),(200,0,4,159,0),
 (206,6,7,163,0),(227,5,12,212,2),(242,0,6,254,0),(253,0,11,340,0),(263,0,12,362,0),(267,0,12,386,0),(300,-24,29,528,9)]},
949:{
 0:[(185,0,0,0,0),(194,15,15,172,6),(203,-5,26,299,-8)],
 1:[(221,0,0,0,0),(231,0,2,0,0),(241,10,74,48,17)]},
950:{
 0:[(33,0,0,0,0),(43,0,210,17,0),(64,0,40,95,0),(65,0,48,98,0),(111,0,234,165,0),
 (162,0,234,165,0),(184,0,200,185,0),(190,-35,168,199,-10),(202,-25,110,257,8),(205,0,36,327,0)]},
951:{
 1:[(211,0,0,0,0),(239,0,-6,0,-2),(289,0,-19,0,5)]},
952:{
 1:[(77,0,0,0,0),(82,0,-14,0,7),(83,0,80,0,3),(102,0,0,0,0),(108,0,-14,55,0)],
 0:[(97,0,102,222,0),(102,0,28,320,0),(108,0,-10,353,0),(218,0,0,0,0),(263,0,-10,0,0),(272,0,68,0,0)]},
953:{0:[(34,0,0,0,0),(37,0,53,8,-4),(39,0,114,15,0),(71,0,146,35,0),(100,0,126,98,0)]},
954:{0:[(235,0,0,0,0),(240,0,67,53,0),(260,0,155,253,0),(303,0,190,413,0)]},
955:{1:[(123,0,0,0,0),(157,0,7,10,-6),(202,0,10,12,8),(225,0,0,0,0)]},
956:{
 0:[(48,0,0,0,0),(74,0,32,115,0),(85,0,52,291,0),(92,0,45,332,0),(118,0,4,250,0),
    (133,63,4,292,0),(155,90,10,368,0),(186,21,7,316,0),(211,0,6,375,0),(217,0,0,380,0),(265,0,0,395,0)],
 1:[(102,0,0,0,0),(118,0,23,80,-7),(184,0,0,0,0),(211,0,87,0,4),(222,0,2,0,0)]},
958:{
 0:[(47,0,0,0,0),(51,38,45,83,-8),(67,0,0,184,0),(107,0,20,280,0)],
 1:[(143,0,0,0,0),(150,0,25,103,6),(162,-72,75,148,15),(171,0,0,0,0)]},
960:{0:[(106,0,0,0,0),(125,5,9,46,4),(135,0,24,202,0)]},
961:{1:[(102,0,0,0,0),(109,0,31,0,0),(126,0,59,0,0),(134,0,63,0,0),(144,73,122,0,31),
 (152,132,184,5,48),(153,-90,51,0,-15),(161,0,120,0,0),(168,-90,200,0,-26),(172,74,0,0,26),
 (181,0,119,0,0),(189,88,200,0,25),(215,0,130,0,0),(244,0,14,0,0)]},
962:{0:[(42,0,0,0,0),(59,0,173,0,0),(113,2,176,21,-5),(135,1,188,74,-1)]},
964:{1:[(194,0,0,0,0),(197,0,7,0,0),(205,0,15,0,0),(230,0,234,91,8)]},
965:{
 0:[(166,0,0,0,0),(170,0,0,201,0),(215,0,0,203,0),(218,0,4,251,0)],
 1:[(233,0,0,0,0),(256,0,104,162,8)]},
989:{0:[(120,-151,0,163,79),(142,-151,0,163,79),(168,145,0,173,79)]},
993:{0:[(401,0,0,0,0),(412,0,205,0,0),(542,0,205,0,0),(593,0,0,0,0)]},
1003:{1:[(238,0,0,0,0),(260,0,135,123,0),(279,0,0,0,0)]},
1007:{1:[(190,0,0,0,0),(212,0,135,123,0),(225,0,0,0,0)]}
}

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

def root_motion(clip,time):
 """The exported Origin and Waist channels may carry a jump or whole flight.
 Preserve the authored arc while reducing the largest excursions to fit XD."""
 mo=gfmotion.read_gfmotion(asset(clip))
 bones=mo['bones']
 t=np.minimum(time,float(mo['frames']))
 pos=np.zeros((len(time),3))
 for name in ('Origin','Waist'):
  if name not in bones:continue
  tracks=bones[name]['tracks']
  pos+=np.array([gfmotion.evaluate_timeline(ch,t,0.) for ch in tracks[6:9]]).T
 if clip==6521:
  # In the wide shots every attendant, locator and beam uses absolute
  # GFMotion coordinates. Preserve Eevee's actual landing and lift.
  natural=pos.copy()
  natural[:,1]=np.maximum(0.,natural[:,1]-12.)
  # The trainer player supplies the live perch through tick 205. At the
  # cut the next view begins at shoulder level and follows the drop.
  return natural
 # Remove the cut's starting position. Scale uniformly across all axes per
 # sequence interval. Keep a floor under XD's model, including on crouch keys.
 pos-=pos[:1].copy()
 span=np.maximum(np.ptp(pos,axis=0),1)
 factor=min(1.,160/span[0],230/span[1],285/span[2])
 pos*=factor
 pos[:,1]=np.maximum(-7.,pos[:,1])
 pos[:,2]=np.maximum(-126.,pos[:,2])
 return pos

def poses(i):
 total,recs=selected(i)
 if i in BUILDS:return np.empty((0,2,4))
 samples=np.arange(total*2)*.5
 curve=np.zeros((len(samples),2,4))
 hit=next((r.first for r in recs if r.command==0x74),None)
 clips=[(r.first,r.i(1)) for r in recs if r.command==15 and r.i(0)==0]
 for j,(first,clip) in enumerate(clips):
  last=clips[j+1][0] if j+1<len(clips) else total
  ts=samples[2*first:2*last]-first
  if len(ts):curve[2*first:2*last,0,:3]=root_motion(clip,ts)
 if i==983:
  # Four Tapus have their own Waist paths but share the same guardian.
  # The mean of those four offsets keeps the head seated on its neck
  # when the same national Z-move is used by any member of the quartet.
  route=next(r for r in recs if r.command==0x10)
  paths=[]
  for k in range(1,5):
   waist=gfmotion.read_gfmotion(asset(route.i(k)))['bones']['Waist']['tracks']
   paths.append(np.array([gfmotion.evaluate_timeline(ch,samples,0.) for ch in waist[6:9]]).T)
  curve[:,0,:3]=.42*np.mean(paths,axis=0)
  curve[:,0,1]=np.maximum(0.,curve[:,0,1]-45.)
  curve[samples>=444,0,2]+=400.
 if i==987:
  # Twilight Pikachu, the rainbow, and the clouds share the locator's
  # coordinate system. Use its position during the airborne section.
  import locators
  airborne=(samples>=60)&(samples<308)
  m=dict(entry=6732,motion=6748,motion_at=0,loop=0)
  p=locators.local(m,samples[airborne],'c00_spika_west',np.zeros(3))
  curve[airborne,0,:3]=p*.56-[0.,23.,0.]
 for who,keys in CUES.get(i,{}).items():
  active=samples>=keys[0][0]
  curve[active,who]=hermite(keys,samples[active])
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
 curve*=1.-(u*u*(3.-2.*u))[:,None,None]
 curve[-1]=0.
 assert np.isfinite(curve).all()
 return curve

def binary(curve):
 return curve.astype('>f4').tobytes() if np.any(curve) else b''
