"""Sample Sword's joint animation in the two existing XD rigs, without a trainer mesh."""
from pathlib import Path
import struct,sys
import numpy as np
from scipy.spatial.transform import Rotation
from .max_trainer import _base
from .max_playback import cameras
import zsource
N=450

def norm(x):
    return x/np.maximum(np.linalg.norm(x,axis=-1,keepdims=True),1e-10)

def axes(x,y):
    x=norm(x); z=norm(np.cross(x,y))
    return np.stack([x,np.cross(z,x),z],axis=-1)

def align(a,b):
    a,b=norm(a),norm(b)
    v=np.cross(a,b)
    angle=np.arctan2(np.linalg.norm(v,axis=-1),(a*b).sum(axis=-1))
    return Rotation.from_rotvec(norm(v)*angle[...,None]).as_matrix()

def mv(m,v):
    return np.einsum('...ij,...j->...i',m,v)

def bake(name,scale,pc):
    rest,parents=zsource.xd(name)
    n=len(rest)
    pos=rest[:,:,3]
    model,pose=_base(pc)
    q={b['name']:pose[:,i,:3,3].copy()*scale for i,b in enumerate(model['skeleton'])}
    ref={b["name"]:pose[:,i,:3,:3] for i,b in enumerate(model["skeleton"])}
    assert pose.shape[0]==N
    dest=np.tile(rest,(N,1,1,1))
    # Each index refers to a bone group of the XD trainer on the battlefield.
    # Rotation deltas operate on the rig's actual reference matrices.
    wes=name=='wes'
    if wes:
        waist,chest,neck,head=23,25,33,34
        left=(26,27,28,29,30)
        right=(39,40,41,42,43)
        legs=[(46,47,48,50,51),(52,53,54,56,57)]
    else:
        waist,chest,neck,head=16,20,35,36
        left=(25,27,28,30,31)
        right=(57,59,60,62,63)
        legs=[(75,76,77,79,80),(69,70,71,73,74)]
    def descendants(j):
        keep=[j]
        for i,p in enumerate(parents):
            if p in keep:keep.append(i)
        return keep
    def place(j,R,to,ids=None):
        indices=descendants(j) if ids is None else ids
        dest[:,indices,:,:3]=R[:,None]@rest[indices,:,:3]
        dest[:,:,:,3][:,indices]=to[:,None]+np.einsum('fij,nj->fni',R,pos[indices]-pos[j])
    def at(j):return dest[:,j,:,3].copy()
    pelvis=axes(q['LThigh']-q['RThigh'],q['Spine1']-q['Waist'])
    body=axes(q['LArm']-q['RArm'],q['Neck']-q['Waist'])
    restbody=axes(pos[left[1]]-pos[right[1]],pos[neck]-pos[waist])
    spine=body@restbody.T
    # Match the hip and shoulder landmarks individually. Keep XD's hands,
    # jacket, goggles, hair, face and shoes attached to their own chains.
    base=q['Waist'].copy()
    place(waist,pelvis,base)
    if wes:
        place(6,pelvis,base+mv(pelvis,pos[6]-pos[waist]))
    else:
        place(15,pelvis,base,[15])
    middle=(q['LArm']+q['RArm'])*.5
    chestpos=middle+mv(spine,pos[chest]-(pos[left[1]]+pos[right[1]])*.5)
    place(chest,spine,chestpos)
    if wes:place(24,spine,(base+chestpos)*.5,[24])
    # Sword head-local X points up and negative Y points left. The neck
    # vector is unstable during the bow and cannot define head pitch.
    headbasis=axes(-ref['Head'][:,:,1],ref['Head'][:,:,0])
    resthead=axes(pos[left[1]]-pos[right[1]],pos[head]-pos[neck])
    place(head,headbasis@resthead.T,at(head))
    contacts=[]
    for side,(clav,arm,elbow,wrist,tip),leg in zip('LR',[left,right],legs):
        # Match the ball-hand contact first. Resolve the elbow to the Sword
        # bend plane with XD upper-arm and forearm lengths (analytic 2-bone IK).
        s=q[side+'Arm']
        w=q[side+'Hand']
        a=np.linalg.norm(pos[arm]-pos[elbow]); b=np.linalg.norm(pos[wrist]-pos[elbow])
        v=norm(w-s)
        d=np.linalg.norm(w-s,axis=-1,keepdims=True)
        d=np.clip(d,abs(a-b)+.01,a+b-.005)
        l=(a*a-b*b+d*d)/(2*d)
        # Use the upper arm's local hinge even on a full extension frame.
        normal=-ref[side+'Arm'][:,:,1]
        bend=norm(np.cross(v,normal))
        restplane=norm(np.cross(pos[elbow]-pos[arm],pos[wrist]-pos[elbow]))
        target=s+l*v+np.sqrt(np.maximum(a*a-l*l,0))*bend
        actual=s+v*d
        contacts.append(np.linalg.norm(actual-w,axis=1)/scale)
        # Preserve the natural roll inherited from each parent's world basis.
        def aim(j,k,to,origin,delta):
            return align(mv(delta,pos[k]-pos[j]),to-origin)@delta
        rc=aim(clav,arm,s,at(clav),spine)
        place(clav,rc,at(clav))
        up=axes(target-s,normal)@axes(pos[elbow]-pos[arm],restplane).T
        place(arm,up,s)
        if not wes:place(arm-1,rc,s,[arm-1])
        low=axes(actual-target,normal)@axes(pos[wrist]-pos[elbow],restplane).T
        place(elbow,low,target)
        # The two XD characters have different wrist conventions. Map
        # each palm's long axis and thumb axis to the ball-hand socket.
        hand=ref[side+'Hand']
        sx=1.0 if wes else -1.0
        sz=sx if side=='L' else -sx
        rot=axes(hand[:,:,0],hand[:,:,1])@np.diag([sx,sx*sz,sz])@rest[wrist,:,:3].T
        place(wrist,rot,actual)
        if not wes:place(wrist-1,low,actual,[wrist-1])
        # Legs stay grounded through the dip and follow-through.
        hip,thigh,knee,ankle,toe=leg
        upper=q[side+'Thigh']; lower=q[side+'Leg']; foot=q[side+'Foot']
        rt=aim(thigh,knee,lower,upper,pelvis)
        place(hip,pelvis,upper)
        place(thigh,rt,upper)
        rk=aim(knee,ankle,foot,lower,rt)
        place(knee,rk,lower)
        rf=aim(ankle,toe,q[side+'Toe'],foot,rk)
        place(ankle,rf,foot)
        if not wes:place(ankle-1,rk,foot,[ankle-1])
    if not wes:
        for j,k in [(3,73),(4,79),(5,31),(6,31),(7,63),(8,63),(21,62),(22,30)]:
            dest[:,j]=dest[:,k]
    assert np.all(np.isfinite(dest))
    # Reject handedness errors and transient flips in the rendered pose.
    rot=dest[:,:,:,:3]
    assert np.min(np.linalg.det(rot))>.96
    delta=(rot[1:]*rot[:-1]).sum(axis=(2,3))
    turn=np.degrees(np.arccos(np.clip((delta-1)/2,-1,1)))
    print(name,'max angular step',turn.max().round(2),'head',turn[:,head].max().round(2))
    assert turn.max()<75 and turn[:,head].max()<22
    # A joint tree must match exactly. No name, side or character substitution.
    print(name,n,'joints, max wrist displacement cm',np.max(contacts,axis=1).round(2))
    return struct.pack('<IIfI',n,N,scale,int(pc=='p1'))+parents.astype('<i4').tobytes()+dest.astype('<f4').tobytes()

def framed_camera(scene):
    # Keep the original shot direction and timings. Dolly the camera in
    # centimetres along its own axes for the low grip and two-hand windup.
    # Both skeletons and both ball trajectories fit the 4:3 composition.
    from scipy.interpolate import PchipInterpolator
    data=bytearray(cameras(scene))
    keys=np.frombuffer(data,offset=32,dtype='<f4').reshape(2,1248,24)
    marks=np.array([
        # tick, distance back, down, camera-right
        (  0, 0, 0,0),( 60, 0, 0,0),( 86, 6, 0,0),(102, 4, 0,0),
        (135, 0, 0,0),(236, 0, 0,0),(265, 6, 2,0),(278,11, 5,0),
        (291,19,10,0),(307,21,10,0),(318,24, 6,0),(333,35,10,0),
        (343,35,11,0),(355,28,10,-2),(366,20,6,-5),(379,11,0,-2),
        (388,14, 0,0),(401,21, 0,5),(410,13, 0,4),(420, 0, 0,0),
        (449, 0, 0,0)])
    back,down,right=PchipInterpolator(marks[:,0],marks[:,1:])(np.arange(N)).T
    for k in keys:
        view=k[:N,:12].reshape(N,3,4)
        z=-view[:,2,:3]
        x=norm(np.cross(z,[0.,1.,0.]))
        y=norm(np.cross(x,z))
        correction=back[:,None]*z+down[:,None]*y-right[:,None]*x
        view[:,:,3]+=mv(view[:,:,:3],correction)
        # Reserve space for the ears of a floating combatant on the cut.
        k[849:930,11]-=175.*(1.+np.cos(np.linspace(0.,np.pi,81)))/2.
    return bytes(data)

