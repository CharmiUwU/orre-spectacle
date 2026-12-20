"""Adapt the player's Ultra Sun dance tracks to XD's two in-battle trainer rigs.

The trainer and partner use separate cameras.  Scripted handoffs and total
durations come from each USUM sequence, at two retraces per source frame.
"""
import zsource
from zsource import *
import json, hashlib

# SESD intro ID, total 60 Hz retraces, 30 Hz handoff frame, camera clip.
# Deliberately include Pikashunium Z in case the game later enables its crystal.
SPECIAL = {
  658:(966,770,258,803), 702:(968,570,140,750), 701:(970,690,165,766),
  703:(972,630,161,775), 695:(974,596,137,755), 696:(976,614,145,849),
  697:(978,570,121,729), 700:(980,570,110,808), 698:(982,598,135,829),
  699:(984,610,126,784), 719:(986,614,173,822), 726:(988,900,193,659),
  728:(992,630,134,707), 727:(996,630,119,678), 725:(1002,630,134,636),
  724:(1006,630,151,610), 723:(1010,1000,240,599)
}
DANCE = [(0,(929+i,582,137,866)) for i in range(18)]+list(SPECIAL.items())

def motion_id(script):
    raw = zsource.cartridge.garc('/a/0/8/8').get_entry(script)
    for i in range(16,len(raw)-28,4):
        start,end,g,c,ref,idx,loop=struct.unpack_from('<7I',raw,i)
        if start==end==0 and c>>16==0xa1 and ref==4 and loop==0 and 1232<=idx<=1318:
            return idx
    raise ValueError('no trainer clip in %d'%script)

def norm(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)

def axes(x,y):
    x,y=np.broadcast_arrays(x,y)
    x=norm(x)
    z=norm(np.cross(x,y))
    return np.stack([x,np.cross(z,x),z],-1)

def smoothstep(a,b,x):
    v=np.clip((x-a)/(b-a),0.,1.)
    return v*v*(3-2*v)

def rot_for(j,k,to,origin,delta,pos):
    # Minimal change of the inherited rotation that aligns a limb.
    a,b=norm(mv(delta,pos[k]-pos[j])),norm(to-origin)
    cross=np.cross(a,b)
    angles=np.arctan2(np.linalg.norm(cross,axis=1),(a*b).sum(axis=1))
    return axis(norm(cross)*(.5*angles[:,None]))@delta

def solve(shoulder,target,normal,a,b):
    v=norm(target-shoulder)
    reach=np.linalg.norm(target-shoulder,axis=-1,keepdims=True)
    reach=np.clip(reach,abs(a-b)+.01,a+b-.001)
    extent=(a*a-b*b+reach*reach)/(2*reach)
    bend=norm(np.cross(v,normal))
    mid=shoulder+extent*v+np.sqrt(np.maximum(a*a-extent*extent,0))*bend
    return mid, shoulder+v*reach

def adapt(name,q,ref):
    rest,parents=xd(name)
    pos=rest[:,:,3]
    wes = name=='wes'
    if wes:
        waist,chest,neck,head=23,25,33,34
        left,right=(26,27,28,29,30),(39,40,41,42,43)
        legs=[(46,47,48,50,51),(52,53,54,56,57)]
    else:
        waist,chest,neck,head=16,20,35,36
        left,right=(25,27,28,30,31),(57,59,60,62,63)
        legs=[(75,76,77,79,80),(69,70,71,73,74)]
    # The body-height and arm-length ratios differ in XD. Match the wrist
    # contact targets in shoulder space while maintaining rigid bone lengths.
    unit=.122 if wes else .086
    legunit=.123 if wes else .079
    mot=np.tile(rest,(len(q['Waist']),1,1,1))
    def place(j,R,to,indices=None):
        if indices is None:
            indices=[j]
            for k,p in enumerate(parents):
                if p in indices:indices.append(k)
        mot[:,indices,:,:3]=R[:,None]@rest[indices,:,:3]
        mot[:,:,:,3][:,indices]=to[:,None]+np.einsum('fij,nj->fni',R,pos[indices]-pos[j])
    def at(j):return mot[:,j,:,3].copy()
    neutral_arm_middle=(pos[left[1]]+pos[right[1]])/2
    shoulder=(q['LArm']+q['RArm'])/2
    base_m=axes(pos[left[1]]-pos[right[1]],pos[neck]-pos[waist])
    body_m=axes(q['LArm']-q['RArm'],q['Neck']-q['Waist'])
    tilt=body_m@base_m.T
    pelvis=axes(q['LThigh']-q['RThigh'],q['Spine2']-q['Waist'])
    ground=np.min(np.minimum(q['LFoot'][:,1],q['RFoot'][:,1]))-10.1
    # Snorlax lifts its trainer in its partner animation. Rebase this
    # specific take on the XD terrain, retaining the authored gesture.
    floor=ground if ground>50 else 0.
    root=q['Waist'].copy()*legunit
    root[:,1]=(q['Waist'][:,1]-floor-68.7)*legunit+(7.65 if wes else 4.97)
    place(waist,pelvis,root)
    if wes:
        place(6,pelvis,root+mv(pelvis,pos[6]-pos[waist]))
    else:
        place(15,pelvis,root,[15])
    span=np.linalg.norm(neutral_arm_middle-pos[waist])
    center=root+norm(shoulder-q['Waist'])*span
    place(chest,tilt,center+mv(tilt,pos[chest]-neutral_arm_middle))
    if wes:place(24,tilt,(root+at(chest))*.5,[24])
    headbasis=axes(-ref['Head'][:,:,1],ref['Head'][:,:,0])
    resthead=axes(pos[left[1]]-pos[right[1]],pos[head]-pos[neck])
    place(head,headbasis@resthead.T,at(head))
    contacts=[]
    for side,(clav,arm,elbow,wrist,tip),leg in zip('LR',[left,right],legs):
        # Two-bone IK uses the source's shoulder hinge, even on a straight arm.
        a,b=np.linalg.norm(pos[arm]-pos[elbow]),np.linalg.norm(pos[wrist]-pos[elbow])
        normal=-ref[side+'Arm'][:,:,1]
        armunit=(a+b)/38.54
        s=center+(q[side+'Arm']-shoulder)*(.112 if wes else .09)
        w=center+(q[side+'Hand']-shoulder)*armunit
        # Preserve the crossover of the wrists just ahead of Michael's
        # larger face, including his goggles. No adjustment on wide poses.
        clearance=(1-smoothstep(0,24,np.abs(q[side+'Hand'][:,0])))*smoothstep(80,107,q[side+'Hand'][:,1]-floor)
        w[:,2]+=(.1 if wes else .22)*clearance
        # Michael's headband protrudes into the rear fist in the stock
        # crossed-wrist pose. Give both hands clearance in front of his
        # face, then taper to the motion trajectory as the arms open.
        first=(1-smoothstep(18,37,np.arange(len(w))))*clearance
        w[:,2]+=(.22 if wes else (.64 if side=='L' else .81))*first
        if not wes:
            w[:,1]-=.18*first
            w[:,0]+=(.11 if side=='L' else -.11)*first
        target,actual=solve(s,w,normal,a,b)
        contacts.append(np.linalg.norm(actual-w,axis=1)/unit)
        srcnormal=norm(np.cross(pos[elbow]-pos[arm],pos[wrist]-pos[elbow]))
        rc=rot_for(clav,arm,s,at(clav),tilt,pos)
        place(clav,rc,at(clav))
        up=axes(target-s,normal)@axes(pos[elbow]-pos[arm],srcnormal).T
        place(arm,up,s)
        if not wes:place(arm-1,rc,s,[arm-1])
        low=axes(actual-target,normal)@axes(pos[wrist]-pos[elbow],srcnormal).T
        place(elbow,low,target)
        hand=ref[side+'Hand']
        sx=1. if wes else -1.
        sz=sx if side=='L' else -sx
        rot=hand@np.diag([sx,sx*sz,sz])@rest[wrist,:,:3].T
        place(wrist,rot,actual)
        if not wes:place(wrist-1,low,actual,[wrist-1])
        hip,thigh,knee,ankle,toe=leg
        upper=root+mv(pelvis,pos[hip]-pos[waist])
        foot=q[side+'Foot'].copy()*legunit
        foot[:,1]=(q[side+'Foot'][:,1]-10.2-floor)*legunit+(1.65 if wes else .72)
        kn,ank=solve(upper,foot,ref[side+'Thigh'][:,:,1],np.linalg.norm(pos[thigh]-pos[knee]),np.linalg.norm(pos[ankle]-pos[knee]))
        place(hip,pelvis,upper)
        rt=rot_for(thigh,knee,kn,upper,pelvis,pos)
        place(thigh,rt,upper)
        rk=rot_for(knee,ankle,ank,kn,rt,pos)
        place(knee,rk,kn)
        rf=axes(ref[side+'Foot'][:,:,1],ref[side+'Foot'][:,:,2])@rest[ankle,:,:3].T
        place(ankle,rf,ank)
        if not wes:place(ankle-1,rk,ank,[ankle-1])
    if not wes:
        for j,k in [(3,73),(4,79),(5,31),(6,31),(7,63),(8,63),(21,62),(22,30)]:
            mot[:,j]=mot[:,k]
    else:
        for j,k in [(59,50),(61,56)]:
            mot[:,j]=mot[:,k]
    # Seal checks on the local animation before packing it for the renderer.
    assert np.all(np.isfinite(mot))
    R=mot[:,:,:,:3]
    assert np.min(np.linalg.det(R))>.96
    step=np.degrees(np.arccos(np.clip(((R[1:]*R[:-1]).sum(axis=(2,3))-1)/2,-1,1)))
    return mot,dict(unit=unit,head_step_deg=float(step[:,head].max()),worst_deg=float(step.max()),
        step_at=list(map(int,np.unravel_index(np.argmax(step),step.shape))),
        peak_reach_error_cm=float(np.max(contacts)),head_y=float(mot[0,head,1,3]))
    
def cameras(ar):
    # Archive 087 entries 866, 867, 868 are the source cameras. In 4:3
    # leave additional margin on the lens and follow the animated trainer.
    out=[]
    for idx,n in [(866,274),(867,120),(868,188)]:
        c=camera(ar.get_entry(idx),np.arange(n)*.5)
        pos=c[:,7:]
        # Trainer local positions and relative Pokémon shot positions.
        z=xyz(c[:,4:7])[:,:,2]
        at=pos-z*np.linalg.norm(pos[:,[0,2]],axis=1)[:,None]
        F=np.degrees(c[:,2])
        if idx==866:
            f=np.arange(n)*.5
            # Keep the face above crossed wrists and both arms in 4:3.
            F*=1.35-.19*smoothstep(36,60,f)
            F+=3.5*(1-smoothstep(10,17,f))
            at[:,1]-=3.5*(1-smoothstep(22,53,f))
            # Preserve the orbit but limit how far the trainer drifts.
            at[:,[0,2]]*=.25
        else:
            # Original wide reveal follows the central Z symbol as the charge travels.
            at[:,[0,2]]*=.20
            F*=1.12
        out.append(np.column_stack([pos,at,F]))
    return np.concatenate(out)

def signature_camera(ar,nat,clip_id,trainer,total):
    # Decode the signature's own lens, height and orbit. Adapt the
    # camera's focus and distance for XD's independent trainer rig. Our
    # partner has no shared root (e.g. no Snorlax under the trainer).
    t=np.arange(trainer)*.5
    c=camera(ar.get_entry(clip_id),t)
    eye=c[:,7:].copy()
    if nat in (696,697,698,699,700):eye[:,2]+=426.71
    if nat==658:eye[:,0]+=67.26
    if nat==701:eye[:,1]-=110
    z=xyz(c[:,4:7])[:,:,2]
    # Project to the plane through the trainer's center.
    d=((eye-[0,83,0])*z).sum(axis=1)
    at=eye-z*d[:,None]
    at[:,0]=16*np.tanh(at[:,0]/50)
    at[:,2]=10*np.tanh(at[:,2]/20)
    y=at[:,1]
    if nat==701:
        y=112-38*smoothstep(0,135,t)
    at[:,1]=np.clip(y,65,111)
    # Keep sufficient space around both hands during the windup.
    F=np.degrees(c[:,2])
    half=d*np.tan(np.deg2rad(F*.5))
    min_span=36+20*smoothstep(14,44,t)+24*smoothstep(44,98,t)
    half=np.clip(half*1.12,min_span,112)
    F=np.clip(F*1.15,24,60)
    distance=half/np.tan(np.deg2rad(F*.5))
    eye=at+z*distance[:,None]
    eye[:,1]=np.maximum(eye[:,1],14.)
    pose=np.column_stack([eye,at,F])
    # Use every signature's own partner camera cut, lens and direction.
    # Reframe the stationary XD battle actor at the center of each shot.
    # Most sources keep a fixed lens around their original partner's root.
    follow={702:[(230,751)],701:[(250,767)],703:[(310,776)],695:[(144,756)],
            697:[(121,730)],726:[(193,660)],728:[(134,709)],727:[(119,679)],
            725:[(134,637)],723:[(240,600),(421,601)]}
    ticks=total-trainer
    second=np.zeros((ticks,10))
    time=np.arange(trainer,total)*.5
    for cut,key in [(0,clip_id)]+follow.get(nat,[]):
        sample=time-cut
        use=sample>=0
        second[use]=camera(ar.get_entry(key),sample[use])
    fov=np.clip(np.degrees(second[:,2])*1.12,22,61)
    axis_z=xyz(second[:,4:7])[:,:,2]
    if nat==703:
        # The Mew orbit crosses Euler poles. Use the horizontal trajectory
        # around the shared origin to retain the same uninterrupted turn.
        axis_z=norm(second[:,7:]-[0,222,0])
    if nat==658:
        # The Pikachu shoulder cut is at source frame 259.
        axis_z[:2]=axis_z[2]
    axis_z[:,1]=np.clip(axis_z[:,1],-.145,.60)
    phase=np.arange(ticks)/(ticks-1)
    # Start wide for the streak of energy. Follow it to the partner, let
    # the flare bloom, then settle for the reaction and the battle call.
    extent=124-24*smoothstep(0.,.42,phase)+9*smoothstep(.42,.58,phase)-12*smoothstep(.57,1.,phase)
    if nat==723:
        extent=112+16*smoothstep(230,354,np.arange(ticks))
    if nat in (658,702,703,719,727):extent*=.87
    distance=extent/np.tan(np.deg2rad(fov*.5))
    eye=norm(axis_z)*distance[:,None]
    if nat in (658,726,702):
        # Smooth the partner reveal after the cut, especially the quick
        # pullback on the first two frames of Catastropika.
        kernel=np.exp(-.5*(np.arange(-12,13)/5.)**2)
        win=kernel/kernel.sum()
        eye=np.stack([np.convolve(np.pad(a,12,'edge'),win,'valid') for a in eye.T],axis=1)
        fov=np.convolve(np.pad(fov,12,'edge'),win,'valid')
    eye[:,1]=np.maximum(eye[:,1],-28.)
    charge=np.column_stack([eye,np.zeros((ticks,3)),fov])
    return np.vstack([pose,charge])

def take(bones,ar,key,n):
    # The first segment is the actual 30 Hz gesture. Continue hero holds
    # using the matching slot-4 loop whenever it occurs before the cut.
    segments={1267:(206,1268),1236:(137,1237)}.get(key)
    steps=[(0,key,n)]
    if segments:
        tick=2*segments[0]
        steps=[(0,key,tick),(tick,segments[1],n)]
    samples=[]
    for start,idx,end in steps:
        m=clip(ar,idx)
        t=np.arange(end-start,dtype=float)
        times=t*.5
        if start:times%=m['frames']
        # Smooth the fastest wrist rolls without displacing their contacts.
        center={1234:199,1313:201,1289:39,1308:199,1267:165,1309:205}.get(idx)
        if center:
            sample=np.interp(t-center,[-1000,-15,-3,3,15,1000],[-1000,-15,-1.4,1.4,15,1000])+center
            times=np.interp(sample,t,times)
        samples.append(poses(bones,m,times))
    q,ref=[{name:np.concatenate([x[i][name] for x in samples]) for name in samples[0][i]} for i in range(2)]
    if segments:
        # The loop clip may differ from the terminal gesture by an entire
        # wrist turn. Reconcile positions and rotations over eight retraces.
        cut=2*segments[0]
        l,r=cut-5,cut+5
        u=smoothstep(l,r,np.arange(l+1,r))
        for j,basis in ref.items():
            q[j][l+1:r]=q[j][l]+(q[j][r]-q[j][l])*u[:,None]
            rel=basis[l].T@basis[r]
            spin=rel[[2,0,1],[1,2,0]]-rel[[1,2,0],[2,0,1]]
            theta=np.arccos(np.clip((np.trace(rel)-1)*.5,-1,1))
            basis[l+1:r]=basis[l]@axis(norm(spin)*(.5*theta*u[:,None]))
    return q,ref

def adjusted_camera(cameras,takes):
    # A 4:3 lens must hold both XD rigs. Estimate the exact projected
    # clearance of each wrist and the head, allowing for hair and gloves.
    cams=cameras.copy()
    count=len(takes['michael'])
    eye,at,fov=cams[:count,:3],cams[:count,3:6],cams[:count,6]
    look=norm(at-eye)
    right=norm(np.cross(look,[0,1,0]))
    up=np.cross(right,look)
    basis=np.stack([right,up,look],axis=1)
    need=np.zeros(count)
    for name,mot in takes.items():
        if name=='wes':
            idx,cm,extra=[34,29,42],.122,0
        else:
            idx,cm,extra=[36,30,62],.086,2
        loc=mot[:,:,:,3][:,idx]/cm-eye[:,None]
        projected=basis@loc.swapaxes(1,2)
        radius=np.array([17,11.5,11.5])
        xy=(np.abs(projected[:,:2])+radius)*np.array([.75,1])[None,:,None]
        depth=xy.max(axis=1)/(.95*np.tan(np.deg2rad(fov+extra)*.5)[:,None])
        need=np.maximum(need,(depth-projected[:,2]).max(axis=1))
    # Smooth across the windup. Envelope filtering prevents a brief
    # crossing from becoming a jarring one-frame lens correction.
    spread=np.lib.stride_tricks.sliding_window_view(np.pad(need,14,'edge'),29).max(axis=1)
    kernel=np.exp(-.5*(np.arange(-14,15)/7.)**2)
    retreat=np.convolve(np.pad(spread,14,'edge'),kernel/kernel.sum(),'valid')
    # Keep the opening tight while preserving Michael's tall hair crest.
    initial=1-smoothstep(24,66,np.arange(count))
    eye[:,1]+=initial*3.8
    at[:,1]+=initial*3.8
    retreat=np.maximum(retreat,initial*10.5)
    eye-=look*retreat[:,None]
    return cams

def main(out):
    bones,ar=data()
    common=cameras(ar)
    assert len(common)==582 and np.isfinite(common).all()
    reports=[]
    out.mkdir(exist_ok=True)
    tmp=out/'trainer-z.bin.tmp'
    with tmp.open('wb') as f:
        f.write(struct.pack('<4s5I',b'ZDNC',2,len(DANCE),516,1000,2))
        for name in ['michael','wes']:
            rest,parents=xd(name)
            f.write(struct.pack('<IfII',len(parents),.086 if name=='michael' else .122,30 if name=='michael' else 29,28))
            f.write(parents.astype('<i4').tobytes())
        for i,(nat,(script,total,cut,camera_id)) in enumerate(DANCE):
            key=motion_id(script)
            n=2*cut
            cams=signature_camera(ar,nat,camera_id,n,total) if nat else common
            assert len(cams)==total and np.isfinite(cams).all()
            assert np.min(cams[:,6])>5 and np.max(cams[:,6])<100
            f.write(struct.pack('<5I',nat,script,key,n,total))
            takes={}
            q,ref=take(bones,ar,key,n)
            for name in ['michael','wes']:
                mot,stats=adapt(name,q,ref)
                takes[name]=mot
                reports.append(dict(name=name,idx=i,move=nat,script=script,motion=key,camera=camera_id,pose=n,frames=total,**stats))
                print(name,script,key,round(stats['worst_deg'],1),stats['step_at'],round(stats['head_step_deg'],1),round(stats['head_y'],1),flush=True)
            cams=adjusted_camera(cams,takes)
            f.write(cams.astype('<f4').tobytes())
            for mot in takes.values():
                f.write(mot.astype('<f4').tobytes())
    tmp.replace(out/'trainer-z.bin')
    (out/'dance-report.json').write_text(json.dumps(reports,indent=2))
    print(hashlib.sha256((out/'trainer-z.bin').read_bytes()).hexdigest())
