"""Retarget the four early signature users onto matching XD and PBR skeletons."""
import numpy as np
import zbody, measure, battle
from tools.gcdisc import Disc,Fsys
from battle import asset,gfmodel,gfmotion
NATIVE={658:(25,6687),702:(133,6521),701:(143,6589),703:(151,6628)}
MODEL={25:('pikachu',0x2d5),133:('eievui',0x59a),143:('kabigon',0x36a),151:('mew',0x39f)}
disc=None
models=None

def pose(data):
    archive,_,idle=measure.split(data)
    actor=measure.hsd_read.Reader(archive).read(True)
    return actor,measure.pose(actor,actor.animations[idle],0),measure.pose(actor,None,0)

def native(nat):
    name,file_id=MODEL[nat]
    fs=Fsys(disc.read(f'pkx_{name}.fsys'))
    entry,=[e for e in fs.entries if e.id==file_id and e.type==15]
    return pose(fs.extract(entry))

def pbr(nat):
    return pose((models/str(nat)/'model.pkx').read_bytes())

def source(nat,clip):
    model=gfmodel.read_gfmodel(battle.rom.read_pokemon_slot(nat)['model_pc'][0])
    return model['skeleton'],gfmotion.read_gfmotion(asset(clip))

# Identical parent-relative body segments, with renamed helpers and
# collision / camera locators inserted by the Battle Revolution rigs.
PBR={
 658:{1:2,2:29,3:30,4:31,5:32,9:36,10:37,11:38,12:39,18:3,19:4,27:5,28:6,29:7,30:8,32:15,33:16,35:17,38:20,39:21,41:22,44:49,45:50,46:51,47:52},
 702:{**{i:i+1 for i in range(2,17)},24:18,25:19,26:20,28:22,29:23,31:31,32:32,34:33,37:38,38:39,40:40,43:46,44:47,45:48,47:49,50:54,51:55,52:56,54:57,57:62,58:63,59:64},
 701:{4:13,7:38,9:39,12:40,14:41,16:61,17:62,18:63,19:64,22:65,25:43,26:44,28:48,29:47,37:70,38:71,39:72,40:73,43:74,47:15,48:16,49:17,50:19,51:20,57:26,58:27,59:28,60:30,61:31},
 703:{3:3,4:4,5:5,6:6,13:7,14:8,15:14,16:15,17:16,20:18,21:19,22:20,26:23,27:24,28:25,30:26,31:27,34:30,35:31,36:32,38:33,39:34,**{i:i-5 for i in range(42,52)}}
}
def mapped(z,original):
 remap=PBR[z]
 args=dict(root=remap[original['root']],frames=original['frames'],names={remap[i]:k for i,k in original['names'].items() if i in remap},align={remap[i]:remap[j] for i,j in original['align'].items()})
 if z==658:args['names'][28]='Hips'
 if z==701:
  # PBR weights the bottom of the belly to joint4, a sibling of koshi.
  # Rotate their shared pivot or a skin island stays at the origin.
  args['names'].update({12:'Waist',55:'REar',58:'LEar'})
  # The extra Battle Revolution shoulder and belly blend envelopes
  # already carry the correct neutral reach after the upright rotation.
  # Follow the source swings without a second rest-direction correction.
  args['align']={}
 return args

# For the substantially different arm/leg/tail bind poses, a joint's outgoing
# direction is mapped to the source segment before its animated world swing.
# Undirected helper joints keep their parent-relative bind transforms.
RIGS={
 658:dict(root=1,frames=342,names={
 1:'Waist',2:'LThigh',3:'LLeg',4:'LFoot',5:'LToe',9:'RThigh',10:'RLeg',11:'RFoot',12:'RToe',
 18:'Spine2',19:'Head',27:'LEar1',28:'LEar2',29:'REar1',30:'REar2',
 32:'LArm',33:'LForeArm',35:'LHand',38:'RArm',39:'RForeArm',41:'RHand',
 44:'Tail1',45:'Tail1',46:'Tail2',47:'Tail3'},
 align={2:3,3:4,4:5,9:10,10:11,11:12,27:28,29:30,32:33,33:35,38:39,39:41}),
 702:dict(root=2,frames=810,names={
 2:'Waist',3:'Spine1',4:'Spine2',5:'Neck',6:'FeelerA1',7:'FeelerA2',10:'RFeeler1',11:'RFeeler2',12:'LFeeler1',13:'LFeeler2',
 14:'FeelerB1',15:'FeelerB2',16:'Head',24:'Hair',25:'REar1',26:'REar2',28:'LEar1',29:'LEar2',
 31:'LArm',32:'LForeArm',34:'LHand',37:'RArm',38:'RForeArm',40:'RHand',
 43:'LThigh',44:'LLeg',45:'LFoot',47:'LToe',50:'RThigh',51:'RLeg',52:'RFoot',54:'RToe',
 57:'Tail1',58:'Tail2',59:'Tail3'},
 align={25:26,28:29,31:32,32:34,37:38,38:40,43:44,44:45,45:47,50:51,51:52,52:54,57:58,58:59}),
 701:dict(root=4,frames=585,names={
 4:'Waist',7:'Spine1',9:'Spine1',12:'Spine2',14:'Spine2',16:'RShoulder',17:'RArm',18:'RArm',19:'RForeArm',22:'RHand',
 25:'Head',26:'Head',28:'REar',29:'LEar',37:'LShoulder',38:'LArm',39:'LArm',40:'LForeArm',43:'LHand',
 47:'RThigh',48:'RThigh',49:'RThigh',50:'RFoot',51:'RFoot',52:'RToe',
 57:'LThigh',58:'LThigh',59:'LThigh',60:'LFoot',61:'LFoot',62:'LToe'},
 align={17:19,18:19,19:22,38:40,39:40,40:43,48:50,49:50,58:60,59:60}),
 703:dict(root=3,frames=523,names={
 3:'Waist',4:'Spine2',5:'Neck',6:'Head',13:'REar',14:'LEar',
 15:'LArm',16:'LForeArm',17:'LHand',20:'RArm',21:'RForeArm',22:'RHand',
 26:'LThigh',27:'LLeg',28:'LFoot',30:'LFoot',31:'LToe',
 34:'RThigh',35:'RLeg',36:'RFoot',38:'RFoot',39:'RToe',
 42:'Tail1',43:'Tail2',44:'Tail3',45:'Tail3',46:'Tail4',47:'Tail4',48:'Tail5',49:'Tail5',50:'Tail6',51:'Tail7'},
 align={15:16,16:17,20:21,21:22,26:27,27:28,30:31,34:35,35:36,38:39,42:43,43:44,45:46,47:48,49:50,50:51})
}
def orthogonal(x):
 u,_,vt=np.linalg.svd(x)
 return u@vt
def swing(v,w):
 v=v/np.linalg.norm(v);w=w/np.linalg.norm(w)
 c=np.dot(v,w)
 assert c>-.99999
 x,y,z=np.cross(v,w)
 k=np.array([[0,-z,y],[z,0,-x],[-y,x,0.]])
 return np.eye(3)+k+k@k/(1+c)
def bake_xd(z,variant=False):
 args=mapped(z,RIGS[z]) if variant else RIGS[z]
 root=args['root'];frames=args['frames'];names=args['names']
 dex,clip=NATIVE[z]
 actor,rest,_=(pbr if variant else native)(dex)
 sk,motion=source(dex,clip)
 src,par=zbody.order_bones(sk)
 sv=zbody.sample(src,par,motion,frames).astype(float)
 base=zbody.sample(src,par,{'frames':1,'bones':{}},1)[0].astype(float)
 indices={b['name']:i for i,b in enumerate(src)}
 parent=np.array([b.parent for b in actor.joints],'<i4')
 if z==701:
  # Snorlax is lying flat in XD's battle idle. Establish its upright
  # neutral space before following the vault and dive.
  rot=np.array([[1.,0,0],[0,0,-1.],[0,1.,0]])
  rest[2:,:,3]-=rest[root,:,3].copy()
  rest[2:]=rot@rest[2:]
  rest[2:,1,3]+=5.8
 pose=np.broadcast_to(rest,(frames,)+rest.shape).copy()
 delta=np.tile(np.eye(3),(frames,len(rest),1,1))
 for i,p in enumerate(parent):
  if i in names:
   key=indices[names[i]]
   rotation=orthogonal(sv[:,key,:,:3])@orthogonal(base[key,:,:3]).T
   if i in args['align']:
    end=args['align'][i]
    aim=indices[names[end]]
    rotation=rotation@swing(rest[end,:,3]-rest[i,:,3],base[aim,:,3]-base[key,:,3])
   delta[:,i]=rotation
  elif p>=0:delta[:,i]=delta[:,p]
  pose[:,i,:,:3]=delta[:,i]@rest[i,:,:3]
  if p>=0:
   pose[:,i,:,3]=pose[:,p,:,3]+delta[:,p]@(rest[i,:,3]-rest[p,:,3])
 # Keep each grounded silhouette just above the existing arena. This is a
 # local contact correction only. ZFX supplies the authored multi-axis arc.
 skin=measure.Skin(actor)
 floor=np.array([np.min(skin.points(m)[:,1]) for m in pose])
 if dex==143:
  lift=np.maximum(-floor,0)
 elif dex==151:
  lift=np.zeros(frames)
 else:lift=np.maximum(-floor,0).clip(0,1.)
 lift=np.convolve(np.pad(lift,(2,2),mode='edge'),[.07,.22,.42,.22,.07],mode='valid')
 pose[:,1:,1,3]+=lift[:,None]
 assert np.allclose(pose[:,0],np.eye(4)[:3],atol=.0001)
 assert np.isfinite(pose).all()
 print(z,dex,len(pose),len(rest),'ground range',floor.min().round(2),floor.max().round(2),'lift',lift.max().round(2))
 return (z,dex,parent,pose.astype('<f4'),0 if variant else 1)
