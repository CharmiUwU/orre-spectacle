"""Restore three of Scarlet's suffix-selected attacks and the Stellar branch."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from key import *
from multi import Actors
def finish(s,why,spread=False):
 q=compose.active(s.scripts[0]);t=compose.timeline(s.scripts[0],s.row)
 assert sorted(e['start'] for e in q if e['command']=='Particle/Emit')==sorted(e['start'] for e in s.sets)
 for c in q:
  if c['command'].startswith('Audio/'):
   who=compose.source_pan(q,c)
   s.cue(c['start'],c['args']['EventName'],'DEF' if who>0 else 'ATK')
 actor=Actors(s)
 actor.add('attack',t['user_motion']['frame'],t['user_motion']['frame']+50,motion=3)
 for h in t['hits']:actor.hit(h)
 actor.save()
 s.write(t['user_motion']['frame'],t['hits'],why,spread=spread)
def tera():
 s=Scene(851,['ew0851_00'])
 a=(0,0,73)
 s.place('ew0851_00_charge01',10,0,6,a,92,82,82,scales=[(68,80,122)],obj='charge')
 s.place('ew0851_00_pika',80,0,6,a,89,165,165,obj='pika')
 s.place('ew0851_00_beam',92,0,6,a,[86,86,100/6],190,190,group=0x4003,obj='beam')
 s.place('ew0851_00_hit01',102,1,1,(0,0,18),85,152,220,obj='hit')
 s.place('ew0851_00_bom',148,1,1,(0,0,18),110,259,259,obj='bom')
 s.shot(0,0,(483,212,1016),(0,79,1345),47)
 s.shot(11,82,(320,145,950),(0,89,1339),43)
 s.shot(82,91,(333,105,911),(0,93,1292),43)
 s.shot(92,92,(1207,285,991),(0,82,687),50)
 s.shot(95,103,(625,146,542),(0,83,171),47)
 s.shot(104,146,(470,129,412),(0,87,46),46)
 s.shot(148,159,(567,190,548),(0,81,38),48)
 s.shot(160,219,(563,212,627),(0,76,52),46)
 s.dim(10,70,170,188,(.035,.04,.085),.42)
 s.flash(80,(.82,.87,1),.07);s.flash(148,(.82,.9,1),.14,8)
 finish(s,'Scarlet Normal Tera Blast (00). Source timing, evolving charge, extended beam, six visual damage triggers. Source camera strokes, radii and field exposure adapted to XD. No type or damage changes.')
def fickle():
 s=Scene(907,['ew0907_2'])
 origin=(0,0,60)
 points=[origin,(-150,100,-50),(150,100,-50),(-200,0,-50),(200,0,-50)]
 for i,point in enumerate(points):
  s.place('ew0907_flash01',20,0,6,point,65,end=67,obj=f'flash0{i+1}')
  s.place('ew0907_start01',20,0,6,point,1,109,132,scales=[(21,30,83),(109,123,.01)],obj=f'start_{i+1}')
  if i:
   delta=np.array(origin)-point;theta=math.degrees(math.atan2(delta[0],delta[2]));pitch=-math.degrees(math.atan2(delta[1],math.hypot(delta[0],delta[2])))
   s.place('ew0907_beam02_mini',79,0,6,point,[72,72,float(np.linalg.norm(delta))/2.15],stop=118,end=163,rot=(pitch,theta,0),scales=[(108,124,[.01,.01,float(np.linalg.norm(delta))/2.15])],obj=f'beam02_mini_{i}')
 s.place('ew0907_beam02',86,0,6,origin,[84,84,100/8.92],stop=161,end=184,group=0x4010,obj='beam02')
 s.place('ew0907_beam_kiseki01',86,0,6,origin,138,163,205,obj='beam_kiseki01')
 s.place('ew0907_muzzle01',86,0,6,origin,153,151,195,obj='muzzle01')
 s.place('ew0907_bom',93,1,1,(0,0,24),92,167,201,obj='bom')
 s.place('ew0907_hit',93,1,1,(0,0,24),106,160,230,obj='hit')
 s.shot(0,0,(226,160,854),(0,95,1351),49)
 s.shot(12,43,(295,211,735),(0,138,1390),50)
 s.shot(44,78,(327,145,759),(0,133,1398),49)
 s.shot(79,85,(277,141,806),(0,119,1354),47)
 s.shot(86,86,(1170,284,984),(0,102,670),49)
 s.shot(88,100,(562,278,-209),(0,90,74),49)
 s.shot(100,175,(593,306,-300),(0,82,43),47)
 s.shot(185,235,(592,217,312),(0,83,52),45)
 s.dim(10,35,161,193,(.04,.025,.09),.33)
 s.flash(86,(.95,.65,1),.12);s.flash(93,(.86,.82,1),.125)
 finish(s,'Scarlet five-headed Fickle Beam (variant 2). XD has no per-power animation selector. The four auxiliary beams converge on the center orb before the main beam connects. Camera and beam width adapted to XD.')
def starstorm():
 s=Scene(906,['ew0906_1'])
 s.place('ew0906_1_at_charge',15,0,1,(0,0,0),92,119,145)
 s.place('ew0906_1_pika',69,0,1,(0,0,0),91,118,142)
 s.place('ew0906_1_at_beam',83,0,1,(0,0,0),75,189,208)
 # Resolve the four timeline position helpers after the field raycast. Next
 # three projectiles fall directly on the defender, retaining its mid-body height.
 land=[(240,0,200),(100,0,100),(-120,0,80),(-200,0,-100)]
 start=[(200,400,800),(100,400,500),(-120,400,700),(-300,400,600),(160,400,500),(-200,400,400),(0,400,500)]
 for j,(a,p) in enumerate(zip([99,110,124,139,150,162,177],start)):
  t=a+16;at=j>=4;end=(0,0,27) if at else land[j]
  delta=np.array(end)-p;pitch=-math.degrees(math.atan2(delta[1],math.hypot(delta[0],delta[2])));yaw=math.degrees(math.atan2(delta[0],delta[2]))
  s.place('ew0906_1_bullet',a,1,0,p,88,t-1,t+17,(pitch,yaw,0),
    moves=[(a+1,t,1,1 if at else 0,end)],scales=[(t,t+7,1)],obj='ew0906_1_'+(f'df_bullet0{j-3}' if at else f'bullet_ground0{j+1}'))
  if at:s.place('ew0906_1_df_hit',t,1,1,end,92,t+49,t+59,obj=f'ew0906_1_df_hit0{j-3}')
  else:s.place('ew0906_1_hit_ground',t,1,0,end,91,t+50,t+63,obj=f'ew0906_1_hit_ground0{j+1}')
 s.shot(0,0,(185,142,875),(0,80,1400),46)
 s.shot(11,80,(345,158,1027),(0,91,1390),44)
 s.shot(80,99,(467,104,909),(0,174,1352),50)
 s.shot(100,100,(811,350,650),(0,168,208),52)
 s.shot(103,151,(673,271,612),(0,135,142),51)
 s.shot(155,155,(201,160,480),(0,102,39),47)
 s.shot(159,193,(255,187,512),(0,88,31),46)
 s.shot(194,266,(387,207,541),(0,74,56),47)
 s.dim(0,30,250,274,(.018,.034,.076),.49)
 s.flash(83,(.72,.83,1),.10)
 for t in (166,178,193):s.flash(t,(.68,.8,1),.085,5)
 finish(s,'Scarlet Tera Starstorm (ordinary). All seven source projectiles use their actual offsets, four terrain strikes and three target impacts. Source visual recoil times and audio retained. Adapted camera, brightness and actor anchors.')
def stellar():
 s=Scene(906,['ew0906_poke_only_2'],num=30906)
 base='ew0906_poke_only_2_'
 s.place(base+'charge',10,0,1,(0,93,10),88,79,79,obj=base+'at_charge')
 s.place(base+'pika',78,0,1,(0,93,5),85,119,154)
 s.place(base+'at_beam',90,0,1,(0,100,0),66,196,234)
 s.place(base+'sky',105,0,1,(0,400,0),84,211,245)
 s.place(base+'bullet',132,1,0,(0,500,500),74,263,294,rot=(41,180,0),obj=base+'bullet01')
 s.place(base+'df_hit',160,1,1,(0,0,36),72,260,288,obj=base+'df_hit01')
 s.place(base+'hit_ground',160,1,0,(0,0,0),83,260,302,obj=base+'hit_ground01')
 s.place(base+'bom',260,1,1,(0,0,36),85,368,381,obj=base+'bom01')
 s.shot(0,0,(182,180,771),(0,117,1385),47)
 s.shot(11,80,(332,100,847),(0,150,1375),48)
 s.shot(90,100,(543,86,658),(0,245,1380),51)
 s.shot(100,143,(628,128,570),(0,252,1367),50)
 s.shot(144,144,(680,345,490),(0,205,117),50)
 s.shot(145,168,(533,176,329),(0,124,74),48)
 s.shot(168,260,(489,172,344),(0,99,44),46)
 s.shot(260,270,(639,206,410),(0,99,61),50)
 s.shot(271,311,(585,198,492),(0,95,38),48)
 s.shot(312,369,(589,256,639),(0,81,96),47)
 s.dim(3,40,290,332,(.03,.02,.09),.52)
 for a,alpha in [(90,.09),(160,.1),(260,.14)]:s.flash(a,(.74,.85,1),alpha)
 finish(s,'Scarlet Stellar Terapagos Tera Starstorm (poke_only_2). Exact overhead ring, continuous projectile, impact and detonation timeline. Visual aims at the first active target and retains the existing battle target rules.',spread=True)
if __name__=='__main__':tera();fickle();starstorm();stellar()
