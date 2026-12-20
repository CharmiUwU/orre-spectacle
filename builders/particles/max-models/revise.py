import sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
"""Rebuild the Max-only particle patch from the supplied 17b Sword pack.

The four G-Max shock files are complete MPTCs, including all the main sets.
Keep the base script (and therefore all its cue times), pull only the missing
signature sets from the variants into it. Keep the original variants intact.
"""
from check import *
from endings import endings
from root_motion import recover_roots
import copy, re, hashlib
from dataclasses import dataclass

def put(d,o,fmt,*v):struct.pack_into('>'+fmt,d,o,*v)
def aligned(d):
 d.extend(bytes((-len(d))%32))
 return len(d)
@dataclass
class Set:
 pk:str
 a:int
 b:int
 stop:int
 size:int
 skip:int
 tr:list
 sc:list
 rot:tuple
 def at(self,who,y,z,s,point=0,start=None,end=None,stop=-1,x=0):
  if start is not None:self.a=start
  if end is not None:self.b=end
  self.stop=stop
  self.tr=[(self.a,self.a,5,0,who,point,x,y,z,-1,0,0,self.size)]
  self.sc=[(self.a,self.a,s,s,s,self.size)]
 def glide(self,a,b,y,z,x=0):
  t=self.tr[0]
  self.tr.append((a,b,*t[2:6],x,y,z,-1,0,1,self.size))
 def scale(self,a,b,s):
  self.sc.append((a,b,s,s,s,self.size))
 def serial(self,pl,o):
  t=len(pl)
  for v in self.tr:pl.extend(struct.pack('>hhBBBBfffhBBB3x',*v))
  s=len(pl)
  for v in self.sc:pl.extend(struct.pack('>hhfffB3x',*v))
  put(pl,o,'48shhhBBBBHIIfff',self.pk.encode(), self.a,self.b,self.stop,self.size,self.skip,len(self.tr),len(self.sc),0,t,s,*self.rot)
def readset(p,pk,s):
 return Set(pk,*get(p.d,s+48,'hhhBB'),p.tracks(s),p.scales(s),get(p.d,s+68,'fff'))
def together(p,k):
 d=p.d; dst=p.blobs[k]; src=p.blobs[k+'-shock']
 bo,n=get(d,src+32,'II'); pos=aligned(d)
 d.extend(d[bo:bo+n])
 d[dst+32:dst+56]=d[src+32:src+56]
 put(d,dst+32,'I',pos)
 missing=set(pk for pk,i in p.sets(k))-set(pk for pk,i in p.sets(k+'-shock'))
 assert not missing,missing

def signature(p,k):
 wanted={'gmax-goldrush':'eg760_0052_df_last_koban','gmax-cuddle':'eg760_0133_ew538_mohumohu01','gmax-replenish':'eg760_0143_kinomi_down','gmax-foamburst':'eg765_0099_02_bubble01'}
 if k in ('gmax-voltcrash','max-electric','gmax-stunshock','gmax-oneblow','gmax-cannonade','max-rock','gmax-volcalith'):
  out=[]
  for pk,s in p.sets(k):
   if pk not in split_anchors:continue
   v=readset(p,pk,s)
   assert not v.size
   v.size=62
   out.append(placement(k,v))
  return out
 if k=='gmax-rapidflow':
  out=[]
  for pk,s in p.sets(k):
   if 'renda_hit' not in pk:continue
   v=readset(p,pk,s)
   for i,a in enumerate((250,290)):
    q=copy.deepcopy(v)
    rapid(q,a,i+1)
    out.append(q)
  return out
 if k=='gmax-fireball':
  out=[]
  for pk,s in p.sets(k):
   if not pk.endswith(('hit_bom01','rabbit')):continue
   v=readset(p,pk,s);v.size=62
   v.at(1,0,180 if pk.endswith('rabbit') else 0,5.3 if pk.endswith('rabbit') else 15.)
   out.append(v)
  return out
 if k not in wanted:return []
 together(p,k)
 v=next(readset(p,n,s) for n,s in p.sets(k+'-shock') if n==wanted[k])
 out=[]
 for giant in (False,True):
  q=copy.deepcopy(v);q.size=62 if giant else 63
  # Sword's side effect times are beyond the end of the main move. Cue them
  # during release / impact instead. Deliberately no unrelated second shocks.
  if k=='gmax-goldrush':
   q.at(1,1700 if giant else 235,0,5.8 if giant else 1.35,31,144,289)
   q.glide(144,189,520 if giant else 47,0)
   q.scale(145,162,9.1 if giant else 1.95)
  elif k=='gmax-cuddle':
   q.at(1,0,0,8.0 if giant else 1.55,31,151,289)
   q.scale(151,188,10.8 if giant else 2.26)
  elif k=='gmax-replenish':
   q.at(1,3900 if giant else 540,0,7 if giant else 1.6,31,149,289)
  else:
   q.at(1,0,0,7 if giant else 1.3,31,201,337,280)
  out.append(q)
 return out

def charge(k,add):
 if k not in ('gmax-goldrush','gmax-cuddle','gmax-replenish'):return []
 q=copy.deepcopy(add[0]);q.size=0
 # Readable, type-specific anticipation over the giant's original charge.
 if k=='gmax-goldrush':
  q.at(0,0,1150,5.6,31,13,117)
  q.glide(13,69,390,1920)
  q.scale(13,54,10.)
 elif k=='gmax-replenish':
  q.at(0,1200,1010,11.2,31,9,117)
 else:
  q.at(0,0,1090,10.8,31,16,117)
  q.scale(16,92,14.5)
 return [q]

def rapid(v,a,i):
 # A continuous emitter train stacked all three punches together. Keep the
 # alternating close-ups but give each blow one short spray and a recovery.
 giant=v.size==62
 sc=(8.,8.7,10.2)[i] if giant else (1.52,1.76,2.27)[i]
 x=(1,-1,0)[i]*(245 if giant else 38)
 v.at(1,930 if giant else 53,0,sc*.68,0,a,350 if i==2 else a+39,x=x)
 v.scale(a,a+6,sc)

def cannon_rounds(sets):
 # The supplied side cannons are rooted to a discarded eye-relative cut.
 # Place the six volleys on the owner's shell and clear the centre on release.
 lanes=[(-880,110), (740,130), (-150,490), (640,-490),(-555,-390),(0,310)]
 shots=[v for v in sets if v.pk=='eg765_0009_c1_bullet' and not v.skip]
 assert len(shots)==len(lanes)
 for i,(v,(x,y)) in enumerate(zip(shots,lanes)):
  a=54+15*i
  v.at(0,y,1620,2.65,31,a,a+51,x=x)
  v.glide(a,a+11,y+178,2350,x=x*1.14)
  v.glide(a+11,a+46,y+380,4900,x=x*1.32)

# Stun Shock shares the electric timing with the guitar intro inserted.
split_anchors={'eg759_0922_cloud','eg759_0922_cloud2','eg759_0922_down_wind','eg759_0922_main_hit','eg770_c02_hit_jimen_kem02','eg770_c02_hit_jimen_kem03_end','eg759_main_hit','eg765_0009_c4_guround','eg765_0009_c4_boom','eg765_0009_c4_smog_ground','eg759_cloud' ,'eg759_cloud2','eg759_down_wind','eg759_0025_mainhit',
               'eg772_0892_dorm_under','eg772_0892_df_bom02'}
def adjust_placement(k,v):
 # Retain motion and separation. The source camera dust sits in front of
 # the lens, so scale it independently from the ground and impact rings.
 n=v.pk
 if k in ('gmax-sandblast','max-ground'):
  if n.startswith('eg771_c03_df_hit_'):factor=.52 if v.size==62 else .20
  elif n=='eg771_c01_bullet_jimen_yama02':factor=.54 if v.size!=63 else .28
  elif n=='eg771_c02_cam_kem01_':factor=.56
  elif n.startswith('eg771_c01_at_'):factor=.65 if v.a<151 or v.size==62 else .21
  else:return
  v.sc=[(a,b,x*factor,y*factor,z*factor,t) for a,b,x,y,z,t in v.sc]
 elif k in ('max-ghost','gmax-terror'):
  if n=='eg762_hit_tower_big':
   giant=v.size==62
   sc=6.6 if giant else 2.32
   v.at(1,-70 if giant else -38,0,sc,stop=255)
   v.scale(202,228,sc*1.42)
   v.scale(246,276,sc*.14)
  elif n in ('eg762_porter_bomb','eg762_hit_shock','eg762_dust','eg762_ground'):
   factor=.74 if v.size==62 else .53
   v.sc=[(a,b,x*factor,y*factor,z*factor,t) for a,b,x,y,z,t in v.sc]

def adjust_emitters(k,pk,n,r):
 if k in ('gmax-sandblast','max-ground') and pk.startswith('eg771_'):
  # A short burst at impact, followed by a thinner veil. Stop emission
  # before the camera pulls back so the dust has time to settle.
  if n.startswith(('smoke','pri_smoke','01_ybil','01_ring_aura')):
   r.update(depth_write=0,depth_test=1,alpha_threshold=.03)
   r['size']=[s*.81 for s in r['size']]
   if n.startswith(('smoke','pri_smoke')):
    r.update(emit_step=max(r['emit_step']+1,3),life=min(r['life'],59),rate=min(r['rate'],1.65))
  if n.startswith(('emi_shineline','grow0','flashA','01_ring_aura')):
   r['color_scale']*=.56
  if pk.startswith('eg771_c03_df_hit'):
   r.update(emit_duration=min(r['emit_duration'],30),life=min(r['life'],58))
   if n.startswith(('dust','LightParam')):
    r['size']=[s*.72 for s in r['size']]
 elif k in ('max-ghost','gmax-terror'):
  if n in ('blk_dust','groundblk'):
   r.update(depth_write=0,alpha_threshold=.022,life=39,emit_duration=42)
   r['size']=[s*.76 for s in r['size']]
   curve(r,[(0,.07),(.21,.46),(.64,.26),(1.,.0)],True)
  elif pk=='eg762_hit_tower_big':
   r.update(depth_write=0,depth_test=1,alpha_threshold=.015)
   if n.startswith('water_tip_'):
    r.update(color_proc=1,color_type=[0,0],color_scale=1.,emit_duration=47,life=32)
    r['color']=[.76,.19,1.,1.,.85,.4,1.,1.] if n.endswith('pur') else [.12,.02,.18,1.,.27,.07,.46,1.]
    curve(r,[(0,.19),(.26,.70),(.7,.48),(1.,.0)],True)
   elif n=='ring_wind':
    r.update(emit_step=7,emit_duration=39,life=42)
    curve(r,[(0,.09),(.24,.47),(.64,.23),(1.,.0)],True)
   elif n.startswith('center_model'):
    r.update(blend=0,color_scale=1.22)
    if n.endswith('_blk'):r.update(color=[.20,.07,.39,.42,.03,.0,.09,.25])
    else:r.update(color=[.87,.32,1.,.68,.12,.0,.48,.75])
  elif pk=='eg762_ground' and n.startswith('base'):
   curve(r,[(0,.17),(.14,.67),(.52,.37),(.78,.06),(.88,.0)],True)
  elif pk=='ew036_concentrated' and n.startswith('line_'):
   r.update(rate=3.,emit_duration=32)

def placement(k,v):
 giant=v.size==62;n=v.pk
 if n in split_anchors and not giant:v.size=63
 if k=='gmax-stunshock':n=n.replace('eg759_0922_','eg759_')
 if n=='eg765_0818_at_muzzle_flash' and not v.skip:
  v.sc=[(a,b,x*.47,y*.47,z*.47,t) for a,b,x,y,z,t in v.sc]
 elif n=='eg765_0818_df_boom':
  v.at(1,3,0,8. if giant else 1.24)
  v.scale(281,325,4.7 if giant else .78)
 elif n=='eg765_0818_df_boom_under':v.at(1,2,0,4.8 if giant else .89)
 elif n=='eg773_0812_ground_mazul' and not v.skip:
  v.at(1,1,0,3.25 if giant else .69)
 elif n=='eg773_0812_ground_mazul_s' and v.a==195 and not v.skip:
  v.at(1,1,625 if giant else 104,3.1 if giant else 1.03)
 elif n=='eg770_c02_hit_jimen_kem02':
  x,z={229:(0,-72),232:(90,25),236:(-90,-15)}[v.a]
  f=6. if giant else 1.
  v.at(1,1,z*f,5. if giant else .97,x=x*f)
 elif n=='eg770_c02_hit_jimen_kem03_end':
  v.at(1,2,-65 if giant else -12,4. if giant else .95)
  v.scale(v.a,317,.73 if giant else .19)
 elif n=='eg773_0003_hit01' and not v.skip:
  v.at(1,1,0,5.5 if giant else 1.04)
 elif n in ('eg765_0009_c2_exp','eg765_0009_c2_smog'):
  v.at(0,0,1350,2.25,31)
 elif n.startswith('eg765_0009_c3_'):
  if n.endswith('bullet'):
   v.at(0,245,2000,19.,31)
   v.glide(256,275,333,3200)
   v.glide(275,302,-465,5070)
  elif n.endswith('ball'):
   v.at(0,245,2000,3.,31)
   v.scale(186,239,18.6)
  else:
   v.at(0,245,2000,4.5 if n.endswith('muzzleFlash') else 2.85 if n.endswith('smog') else 4.6,31,stop=v.stop)
 elif n.startswith('eg765_0009_c4_'):
  sc=1.07 if n.endswith('guround') else .98 if n.endswith('smog_ground') else 1.51
  v.at(1,2,0,sc*(5.1 if giant else 1.))
 elif n in ('eg759_cloud','eg759_cloud2'):
  sc=10. if giant else 2.55
  if n=='eg759_cloud2':sc*=.6
  v.at(1,3500 if giant else 471,0,sc,stop=v.stop)
  if n=='eg759_cloud2':v.scale(v.a,v.a+49,sc*2.)
 elif n=='eg759_down_wind':
  sc=4. if giant else .83
  v.at(1,500 if giant else 61,0,sc)
  v.scale(v.a+45,v.b,sc*3.6)
 elif n=='eg759_main_hit':v.at(1,0,0,5. if giant else 1.35)
 elif n=='eg759_0025_mainhit':
  v.at(1,0,0,4. if giant else 1.12)
 elif n=='eg772_0892_hit_dif':
  v.at(1,0,700 if giant else 78,3. if giant else .69,31)
 elif n=='eg772_0892_df_dorm':
  sc=27. if giant else 4.1
  v.at(1,0,0,sc,31)
  v.scale(235,269,sc*.73)
  v.scale(297,321,sc*.08)
 elif n=='eg772_0892_dorm_under':v.at(1,1,0,1.13 if giant else .175)
 elif n=='eg772_0892_df_bom02':
  sc=21. if giant else 3.03
  v.at(1,0,0,sc,31)
  v.scale(247,305,sc*.83)
  v.scale(305,318,sc*.29)
 elif k=='max-guard':
  if n=='eg743_shield':
   v.at(0,0,2160,8.4,30)
   v.scale(15,57,9.5)
   v.scale(95,123,10.9)
  elif n=='eg743_start_flash':v.at(0,0,2160,3.5,30)
 elif k=='gmax-rapidflow':
  if n.endswith('_renda'):
   v.at(0,0,1210,8.6,31,stop=190)
   v.glide(120,182,66,1810)
  elif n.endswith('_slash'):
   v.at(0,0,1360,8.4,31)
   v.glide(172,208,116,3300)
  elif n.endswith('_ground'):v.at(1,1,0,7.6 if giant else 1.9)
  elif 'renda_hit' in n:rapid(v,210,0)
 elif n=='eg757_0006_00_bullet_fire' and v.a<60:
  v.sc=[(a,b,x*.74,y*.74,z*.74,t) for a,b,x,y,z,t in v.sc]
 elif n in ('eg757_0006_00_bullet_fire','eg757_bullet02') and v.a>=89:
  wings=n.endswith('bullet_fire')
  sc=(3.4 if giant else .59) if wings else (14.4 if giant else 2.13)
  v.at(1,980 if giant else 145,1420 if giant else 360,sc,31,x=-1850 if giant else -260)
  v.glide(v.a,124,825 if giant else 110,860 if giant else 168,x=-800 if giant else -130)
  v.glide(124,157,30 if giant else 5,10 if giant else 3)
  v.scale(v.a,129,sc*.89)
  v.scale(135,158,sc*.68)
 elif k=='gmax-fireball':
  if n.endswith('fireball01'):v.b=102
  elif n.endswith(('fireball02','fire_bg','fire_bg_r')):v.skip=1
  elif n.endswith(('hit_bom01','rabbit')):
   v.size=63;v.at(1,0,65 if n.endswith('rabbit') else 0,.69 if n.endswith('rabbit') else 1.87)
 elif k=='max-dark' and n in ('eg772_df_dorm','eg772_df_bom','eg772_df_worm'):
  sc={'eg772_df_dorm':42.5 if giant else 4.25,'eg772_df_bom':36. if giant else 3.65,'eg772_df_worm':37. if giant else 6.6}[n]
  v.at(1,0,0,sc)
  if n=='eg772_df_dorm':
   v.scale(122,160,sc*1.065)
   v.scale(245,286,sc*.05)
  if n=='eg772_df_bom':v.scale(245,287,sc*.14)
 elif n in ('eg760_charge','eg760_at_aura','eg760_at_power_shock'):
  # At XD scale, the original aura settled entirely under the user's feet.
  v.at(0,220,0,9.0)
  v.scale(v.a,v.a+25,6.6)
 elif n in ('eg760_bighit','eg760_0052_bighit'):
  v.at(1,2,0,3.1 if giant else .77)
 elif n=='eg760_df_bom_shock':v.at(1,2,0,2.3 if giant else .66)
 elif n=='eg761_df_hand01':
  v.at(1,6200 if giant else 690,4400 if giant else 500,1.85 if giant else .38,0,103,221,189)
  v.glide(103,143,4400 if giant else 490,3150 if giant else 345)
  v.glide(143,162,3610 if giant else 402,2590 if giant else 278)
  v.glide(162,189,110 if giant else 5,100 if giant else 5)
  v.scale(103,139,4.55 if giant else .79)
  v.scale(144,175,5.2 if giant else .91)
 elif n=='eg761_df_flash':
  v.at(1,540,500,2.25,8)
 elif n in ('eg761_df_hit','eg761_df_bom','eg761_df_shock_ground'):
  # Sword's normal-target hit used 8x..15x set sizes. A 120-unit body
  # then disappeared into the ground mesh for the whole recovery.
  sc={'eg761_df_hit':1.42,'eg761_df_bom':1.58,'eg761_df_shock_ground':2.32}[n]
  v.at(1,2,220 if giant else 0,sc*(4.4 if giant else 1.))
 elif n.endswith('_df_bom_shock') and n.startswith('eg766_'):
  v.at(1,1,200 if giant else 90,2.6 if giant else 1.08)
 elif n=='eg766_0823_bird' and v.a>=100:
  v.at(1,1300 if giant else 215,320 if giant else 80,2.4 if giant else .91)
  v.glide(117,220,2340 if giant else 360,-180 if giant else -90)
 elif n.endswith('_df_storm01'):
  v.at(1,0,0,4.8 if giant else .92)
  v.scale(117,164,7.0 if giant else 1.54)
 elif n.endswith('_at_move_storm01'):
  if v.a<100:
   v.at(0,0,380,2.2,31);v.glide(55,118,-550,3500)
  else:
   v.at(1,1300 if giant else 120,2300 if giant else 830,3.2 if giant else .68,0,stop=v.stop)
   v.glide(v.a,197,1200 if giant else 110,-1600 if giant else -350)
 elif n.endswith('_0143_kinomi_up'):v.at(1,4,0,6.5 if giant else 1.56)
 elif n.startswith(('eg765_c2_', 'eg765_c4_')):
  # The generic point #2 is the centre of the body in XD. A sphere there
  # disappears under the shell. Build up in front of the head and line up
  # the beam / muzzle / rings so nothing teleports at the release.
  y,z={'gmax-stonesurge':(110,1860),'gmax-foamburst':(-400,1320),'max-water':(0,1570)}[k]
  v.tr=[(v.a,v.a,5,0,0,6,0,y,z,-1,0,0,v.size)]
  if n.endswith('b_ball'):
   v.sc=[];v.scale(0,0,3.);v.scale(0,31,11.5);v.scale(31,79,19.5)
  elif n.endswith('b_lazer'):
   v.sc=[];v.scale(0,0,11.);v.scale(0,80,6.2)
  elif n.endswith('b_rings'):
   v.sc=[];v.scale(v.a,v.a,8.)
 elif n=='eg765_c6_boom':
  v.at(1,0,0,.7,31)
  v.scale(242,254,1.7)
  # Keep the body of foam, then drain in time for the closing field shot.
  if k in ('max-water','gmax-foamburst'):
   v.scale(293,319,.95)
   v.scale(319,335,.12)
 elif n.endswith('_df_steelpillar'):v.at(1,1,1400 if giant else 300,4.8 if giant else .92)
 elif n.endswith('_df_HitPillar'):v.at(1,1,0,4.3 if giant else .83)
 elif n.endswith('_df_bigHitPillar'):v.at(1,1,0,5.8 if giant else 1.05)
 adjust_placement(k,v)
 return v

def curve(r,points,alpha=False):
 slot=1 if alpha else 4
 a=[]
 for t,v in points:
  a.extend([*(v if isinstance(v,tuple) else (v,v,v)),t])
 assert len(a)<=32
 r['curves'][slot*32:(slot+1)*32]=a+[0.]*(32-len(a))
 r['curve_loop'][slot]=0
 if alpha:
  r['n_alpha_keys'][0]=len(points)
  r['alpha_type'][0]=2
 else:r['n_scale_keys']=len(points)
def one_tex(r,slot=-1,col=(1.,1.,1.),use_alpha=False,interpolate=None):
 # Use the intended diffuse channel. The other slots are specular and dissolve
 # inputs of a custom shader, never independent layers of diffuse or opacity.
 r.update(tex=[r['tex'][slot] if slot>=0 else -1,-1,-1],tex_cin=[0,0,0],tex_ain=[0 if use_alpha else 2,2,2],
  shader_type=0,custom=0,prim_cin=0,prim_ain=2,color_proc=2 if interpolate else 1,alpha_proc=0,blend=0,
  color_type=[0,0],alpha_type=[0,0],color_scale=1.,color=[*col,1.,*(interpolate or (0.,0.,0.)),1.],
  em_color0=[1.]*4,em_color1=[1.]*4,alpha_threshold=.012,depth_test=1,depth_write=0 if use_alpha else 1,
  fresnel_on=0,near_on=0,far_on=0)
def bake(p,k,r,style):
 # Reuse the source meshes, normals, UVs and topology. The game's GX material
 # multiplies mesh vertex colours in display space. Bake a broad key, coloured
 # fill, and glints into this channel for surfaces with unsupported shaders.
 d=p.d;bo=get(d,p.blobs[k]+32,'I')[0];mo=get(d,bo+36,'I')[0]
 m0=bo+mo+32*r['mesh'];vn,ic,vo,co,io,hc,pid=get(d,m0,'7I')
 assert hc and co+4*vn<=io
 v=np.frombuffer(d,'>f4',vn*10,bo+vo).reshape(-1,10).astype(float)
 n=v[:,3:6];n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1.e-6)
 x,y,z=n.T
 h=(v[:,1]-v[:,1].min())/np.ptp(v[:,1])
 light=np.clip(n@[-.45,.78,.43],-1,1)
 gloss=np.clip(n@[-.32,.76,.565],0,1)**10
 if style=='gold':
  c=np.clip(.87+.2*abs(y)+.25*x-.2*z,.45,1.)
  rgb=np.column_stack([.88+.12*c,c,c*c])
 elif style=='water':
  # Sky above and a brighter caustic crescent below the mass of the water.
  rim=(1.-np.abs(z))**3
  lower=np.exp(-((y+.68)/.225)**2)
  caustic=np.exp(-((x-.44*y-.17*np.sin(y*9.)-.6)/.097)**2)
  rgb=np.column_stack([.125+.13*light,.49+.39*light,.83+.16*light])
  rgb+=rim[:,None]*[.22,.43,.27]+lower[:,None]*[.12,.39,.18]
  rgb+=(.79*gloss+.26*caustic)[:,None]
 elif style=='hand':
  light=np.clip(n@[-.46,.73,.51],-1,1)
  rim=(1-abs(z))**4
  rgb=np.column_stack([.97+.41*light,.42+.46*light,.075+.165*light])
  rgb+=gloss[:,None]*[.46,.62,.74]+rim[:,None]*[.09,.24,.17]
 elif style=='steel':
  f=.43+.17*light+.15*np.cos(np.arctan2(z,x)*5+.7)
  f+=.31*np.exp(-((h-.88)/.075)**2)+.17*(np.abs(x)<.21)
  if k=='gmax-meltdown':
   rgb=np.column_stack([f*1.13,f*.93+.04,f*.59+.07])
  else:
   rgb=np.column_stack([f*.90,f*1.05+.04,f*1.17+.11])
  rgb+=(.36*gloss+.16*np.clip(y,0,1))[:,None]
 elif style.startswith('kinomi'):
  tint={'kinomi01':(.10,.49,.98),'kinomi02':(1.,.56,.045),'kinomi03':(.99,.18,.37)}[style]
  rgb=np.tile(tint,(vn,1));rgb[h>.80]=[.28,.77,.16]
  rgb*=(.78+.33*light)[:,None]
  rgb+=(.47*gloss+.06*(1-abs(z))**4)[:,None]
 else:raise ValueError(style)
 a=np.column_stack([rgb,np.ones(vn)])
 d[bo+co:bo+co+4*vn]=np.uint8(np.clip(a,0,1)*255+.5).tobytes()

def flame_column(n,r):
 # Reuse this file's own fire masks on the impact emitters. Flame lobes
 # dissipate upwards around the target, the hottest point breaks at contact.
 def sprite(tex,col,base,size,start,duration,step,life,rate,radius,rise,add=False):
  one_tex(r,0,col,True,base)
  r['tex'][0]=tex
  r.update(mesh=-1,billboard=0,volume=7,emit_start=start,emit_duration=duration,emit_step=step,
           rate=rate,life=life,life_rand_pct=12,one_time=1,follow=0,world_gravity=0,
           em_trans=[0,27,0],em_rot=[0.]*3,em_scale=[1.]*3,vel_dir=[0,1,0],
           vel_dir_scale=rise,vel_dir_angle=.18,vel_all=.43,vel_diffusion=[.46,.25,.46],
           gravity=[0.,.023,0.],vel_xz=0.,vel_rand_pct=20,rot_axes=[0,0,1],
           rot_init=[0,0,-.26],rot_init_rand=[0,0,.52],rot_add=[0,0,.006],rot_add_rand=[0.]*3,
           radius=[radius,6.,radius],size=size,size_rand_pct=[23.,23.,23.],
           pivot=[0.,0.],pos_rand=0.,blend=int(add),pat_type=[0]*3,inv_rand=[0]*6,
           uv_channel=[0]*3,sphere_map=[0]*3)
  r['uv'][:20]=[0.]*6+[1.,1.]+[0.]*8+[1.,1.,0.,0.]
  r['anim'][::36]=[-1.]*8
  curve(r,[(0,(.34,.3,.34)),(.18,(1.,.89,1.)),(.55,(.8,1.35,.8)),(1.,(.09,.25,.09))])
  curve(r,[(0,.06),(.12,.89),(.55,.65),(.83,.2),(1.,0.)],True)
 if n=='smok':
  sprite(0,(1.,.8,.16),(.94,.075,.015),[129.,205.,105.],0,68,3,38,2.2,65,4.1)
 elif n=='dis_b':
  sprite(12,(1.,1.,.52),(1.,.23,.015),[116.,218.,92.],1,57,4,31,1.8,37,4.7,True)
 elif n=='par':
  sprite(37,(1.,1.,.73),(1.,.35,.06),[4.8,13.,5.],0,58,3,57,3.8,68,5.9,True)
  r.update(vel_dir_angle=.69,gravity=[0,-.113,0],vel_rand_pct=46,vel_all=1.2)
 elif n=='glow_flor':
  sprite(12,(1.,.72,.28),(.67,.15,.0),[201.,133.,132.],0,29,9,37,1.,17,.15,True)
 elif n=='bom_center':
  one_tex(r,0,(1.,.65,.16),True,(1.,.11,.0))
  r.update(life=36,emit_start=3)
  curve(r,[(0,.20),(.26,.63),(.62,.73),(1.,.1)])
  curve(r,[(0,.11),(.26,.79),(.62,.6),(1.,.0)],True)
 elif n in ('hit_mark','tips_Rock'):
  r.update(rate=3.,life=15 if n=='hit_mark' else 63)
 elif n not in ('cld_rock',):
  # The renderer adds the contact rings. Avoid a second white shock layer,
  # and the unsupported Sword volume shader's blocky black burst.
  r.update(rate=0.)
  r['anim'][::36]=[-1.]*8

def modify(p,k,pk,n,r):
 adjust_emitters(k,pk,n,r)
 if pk=='eg765_0009_c3_muzzleFlash':
  if n in ('wave_big','waves'):
   r.update(depth_write=0,life=38,alpha_proc=0,color_scale=.72)
   curve(r,[(0,.03),(.21,.48),(.58,.21),(1.,.0)],True)
  elif n.startswith('glow'):
   r.update(life=34,color_scale=.63)
   curve(r,[(0,.05),(.18,.53),(.74,.19),(1.,.0)],True)
 if pk=='eg765_0009_c3_smog' and n=='smoke_round01':
  r.update(rate=1.,life=45,emit_duration=11,color_scale=.63)
 if pk=='eg759_0922_down_thunder':
  if n in ('center','line_spark05_main'):r['size'][0]*=.46
  elif n=='bom_center':
   r.update(color_scale=.82,depth_write=0,life=24)
   r['size']=[s*.44 for s in r['size']]
  elif n=='tubu_Copy1':
   r.update(rate=7.,life=24)
   r['size']=[s*.41 for s in r['size']]
 if pk=='eg765_c6_boom' and k in ('max-water','gmax-foamburst'):
  if n in ('smok','smok_Copy1','muzzle_shuwawa','flash_bill'):
   r.update(life=min(82,r['life']),rate=max(1.,r['rate']*.85))
 if pk=='eg762_blk_end':
  # The original black matte was stacked over an opaque c197 and a white
  # c337. Retain the wispy reveal over the field as a translucent texture.
  r.update(life=39,depth_write=0,alpha_proc=0,alpha_threshold=.01)
  if n=='blk':
   curve(r,[(0,.03),(.14,.29),(.41,.12),(.82,.0)],True)
  elif n=='fade_end':
   r.update(tex_ain=[0,2,2],color_proc=1)
   curve(r,[(0,.03),(.19,.52),(.48,.56),(.89,.09),(1.,.0)],True)
 if pk=='eg773_0812_ground_mazul':
  if n.startswith('smoke'):
   r.update(depth_write=0,alpha_threshold=.02,life=49,color_scale=.81,
            rate=max(1.,r['rate']*.32),alpha_proc=0)
   r['size']=[x*.78 for x in r['size']]
   curve(r,[(0,.04),(.21,.49),(.51,.27),(.87,.08),(1.,.0)],True)
  elif n.startswith('ground_rock') or n.startswith('LightParam'):
   r.update(life=75,rate=max(1.,r['rate']*.71))
 if pk=='eg765_0818_df_boom':
  if n in ('splash_add','shuwawa','flash_bill') or n.startswith('smok'):
   r.update(depth_write=0,alpha_threshold=.025,color_scale=r['color_scale']*.73,
            life=min(r['life'],69),rate=max(1.,r['rate']*.54))
   curve(r,[(0,.13),(.19,.68),(.58,.41),(.91,.07),(1.,.0)],True)
  elif n in ('tips','dust'):r.update(rate=7.5,life=71)
 if pk.startswith('eg770_c02_hit_jimen_'):
  if n.startswith('LightParam'):
   r.update(rate=max(1.,r['rate']*.42),life=48,emit_duration=min(28,r['emit_duration']))
  if n in ('glow','hit','dust'):
   r.update(rate=max(1.,r['rate']*.48),emit_duration=min(17,r['emit_duration']),color_scale=.85)
 if n in ('pos_exp','null','scale_null','flash_point','flash_point_Copy1','point_kiseki') and r['mesh']<0 and max(r['tex'])<0:
  r['color'][3]=0.
 if pk in ('eg765_c4_beam_mazl','eg765_0009_c3_ball') and n=='flr':
  # A star map is an opacity mask. A two-stage additive preset drew its
  # entire square, including the black pixels, for about twelve frames.
  one_tex(r,0,(.45,.87,1.),True)
  r.update(rate=1.,life=30,blend=1)
  curve(r,[(0,.02),(.31,.63),(.75,.95),(1.,.0)],True)
 # The typhoon scales up another 3.5x at the end. Reduce the ground
 # light there, keep the defender in front, and fade before frame 277.
 if pk in ('eg767_typhoon','eg767_0869_tornado') and n=='base':
  r.update(depth_write=0,depth_test=1,life=101,color_scale=.72,size=[150.]*3)
  curve(r,[(0,.42),(.14,1.86),(.38,1.38),(.61,.57),(.84,.78),(1.,1.2)])
  curve(r,[(0,.0),(.09,.63),(.21,.28),(.44,.19),(.63,.28),(.79,.13),(.98,.0)],True)
 elif pk=='eg767_typhoon_base' and n=='base':
  r.update(size=[410.]*3)
  curve(r,[(0,.0),(.11,.58),(.36,.31),(.78,.12),(.91,.0)],True)
 elif pk=='eg767_typhoon' and n in ('main','up_ribbon','impact','line_stars'):
  r.update(depth_write=0,depth_test=1)
  if n=='main':
   r.update(size=[326.,454.,200.],color_scale=.76)
  if n=='up_ribbon':
   r.update(color_scale=.85)
   curve(r,[(0,.28),(.15,.71),(.74,.57),(1.,.0)],True)
 if pk=='eg765_0009_c1_bullet':
  if n=='pos':
   r.update(vel_dir_scale=.03,em_rot=[0.]*3,life=52)
  elif n=='ball1':
   one_tex(r)
   r.update(size=[2.3,4.3,2.3],color=[.12,.72,1.,1.,1.,1.,1.,1.],life=49,vel_dir_scale=0.)
  elif n in ('ball_out_wall1','bg_glow_msf'):
   r.update(depth_write=0)
   curve(r,[(0,.02),(.14,.58),(.74,.33),(1.,.0)],True)
 if pk in ('eg765_0009_c4_smog_ground','eg765_0009_c4_boom') and n.startswith(('smok','muzzle_shuwawa')):
  r.update(rate=max(1.,r['rate']*.6),life=85,depth_write=0)
  curve(r,[(0,.15),(.14,.67),(.77,.28),(1.,0.)],True)
 if pk=='eg759_0025_mainhit' and n.startswith('tail'):
  r.update(life=61,depth_write=0)
  curve(r,[(0,.13),(.15,.98),(.61,.89),(1.,.0)],True)
 if pk=='eg773_0003_hit01' and n in ('center_flash','glow_flor_green','center_first'):
  r.update(depth_write=0,color_scale=.72,alpha_threshold=.025,life=47)
  r['size']=[x*.57 for x in r['size']]
  curve(r,[(0,.36),(.14,.68),(.57,.22),(1.,.0)],True)
 if pk in ('eg765_c2_b_ball','eg765_0009_c3_ball','eg765_0009_c3_bullet'):
  if n=='Disball':
   one_tex(r);bake(p,k,r,'water')
   r.update(rot_axes=[1,1,1],rot_add=[.002,.009,.017])
   curve(r,[(0,.44),(.17,.8),(.8,1.),(1.,1.12)])
  elif n in ('waveball','waveballCore'):
   one_tex(r,1 if n=='waveball' else 0,(.38,.78,1.),True)
   r.update(size=[.533 if n=='waveball' else .565]*3,rate=1.,blend=1,
            rot_axes=[1,1,1],rot_add=[.015,.019,.036 if n=='waveball' else -.032])
   curve(r,[(0,.02),(.25,.36 if n=='waveball' else .19),(.71,.3),(1.,.0)],True)
 if pk=='eg758_df_bom' and n in ('tips_Rock','cld_rock'):
  r.update(emit_step=r['emit_step']*2,alpha_threshold=.045,depth_write=0,
           color_type=[0,0],color=[.12,.29,.38,1.,.24,.72,.68,1.],color_scale=1.)
  curve(r,[(0,.4),(.15,.89),(.65,.69),(1.,.0)],True)
 if pk=='eg772_0892_aura_genzan' and n.startswith('aura_'):
  r.update(color_type=[0,0],color_proc=1,alpha_proc=0,blend=1,depth_write=0,
           alpha_threshold=.025,color=[.85,.045,.115,1.,.96,.12,.18,1.],color_scale=1.)
  curve(r,[(0,.02),(.18,.27),(.61,.32),(1.,.0)],True)
 if pk.startswith(('eg765_0892_renda_hit','eg765_0892_ground')) and r['parent']<0:
  r.update(one_time=1,emit_duration=13 if n!='many_flash' else 11)
  if n in ('hit','Line','many_flash','splash','ring_Copy1','nami','hit1'):
   r['rate']=max(1.,r['rate']*.45)
   r['size']=[s*.78 for s in r['size']]
   r['alpha_threshold']=.09
  if n.startswith('slash'):r['life']=26
 if n=='blk_dust' and pk.startswith(('eg769','eg768_')):
  r.update(alpha_threshold=.05,depth_write=0)
  r['size']=[s*f for s,f in zip(r['size'],(.43,.54,.43))]
  curve(r,[(0,.24),(.17,.41),(.74,.18),(1.,.0)],True)
 if n=='field' and pk=='ew463_BG':
  r.update(alpha_threshold=.02,depth_write=0)
  curve(r,[(0,.03),(.06,.26),(.14,.24),(.23,.0)],True)
 if n=='JustOne' and pk=='eg757_g_bg':
  curve(r,[(0,.04),(.23,.19),(.86,.12),(1.,0.)],True)
 if n=='glow_under_black' and pk.startswith('eg768_'):
  r.update(emit_step=16,emit_duration=103)
  curve(r,[(0,.0),(.25,.15),(.72,.12),(1.,0.)],True)
 if n=='under_glow_fire' and pk.startswith('eg768_'):
  curve(r,[(0,.04),(.33,.27),(.75,.20),(1.,.0)],True)
 if n in ('storm','storm_trans') and pk.startswith('eg768_'):
  r.update(alpha_threshold=.024,depth_write=0)
  curve(r,[(0,.05),(.19,.37),(.64,.28),(1.,.02)],True)
 if n.startswith('cotton01_main') and pk.endswith('_mohumohu01'):
  r.update(color_type=[0,0],color=[1.,.93,.83,1.,.91,.49,.44,1.],color_scale=1.)
  r['size']=[s*.78 for s in r['size']]
  r['rate']*=.74
 if pk.startswith('eg760_') and n=='glow_under_fast':
  r['color_scale']*=.48
  r['size']=[s*.67 for s in r['size']]
 if pk in ('eg760_bighit','eg760_0052_bighit'):
  if n=='monoring':
   r.update(alpha_threshold=.01,depth_write=0,blend=1,color_scale=.83,emit_duration=45)
   r['size'][1]*=.29
   r['color']=[1.,.53,.29,0.,1.,.88,.54,.48]
  if n in ('beam_ather','spark_under','beam_storm'):
   r.update(one_time=1,emit_duration=24)
   r['rate']=max(1.,r['rate']*.57)
 if k=='gmax-fireball' and pk.endswith('hit_bom01'):
  flame_column(n,r)
 elif k=='max-dark' and pk=='eg772_df_bom' and n in ('core_many','fast_dorm','fast_dorm_Copy1'):
  r['color_scale']*=.72
  if n=='core_many':r['emit_step']=7
 if pk=='eg765_c4_beam_mazl':
  if n=='dishWater':r.update(rate=2.5)
  if n=='flr':r['size']=[s*.39 for s in r['size']]
 if pk in ('eg760_bighit','eg760_0052_bighit'):
  if n.startswith('beam_'):
   r['life']=min(r['life'],43)
   r['color_scale']*=.67
  elif n in ('ring_wind','monoring','pri_rock'):
   r['emit_step']*=2
   r['life']=min(r['life'],36)
 if pk=='eg760_0052_df_last_koban':
  if n=='glow':
   r['size']=[145.]*3
   r['color_scale']=.92
  elif n.startswith('kira'):
   r['rate']*=.55
   r['size']=[s*.73 for s in r['size']]
 if k=='gmax-goldrush' and n in ('main_koban','koban'):
  one_tex(r,0);bake(p,k,r,'gold')
  if pk.endswith('_last_koban'):
   if n=='main_koban':
    r.update(rot_axes=[1,1,1],rot_add=[.012,0,.008],rot_init=[-.51,0,.08],life=63,emit_duration=1)
    curve(r,[(0,.04),(.23,1.12),(.39,1.),(.78,1.),(1.,.04)])
   else:
    r.update(rate=2.,emit_step=6,emit_start=44,emit_duration=39,life=64,vel_dir_scale=5.2,vel_all=3.9,gravity=[0,0,-.23],size=[1.3]*3)
  elif pk.endswith('_bighit'):
   r.update(rate=1.,emit_step=7,life=45)
 elif k=='gmax-replenish' and n.startswith('kinomi'):
  if '_rim' in n:r['rate']=0.;return
  up=pk.endswith('_up')
  one_tex(r);bake(p,k,r,n)
  r.update(world_gravity=0,size_rand_pct=[23.]*3,size=[2.1 if up else 1.88]*3,rate=1.,emit_step=13 if up else 11,emit_duration=32 if up else 74,emit_start=3*(int(n[-1])-1),
    life=58 if up else 70,radius=[125.,10.,125.] if up else [168.,20.,168.],em_trans=[0,10.,0],vel_dir_scale=7.3 if up else 2.5,
    vel_all=1.5 if up else .35,gravity=[0,-.215 if up else -.104,0],rot_add=[.036,.064,.026],vel_dir_angle=.24)
  curve(r,[(0,.13),(.16,1.),(.76,1.),(1.,.04)])
 elif pk.endswith('_mohumohu01') and n=='HartBig':
  one_tex(r,0,(1.,.82,.96),True,(.97,.025,.18))
  r.update(world_gravity=0,emit_start=20,emit_duration=66,emit_step=7,rate=2.,life=62,size=[72.]*3,em_trans=[0,70.,0],vel_dir_scale=1.5)
  curve(r,[(0,.05),(.18,1.),(.7,.84),(1.,.03)])
  curve(r,[(0,.08),(.14,.96),(.81,.95),(1.,0.)],True)
 elif pk.endswith('_02_bubble01') and n in ('bubble','motobubble'):
  one_tex(r,0,(.92,1.,1.),True,(.13,.62,.95))
  r.update(vel_dir_scale=3.1,life=65,rate=1. if n=='bubble' else 2.,size=[44. if n=='bubble' else 100.]*3)
  curve(r,[(0,.2),(.18,1.),(.79,.93),(1.,1.1)])
  curve(r,[(0,.02),(.16,.98),(.83,.96),(1.,.01)],True)
 elif n=='hand01' and pk=='eg761_df_hand01':
  one_tex(r);bake(p,k,r,'hand')
  r.update(life=96,follow=0,vel_dir_scale=0.)
  curve(r,[(0,.14),(.14,1.),(.88,1.),(.91,.92),(1.,.01)])
 elif pk=='eg761_df_hand01' and n=='smoke':
  r['rate']*=.52
  r['size']=[s*.79 for s in r['size']]
 elif pk=='eg761_df_shock_ground' and n in ('ground','stone02','stone03','stone04','stone05'):
  r['life']=min(r['life'],72)
 elif n.startswith('storm_') and pk.startswith('eg766_') and pk.endswith('_df_storm01'):
  # The source funnel is on the mesh's +Y. Point it up over the defender.
  one_tex(r,0,(.93,1.,1.),True,(.15,.32,.62))
  r.update(em_rot=[0.]*3,em_trans=[0.,5.,0.],vel_dir_scale=0.)
  if n=='storm_core_long':r['rate']=0.
  else:
   core=n=='storm_core'
   r.update(life=146 if core else 106,emit_start=0 if core else (16 if n=='storm_trans' else 47))
   r['size'][1]*=.32
   curve(r,[(0,(.22,.18,.22)),(.24,(.85,.94,.85)),(.74,(1.,1.,1.)),(1.,(.28,1.27,.28))])
   curve(r,[(0,.02),(.2,.42 if core else .21),(.7,.35 if core else .14),(1.,.0)],True)
 elif pk.startswith('eg766') and n.startswith('blk_dust'):
  r['size']=[s*.61 for s in r['size']]
  r['rate']*=.4
 elif n.startswith(('steelpillar','Big_steelpillar')):
  one_tex(r);bake(p,k,r,'steel')
  r['inherit'][1]=0
  big=n.startswith('Big_'); small='_at_' not in pk and not big
  r.update(life=69 if big else 44 if small else 46,size=[115 if big else 76,175 if big else 129,115 if big else 76])
  curve(r,[(0,(.47,.04,.47)),(.17,(.86,.84,.86)),(.26,(1.,1.,1.)),(.73,(1.,1.,1.)),(1.,(.4,.0,.4))])
 elif n.startswith('Big_crack_'):
  r['em_trans']=[0.,.2,165. if n.startswith('Big_crack_01') else -165.]
  r.update(em_scale=[1.]*3,size=[72.,66.,72.])
 elif n in ('crack','crack_befor') and pk.endswith(('Pillar','pillar')):
  r.update(em_scale=[1.]*3,sweep_long=6.283185,sweep_start_random=1,emit_step=13 if '_at_' in pk else 17,rate=1.,radius=[181.,2.,181.],volume=1,size=[44.]*3,life=56)

def rockfall(p,d):
 # eg770_c01_iwa01 is 157 units from base to summit. The launch uses
 # 1500 units per body. The next c125 changes to 120 on a small defender.
 # The original shared 2500-unit offset put the landing 20 bodies away.
 from obj import objects
 for k,g,n,a,b,s,evt in objects(p,['max-rock','gmax-volcalith']):
  assert g==10 and n=='eg770_c01_iwa01' and len(evt)==26
  def values(i,c,x,y,z):
   assert get(d,evt[i]+4,'H')[0]==c
   put(d,evt[i]+12,'3f',x,y,z)
  values(0,125,0,0,780)
  values(1,128,7.25,9.6,7.25)
  values(2,124,0,-1660,0)
  values(4,124,0,-1240,0)
  values(5,155,54,66,0)
  values(6,124,0,-45,0)
  values(7,155,37,25,0)
  # The last of three coincident material passes used a green mask as
  # albedo. Give the same lit geometry a stone colour in linear space.
  tint=(.31,.105,.056) if k=='gmax-volcalith' else (.205,.137,.105)
  put(d,evt[9],'hhH6B5f',0,0,144,0,0,0,7,2,4,*tint,0.,0.)
  values(14,128,2.05,2.32,1.88)
  values(15,125,0,582,-165)
  values(16,129,-91,180,7)
  put(d,evt[16]+8,'B',0)
  # Keep all material keys bar the redundant first glint, which is used
  # here for the stone shrinking through the dust after contact.
  put(d,evt[18],'hhH6B5f',211,229,125,0,4,0,7,1,0,0.,93.,-146.,0.,0.)
  put(d,evt[19],'hhH6B5f',211,211,128,62,0,0,7,0,0,9.8,11.1,9.6,0.,0.)
  put(d,evt[20],'hhH6B5f',237,279,128,0,6,1,7,0,0,.015,.015,.015,0.,0.)
  rows=sorted([d[o:o+32] for o in evt],key=lambda row:get(row,0,'h')[0])
  d[evt[0]:evt[-1]+32]=b''.join(rows)

def drum_roots(p,d):
 # The target variants came from a stage with a different reference height.
 # Separate the five impact roots on the ground rather than inside the lens.
 from obj import objects
 count=0
 for k,g,n,a,b,s,evt in objects(p,['gmax-drumsolo']):
  assert n.startswith('eg773_0812_root')
  scale={15:(4.,4.2,3.7),16:(5.,5.,4.),10:(2.45,2.45,1.8),12:(1.07,.85,.86),
         14:(.82,.96,.77),11:(.82,.82,.77),13:(.89,.87,.87)}[g]
  if s==62:scale=[v*5.8 for v in scale]
  for o in evt:
   cmd=get(d,o+4,'H')[0]
   if cmd==128:
    sx,sy,sz=scale
    put(d,o+12,'3f',sx,sy,sz)
    count+=1
   elif cmd in (124,125):
    x,z={15:(-338,435),16:(256,829),10:(13,417),12:(-102,-48),14:(118,-91),11:(4,-91),13:(115,10)}[g]
    f=6.8 if s==62 else 1.
    put(d,o+12,'3f',x*f,0.,z*f)
   elif cmd==150 and o==evt[-1] and g in (10,11,12,13,14):
    # c150 speed has already been folded into each timeline. Release roots
    # from the ground again before the scene switches.
    start,end=(218,233) if g==10 else (305,336)
    put(d,o,'hhH6B5f',start,end,124,s,6,0,7,0,0,0.,(-110 if g==10 else -396)*(5.8 if s==62 else 1.),0.,0.,0.)
 assert count==12,count
 recover_roots(d)

def electric_crater(p,d):
 # The scripted model is in Sword's metre scale. Keep the emerging fracture
 # below the victim's knees, retaining the lift / turn / playback timeline.
 from obj import objects
 count=0
 for k,g,n,a,b,s,evt in objects(p,['max-electric','gmax-voltcrash','gmax-stunshock']):
  if k=='gmax-stunshock':assert n.startswith('eg759_0922_crack') and (a,b)==(330,420)
  else:assert n=='eg759_crack@eg759_crack' and (a,b)==(195,285)
  for o in evt:
   if get(d,o+4,'H')[0] in (124,128,143):
    put(d,o+12,'3f',*(v*.165 for v in get(d,o+12,'3f')))
    count+=1
 assert count==12

def finish_guard(d):
 # c337's release is scheduled after the end of Max Guard. Drop this isolated
 # full-screen white flash and keep Sword's preceding visibility command.
 m=get(d,44,'I')[0];nk,ko=get(d,m+16,'II')
 off=next(m+ko+i*64 for i in range(nk) if name(d,m+ko+i*64,32)=='max-guard')
 ns,so=get(d,off+40,'II')
 assert [get(d,m+so+j*32,'hhH') for j in range(ns)]==[(0,0,14),(152,155,337),(158,162,337)]
 put(d,off+40,'I',1)

def main():
 p=Pack();d=p.d
 pl=bytearray(d[p.po:p.po+p.ps])
 keys=['gmax-'+n for n in 'goldrush cuddle foamburst replenish chistrike steelsurge meltdown windrage stonesurge fireball rapidflow gravitas wildfire centiferno depletion voltcrash oneblow befuddle vinelash cannonade sandblast terror volcalith stunshock drumsolo hydrosnipe finale'.split()]+['max-'+n for n in 'guard fighting steel flying normal water dark psychic fire dragon electric bug fairy ghost rock ground'.split()]
 for k in keys:
  extra=signature(p,k)
  sets=[placement(k,readset(p,n,s)) for n,s in p.sets(k)] + extra + charge(k,extra)
  if k=='gmax-cannonade':cannon_rounds(sets)
  start=len(pl);pl.extend(bytes(len(sets)*80))
  for i,v in enumerate(sets):v.serial(pl,start+80*i)
  put(pl,p.keys[k]-p.po+32,'II',len(sets),start)
  count=0
  for pk,n,o in p.emitters(k):
   b=d[o:o+0xbe0];r=rec.unpack(b)
   modify(p,k,pk,n,r)
   after=rec.pack(r)
   if after!=b:count+=1;d[o:o+0xbe0]=after
  print(k,len(sets),'sets,',count,'emitters')
 finish_guard(d)
 electric_crater(p,d)
 drum_roots(p,d)
 rockfall(p,d)
 print('End fades',len(endings(p,d)))
 new=aligned(d);d.extend(pl);aligned(d)
 put(d,24,'II',new,len(pl));put(d,40,'I',len(d))
 dst=Path(sys.argv[1]) if len(sys.argv)>1 else R/'max-8.bin'
 out=dst.with_suffix('.tmp');out.write_bytes(d);out.replace(dst)
 print(dst,len(d),hashlib.sha256(d).hexdigest())
if __name__=='__main__':main()
