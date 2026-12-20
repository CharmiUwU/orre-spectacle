"""Check all camera, joint, timeline and visibility samples before running XD."""
import json, struct, sys
from pathlib import Path
import numpy as np
from dance import DANCE, norm
from guest import GUESTS

def validate(root):
    pack=root/'trainer-z3.bin'
    buf=pack.read_bytes()
    p=0
    def read(fmt):
        nonlocal p
        fmt='<'+fmt
        vals=struct.unpack_from(fmt,buf,p)
        p+=struct.calcsize(fmt)
        return vals
    def array(*shape):
        nonlocal p
        v=np.frombuffer(buf,'<f4',np.prod(shape),p).reshape(shape)
        p+=v.nbytes
        assert np.isfinite(v).all()
        return v
    assert read('4s5I')==(b'ZDNC',3,len(DANCE)+len(GUESTS),516,1000,2)
    rigs={}
    for name in ('michael','wes'):
        joints,cm,wrist,elbow=read('IfII')
        parents=read('%di'%joints)
        assert parents[0]==-1 and all(0<=v<i for i,v in enumerate(parents) if i)
        rigs[name]=joints,cm,wrist,elbow
    reports=[]
    for nat,(seq,frames,cut,camera) in DANCE:
        move,sesd,motion,pose,total=read('5I')
        assert (move,sesd,pose,total)==(nat,seq,cut*2,frames)
        cam=array(total,7)
        assert np.min(cam[:,6])>=5 and np.max(cam[:,6])<=100
        partner=cam[pose:]
        if move:
            ray=norm(partner[:,:3]-partner[:,3:6])
            turns=np.degrees(np.arccos(np.clip((ray[1:]*ray[:-1]).sum(axis=1),-1,1)))
            d=np.linalg.norm(np.diff(partner[:,:3],axis=0),axis=1)
            print(f'signature {move:3d} {turns.max():5.1f} deg step, {d.max():6.1f} cm step, y {partner[:,1].min():6.1f}..{partner[:,1].max():6.1f}')
        for name,(joints,cm,wrist,elbow) in rigs.items():
            m=array(pose,joints,3,4)
            R=m[:,:,:,:3]
            assert np.max(abs(R@np.swapaxes(R,2,3)-np.eye(3)))<.002
            assert np.min(np.linalg.det(R))>.998
            head=36 if name=='michael' else 34
            hand=62 if name=='michael' else 42
            eye,aim,fov=cam[:pose,:3],cam[:pose,3:6],cam[:pose,6].copy()
            if name=='michael':fov+=2
            view=norm(aim-eye)
            right=norm(np.cross(view,[0,1,0]))
            up=norm(np.cross(right,view))
            basis=np.stack([right,up,view],axis=1)
            d=m[:,:,:,3][:,[head,wrist,hand]]/cm-eye[:,None]
            local=basis@d.swapaxes(1,2)
            perspective=local[:,:2]/(np.tan(np.deg2rad(fov*.5))[:,None,None]*local[:,2,None])
            perspective[:,0]*=.75
            assert np.min(local[:,2])>10
            headworst=np.max(abs(perspective[:,:,0]),axis=0)
            wristworst=np.max(abs(perspective[:,:,1:]),axis=(0,2))
            assert max(headworst)<.65 and max(wristworst)<.9, (name,seq,headworst,wristworst)
            steps=np.linalg.norm(np.diff(eye,axis=0),axis=1)
            reports.append(dict(trainer=name,script=seq,motion=motion,pose=pose,total=total,
                head=[float(x) for x in headworst],hands=[float(x) for x in wristworst],
                eye_step_cm=float(np.max(steps)),
                head_frame=int(np.argmax(abs(perspective[:,:,0]).max(axis=1))),
                hand_frame=int(np.argmax(abs(perspective[:,:,1:]).max(axis=(1,2))))))
    assert (root/'trainer-z.bin').read_bytes()[12:]==buf[12:p]
    guest_samples=0
    for nat,first,end,key in GUESTS:
        move,seq,clip,n,start=read('5I')
        assert (move,clip,n,start)==(nat,key,end-first,first)
        assert seq==dict(DANCE)[nat][0]+1
        for name,(joints,cm,wrist,elbow) in rigs.items():
            m=array(n,joints,3,4)
            R=m[:,:,:,:3]
            assert np.max(abs(R@np.swapaxes(R,2,3)-np.eye(3)))<.002
            assert np.min(np.linalg.det(R))>.998
            assert np.max(abs(m))<1000.
            guest_samples+=n
    print(len(GUESTS)*2,'guest takes,',guest_samples,'guest retraces')
    assert p==len(buf)
    print(len(reports),'takes,',sum(r['pose'] for r in reports),'trainer retraces,',sum(r['total'] for r in reports),'camera retraces')
    for k in ['head','hands']:
        for d in sorted(reports,key=lambda r:-max(r[k]))[:10]:
            print(k,d['script'],d['trainer'],np.round(d[k],2),d['head_frame' if k=='head' else 'hand_frame'])
    print('largest camera movements',[(r['script'],round(r['eye_step_cm'],2)) for r in sorted(reports[::2],key=lambda d:-d['eye_step_cm'])[:6]])
    (root/'framing.json').write_text(json.dumps(reports,indent=2))
