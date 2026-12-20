"""Apply an aurora gradient to Sword's wavy translucent curtain in GX vertex colors."""
import struct
import numpy as np
def mesh(b,base):
    nm,mo=struct.unpack_from('>II',b,base+32)
    assert nm==1
    n,_,vo,co=struct.unpack_from('>4I',b,base+mo)
    data=np.frombuffer(b,'>f4',n*10,base+vo).reshape(n,10)
    u,v=data[:,6],data[:,7]
    rim=np.clip(np.minimum(u,1.-u)*6.,0.,1.)
    wave=np.clip(.60+.21*np.cos(u*43.+v*3.5)+.18*np.sin(101.*u+v*1.5),0.,1.)
    fade=np.sin(v*np.pi)**2
    col=np.stack([.05+v*.45,.93-v*.23,.81+.18*v,rim*fade*wave],axis=1)
    struct.pack_into('>I',b,base+mo+20,1)
    b[base+co:base+co+n*4]=np.clip(col*255.+.5,0.,255.).astype('u1').tobytes()
def change(pk,n,r,edits):
    if pk!='ew694_aurora' or not n.startswith('Emitter1'):return
    r.update(tex=[-1,-1,-1],depth_test=0,depth_write=0,custom=0,blend=1,
             shader_type=0,color_proc=1,alpha_proc=0,color_type=[0,0],
             prim_cin=0,prim_ain=0,color_scale=1.,color=[1.]*8,
             alpha_threshold=.001,fresnel_on=0)
    edits.append([pk,n,'shade the imported curtain with a cyan and violet vertex gradient'])
