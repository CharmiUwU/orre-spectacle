"""Adapt the existing Scarlet converter to untextured skinning and rigid meshes."""
from pathlib import Path
import sys,os,tempfile,json,struct,hashlib
import numpy as np
R=Path(os.environ['ORRE_RUN'])/'ordinary/reserve'
sys.path.insert(0,str(Path(__file__).resolve().parent))
from propmesh import Archive,trinity,body_matrices,aligned
from locators import event
def dump(p,d):
 p.write_text(json.dumps(d,indent=1,allow_nan=False)+'\n')
def sha(b):return hashlib.sha256(b).hexdigest()
def material(m):
 # No diffuse map on either prop. The tail is emissive with a Fresnel edge.
 # The press uses three base colors under the port's ordinary shading ramp.
 f=m['floats'];v=m['vec4']
 lit=m['shader'][0][1]['EnableLighting']=='True'
 ramp=bytes(round(255*min(1,max(0,(j/63.-.29)/.34))) for j in range(64)) if lit else bytes([255]*64)
 return struct.pack('>3f3f3fff3ffi',*v['BaseColor'][:3],.50,.49,.55,*v['RimColor'][:3],f['RimPower'],f['RimIntensity'],0.,0.,0.,1.,-1)+ramp

def place(n,dst,model):
 events=json.loads((dst/'events.json').read_text())['events']
 who='press' if n==912 else 'guide'
 q=sorted([x for x in events if x['selected'] and x['target']==who],key=lambda x:x['start'])
 ev=[]
 for x in q:
  c=x['command'];a=x['args']
  if c=='Model/SetVisibility':
   if a['Visibility']:start=x['start']
   else:end=x['start']-1
  elif c=='Animation/SetTrigger':
   assert a['Trigger']=='move'
   trigger=x['start']
  elif c=='GameObject/SetTranslation':
   xyz=[round(100.*t,5) for t in a['Translation']]
   target=int(a['Target']=='DEF')
   point=0
   if a['Node']=='eff_front01':
    xyz[2]+=32.
    point=31
   else:assert not a['Node']
   ev.append(event(x,125,xyz,i0=target,i1=point))
  elif c=='GameObject/SetRotation':ev.append(event(x,129,a['Rotation'],mode=int(a['isRelative'])))
  elif c=='GameObject/SetRotationByTarget':
   assert a['Target']=='DEF'
   ev.append(event(x,129,a['Offset']))
  elif c=='GameObject/SetScale':ev.append(event(x,128,a['Scale']))
 obj=dict(group=220,mi=0,a=start,b=end,mstart=trigger,speed=1.,size=0,events=ev)
 dump(dst/'props.json',dict(models=[model],objects=[obj]))
 return obj

def render(n,name):
 dst=R/'deliver'/str(n)
 fs=Archive()
 folder=f'effect/battle_ew/ew{n:04d}/{name}/'
 mdl=trinity.load(fs,folder,name,512)
 assert not mdl['material_textures']
 for ext in ['tracn','tracs','tracl','tracp','tracr','tracm']:
  assert fs.read(folder+name+'.'+ext)
 motion=trinity.read_motion(fs.read(folder+name+'.tranm'),fps_out=60,unit=100.)
 nf=1+motion['frames'];sk=mdl['skeleton']
 mats=mdl['materials_raw']
 for m in mats.values():
  for key,fn in m['maps'].items():
   assert key=='NormalMap'
   tex=fs.read(folder+fn)
   assert tex and tex[:4]==b'BNTX'
 # There are no skin channels in the press. Each piece is in the local space
 # of its corresponding shape joint. Assign its named rigid transform directly.
 # Tail vertices already occupy model space, so the skin includes inverse bind.
 if n==912:
  index={b['name']:i for i,b in enumerate(sk)}
  for me in mdl['meshes']:
   bn=me['shape'].split('_shape')[0]
   me['weights']=[[(index[bn],1.)]]*len(me['positions'])
 used=sorted({i for me in mdl['meshes'] for weight in me['weights'] for i,v in weight if v>0})
 nb=len(used)
 assert nb==(8 if n==912 else 6)
 inv=np.linalg.inv(body_matrices(sk,None,0)[used]) if n==880 else np.eye(4)
 worlds=np.stack([body_matrices(sk,motion,f)[used] for f in range(nf)])
 anim=(worlds@inv)[:,:,:3,:]
 assert np.isfinite(anim).all()
 uv=[uv for me in mdl['meshes'] for uv in (me['uv0'] or [(0.,0.)]*len(me['positions']))]
 gx=bytearray(np.asarray(uv,'>f4').tobytes())
 gx+=bytes(aligned(len(gx))-len(gx))
 sub=bytearray();pos=[];nrm=[];skin=bytearray();nidx=0
 for me in mdl['meshes']:
  base=len(pos)
  pos.extend(me['positions']);nrm.extend(me['normals'])
  for weights in me['weights']:
   pairs=[(used.index(i),v) for i,v in weights if v>0.]
   assert 1<=len(pairs)<=4
   pairs+=[(0,0.)]*(4-len(pairs))
   scale=255./sum(v for i,v in pairs)
   vals=[round(v*scale) for i,v in pairs]
   vals[vals.index(max(vals))]+=255-sum(vals)
   skin.extend(bytes([i for i,v in pairs]+vals))
  idx=[base+i for triangle in me['triangles'] for i in triangle]
  assert min(idx)==base and max(idx)==len(pos)-1 and len(idx)<=65535
  offset=len(gx);nidx+=len(idx)
  # Untextured GX records carry three indices, for position and both colors.
  gx+=struct.pack('>BH',0x97,len(idx))
  gx+=np.repeat(np.asarray(idx),3).astype('>u2').tobytes()
  gx+=bytes(aligned(len(gx))-len(gx))
  sub+=struct.pack('>4I',offset,len(gx)-offset,list(mats).index(me['material']),0)
 nv=len(pos)
 assert nv==len(nrm)==len(skin)//8
 low=bytearray(0x30)
 def add(b):
  at=len(low);low.extend(b);return at
 p=add(np.asarray(pos,'>f4').tobytes());norm=add(np.asarray(nrm,'>f4').tobytes());u=add(skin)
 add(bytes(aligned(len(low),16)-len(low)))
 a=add(anim.astype('>f4').tobytes())
 att=add(np.eye(4)[:3,:].astype('>f4').tobytes()*nf)
 subs=add(sub);mat=add(b''.join(material(m) for m in mats.values()))
 tex=add(bytes(64))
 struct.pack_into('>12I',low,0,p,norm,u,a,att,subs,mat,tex,len(mats),0,0,0)
 (dst/(name+'.low')).write_bytes(low);(dst/(name+'.gx')).write_bytes(gx)
 model=dict(name=name,nv=nv,nb=nb,nf=nf,nsub=len(mdl['meshes']),flags=0,attach=0xffffffff,
            dyn=aligned(nv*20),low=name+'.low',gx=name+'.gx')
 dump(dst/'model.json',model)
 obj=place(n,dst,model)
 # Re-read all skinned samples, comparing bone positions to the source.
 low=(dst/model['low']).read_bytes()
 p,norm,u,a,att,subs,mat,tex,nm,nt,_,_=struct.unpack_from('>12I',low,0)
 B=np.frombuffer(low,'>f4',nf*nb*12,a).reshape(nf,nb,3,4)
 P=np.frombuffer(low,'>f4',nv*3,p).reshape(nv,3)
 N=np.frombuffer(low,'>f4',nv*3,norm).reshape(nv,3)
 skn=np.frombuffer(low,'u1',nv*8,u).reshape(nv,8)
 assert np.isfinite(P).all() and np.isfinite(N).all() and nm==len(mats) and nt==0 and (skn[:,4:].sum(1)==255).all() and skn[:,:4].max()<nb
 assert np.allclose(B,anim,rtol=1.e-6,atol=1.e-5)
 gx=(dst/model['gx']).read_bytes()
 offset=0
 for j,me in enumerate(mdl['meshes']):
  dl,size,mt,flags=struct.unpack_from('>4I',low,subs+16*j)
  head,num=struct.unpack_from('>BH',gx,dl)
  assert head==0x97 and flags==0 and dl%32==size%32==0 and dl+size<=len(gx)
  idx=np.frombuffer(gx,'>u2',num*3,dl+3).reshape(-1,3)
  assert np.array_equal(idx[:,0],offset+np.array(me['triangles']).ravel()) and (idx==idx[:,:1]).all()
  assert list(mats)[mt]==me['material']
  offset+=len(me['positions'])
 assert offset==nv
 h=np.c_[P,np.ones(nv)];samples=[]
 for t in range(nf):
  bones=B[t][skn[:,:4]]
  skinning=np.einsum('nkij,nj,nk->ni',bones,h,skn[:,4:]/255.)
  assert np.isfinite(skinning).all()
  samples.append(np.stack([skinning.min(0),skinning.max(0)]))
 if n==912:
  jleft,jright=[next(i for i,b in enumerate(used) if sk[b]['name']==nm) for nm in ('plate_sl','plate_sr')]
  span=B[:,jright,0,3]-B[:,jleft,0,3]
  assert span[0]>280 and 100<span[20]<120 and (span>0).all()
  probe={'plate_gap_cm':{str(f):float(span[f]) for f in [0,15,20,59]}}
 else:
  assert np.ptp(B[:,0,1,3])>20
  probe={'tail_root_vertical_travel_cm':float(np.ptp(B[:,0,1,3]))}
 src=dict(files=fs.files,name=name,verts=nv,bones=nb,frames=nf,triangles=nidx//3,materials=mats,
          skin_joints=[sk[i]['name'] for i in used],motion_samples=nf*nv,probe=probe,visibility=[obj['a'],obj['b']],trigger=obj['mstart'],
          frame_bounds_cm=np.asarray(samples).round(4).tolist(),sha256={'.low':sha(low),'.gx':sha(gx)})
 dump(dst/'model-source.json',src)
 print(n,nv,nb,nf,model['nsub'],nidx//3,probe)
for n,name in [(880,'ew0880_tail'),(912,'ew0912_press')]:render(n,name)
