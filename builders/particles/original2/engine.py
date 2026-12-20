"""Authoring and standalone export for the partner FX audition. Time in 60 Hz ticks.
No ROM or source effect input. Only use the host's established binary layout and tile encoders.
"""
from pathlib import Path
import sys,struct,json,zlib,math,functools,random
from math import pi,sin,cos,sqrt,tau
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D.parent/'other'))
import rec,bake
import numpy as np
directions={int(n):r for n,r in json.loads((D/'direction.json').read_text()).items()}
Z=(0.,0.,0.)
ONE=(1.,1.,1.)
def c3(value):
    if isinstance(value,str):return [v/255 for v in bytes.fromhex(value)]
    if isinstance(value,(tuple,list,np.ndarray)):return list(value)
    return [value]*3
def v3(v):return [0,0,v] if type(v) in (int,float) else list(v)
def crc(data):return zlib.crc32(data)&0xffffffff
def clip(x):return np.clip(x,0,1)
def mask_data(name,n):
    y,x=np.mgrid[:n,:n].astype(float)
    x=(x+.5)*2/n-1;y=(y+.5)*2/n-1
    r=np.hypot(x,y);a=np.arctan2(x,-y);h=2.2/n
    def line(x,w):return np.exp(-(x/w)**2)
    def edge(x):return clip(.5-x/h)
    def oval(u,v,w,h,rot=0):
        dx,dy=x-u,y-v
        return edge(np.hypot((dx*cos(rot)-dy*sin(rot))/w,(dx*sin(rot)+dy*cos(rot))/h)-1.)
    l=1+x*0
    if name=='white':m=l
    elif name=='halo':m=clip((np.exp(-r*r*5)-.007)/.993)
    elif name=='drop':
        m=edge(r-.85);l=.63+.28*(1-r)+.35*oval(-.34,-.38,.27,.115,-.68)+.17*line(r-.69,.085)
    elif name=='flare':
        m=line(r,.16)+.55*line(r,.38)+.98*(line(x,.028)+line(y,.028))*(1-clip(r))**1.2
    elif name=='star':
        u=np.abs((a+pi/5)%(2*pi/5)-pi/5)
        m=edge(r-(.89*.415*sin(pi/5)/(.415*np.sin(pi/5-u)+np.sin(u))));l=.72+.24*(1-r)+.20*np.cos(5*a)
    elif name=='spark':m=edge((abs(x)**.67+abs(y)**.67)-.91);l=.80+.2*line(r,.3)
    elif name=='streak':m=line(x,.28)*clip(1-y*y)**1.1
    elif name=='paw':
        m=np.maximum.reduce([oval(-.12,.34,.37,.258,.33),oval(.12,.34,.37,.258,-.33),oval(0,.203,.33,.25),oval(-.54,-.10,.151,.213,.48),oval(.54,-.10,.151,.213,-.48),oval(-.207,-.348,.174,.238,.23),oval(.207,-.348,.174,.238,-.23)])
        l=.94-.125*y
    elif name in ('ring','hex','dimple'):
        d=r if name!='hex' else r*np.cos((a+pi/6)%(pi/3)-pi/6)/.866
        m=.85*line(d-.838,.024)+.44*line(d-.824,.076)+.18*line(d-.72,.108)
        if name=='dimple':m=.33*line(r-.81,.036)+.88*line(r-.65,.054)+.36*line(r-.33,.075)
    elif name=='soap':
        m=edge(r-.93)*(.10+.28*r*r+.55*line(r-.86,.061)+.23*line(r-.50,.16)*clip(y+.16))+.72*oval(-.43,-.49,.31,.088,-.66)+.82*oval(-.642,-.171,.089,.065,-1.12)+.48*oval(.49,.48,.20,.053,-.88)
        l=.71+.30*line(r-.862,.082)+clip(-y)*.53+.17*line(r-.45,.15)
    elif name=='plume':
        dx=x+.21*np.sin(y*5)*clip(-y+.31)
        rise=clip((.85-y)/1.66);mask=clip((.86-y)*8)*clip((y+.95)*9)
        m=.68*clip(1.13-abs(dx/(.03+.58*(1-rise**1.22)))**2)*mask*line(y-.23,.68)
        for j in (-1,0,1):m=np.maximum(m,line(dx+j*.44,.04+.21*(1-rise))*line(y+.054+.29*(j==0),.47)*mask)
        l=.44+.38*clip(y+.8)+.34*line(dx,.24)
    elif name=='feather':
        p=x+.17*y-.21*y*y
        m=edge((p/.38)**2+((y+.12)/.76)**2-1)*(.42+.56*clip(.70+np.cos((y-.64*abs(p))*52)))+.78*line(p,.021)*edge(abs(y)-.899)
        l=.72+.3*line(p,.10)
    elif name=='crystal':
        u=(a+pi/6)%(pi/3)-pi/6
        X=r*abs(np.sin(u));Y=r*np.cos(u)
        m=(line(X,.036)+line(Y-.37-X,.037)*edge(X-.175)+line(Y-.59-X,.038)*edge(X-.149)+.53*line(Y-.26+.52*X,.018))*edge(r-.9)
    elif name=='silk':
        m=clip(1-abs(y)**3)*(.72+.29*line(y,.20)+.21*line(y-.69,.12))
        l=.78+.22*line(y,.38)
    elif name=='foam':
        m=clip(.79+.25*np.cos(3*x+y*5)+.24*np.sin(22*x-9*y)*np.sin(9*x+18*y)+.21*np.cos(58*x+7*y))
        l=clip(.9+.19*np.sin(23*x+9*y))
    else:raise KeyError(name)
    return (np.stack((clip(l),clip(m)),-1)*255+.5).astype(np.uint8)
@functools.lru_cache(None)
def texture(name):
    n=8 if name=='white' else (256 if name in ('soap','paw','star','hex','crystal','spark') else 128)
    data=bake.gx_tiles(mask_data(name,n),bake.GX_IA8)
    return n,data,crc(data)
class Form:
    def __init__(self):
        self.d={k:[] for k in ('pos','nrm','uv','idx','col')}
    def pt(self,p,uv=(.5,.5),col='ffffff',alpha=1,n=(0,0,1)):
        for k,v in zip(('pos','nrm','uv','col'),(p,n,uv,[*c3(col),alpha])):self.d[k].append(v)
        return len(self.d['pos'])-1
    def tri(self,a,b,c):self.d['idx']+= [a,b,c]
    def quad(self,a,b,c,d):self.d['idx']+=[a,b,c,a,c,d]
    def grid(self,w,h,fn):
        row=w+1
        for j in range(h+1):
            for i in range(w+1):
                k=self.pt(*fn(i/w,j/h))
                if i and j:self.quad(k-row-1,k-row,k,k-1)
        return self
    def tube(self,pts,rad,cols,sides=5,trans=1):
        """Sweep a polygonal strand along a spatial curve with parallel-transported normal."""
        pts=np.asarray(pts,float)
        T=np.gradient(pts,axis=0);T=T/np.maximum(1e-10,np.linalg.norm(T,axis=1)[:,None])
        u=np.eye(3)[np.argmin(abs(T[0]))]
        for j,(p,t) in enumerate(zip(pts,T)):
            f=j/(len(pts)-1)
            val=lambda x:x(f) if callable(x) else x
            u=u-t*np.dot(t,u);u=u/max(1e-10,np.linalg.norm(u));v=np.cross(t,u)
            for i in range(sides):
                a=tau*i/sides;n=u*cos(a)+v*sin(a)
                k=self.pt(p+val(rad)*n,(f,.5),np.array(c3(val(cols)))*(.91+.09*cos(a)),val(trans),n)
                if j:
                    m=k-1 if i else k+sides-1
                    self.quad(k-sides,m-sides,m,k)
        return self
def ease(*p):return list(p)
Swell=[(0,.15),(.23,.91),(.36,1.04),(.53,1),(1,.88)]
Bloom=[(0,.15),(.34,.78),(.66,.95),(1,1.08)]
Hold=[(0,1),(1,1)]
Pulse=[(0,.29),(.17,1.02),(.45,.88),(.65,1.06),(1,.08)]
Dust=[(0,.45),(.18,1),(.57,.79),(1,.03)]
Soft=[(0,0),(.11,.94),(.29,1),(.64,.91),(1,0)]
Flash=[(0,1),(.24,.96),(.57,.49),(1,0)]
Faint=[(0,0),(.22,.96),(.7,.91),(1,0)]
class Scene:
    def __init__(self,n):
        self.n=n;self.end=directions[n]['frames'];self.sets=[];self.tables=[];self.rows=[];self.tex=[];self.mesh=[];self.path=[]
    def at(self,name,start,pos=Z,who=0,node=None,beam=False,point=0,rot=Z):
        """An anchor is either a fixed world point, a world glide path, or an actor node."""
        track=[]
        if node:
            track.append(dict(kind='pokemon',node=node,side_param=who,offset=[0,0,0],ref=None,cmd='actor',conditions={},move=False,**{'from':start,'to':start}))
            if any(pos):track.append(dict(kind='offset',node='',side_param=who,offset=list(pos),ref=None,cmd='local',conditions={},move=False,**{'from':start,'to':start}))
        else:
            path=pos if isinstance(pos[0],(list,tuple)) else [(start,*pos)]
            prev=start
            for t,x,y,z in path:
                assert t>=prev
                track.append(dict(kind='ground',node='point '+str(point),side_param=who,offset=[x,y,z],ref=None,cmd='position',conditions={},move=t>prev,**{'from':prev,'to':t}))
                prev=t
        i=len(self.sets)+1;pn=f'ap{self.n}_{i:02}_{name}'
        assert start<self.end and len(pn)<48
        s=dict(pack=pn,start=start,end=start+1,stop=None,group=i|(0x4000 if beam else 0),conditions={},anchor=track[0],track=track,scale=[dict(xyz=list(ONE),conditions={},**{'from':start,'to':start})],rotate_deg=rot,commands=[],source_object=name)
        self.sets.append(s);self.tables.append([pn.encode(),len(self.rows),0]);self.current=s
        return self
    def actor(self,name,t,target=0,p=Z,feet=False):return self.at(name,t,p,target,'Origin' if feet else 'Waist')
    def floor(self,name,t,target=0):return self.at(name,t,(0,2,0),target)
    def emit(self,tex,col,size,life,*,form=None,p=Z,bb=None,add=1,glow=1,alpha=Soft,scale=Swell,roll=0,spin=0,tumble=0,
             vel=Z,speed=0,scatter=Z,g=0,drag=1,rad=0,ring=0,trail=0,count=1,step=1,span=1,wait=0,vary=0,rnd=0,
             tint=None,rotjitter=0,depth=1):
        s=self.current
        assert life>1 and span>=1 and step>0
        if tex not in self.tex:self.tex.append(tex)
        if form and form not in self.mesh:self.mesh.append(form)
        bb=(3 if form else 0) if bb is None else bb
        curves=[0.]*192
        for slot,keys in ((0,tint or []),(1,alpha),(4,scale)):
            assert len(keys)<=8
            for j,(t,w) in enumerate(keys):
                o=slot*32+4*j
                curves[o:o+4]=[*c3(w),t]
        uv=([0]*6+[1,1]+[0]*8+[1,1,0,0])*3
        mag=sqrt(sum(q*q for q in vel))
        row=dict(name=f"{s['source_object']}_{self.tables[-1][2]}",parent=-1,first_child=-1,mesh=self.mesh.index(form) if form else -1,
            tex=[self.tex.index(tex),-1,-1],billboard=bb,follow=int(trail),blend=add,depth_test=depth,
            color_proc=1,fresnel_on=int(hasattr(form,"facing")),fresnel=getattr(form,"facing",(0.,1.)),alpha_type=[2,0],n_alpha_keys=[len(alpha),0],n_scale_keys=len(scale),curves=curves,
            color_type=[2 if tint else 0,0],n_color_keys=[len(tint or []),0],
            one_time=1,rot_axes=[1]*3,wrap=[2]*6,emit_start=wait,emit_duration=span,emit_step=step,life=life,
            life_rand_pct=rnd,rate=1 if ring else count,pos_rand=rad,em_trans=list(p),em_scale=list(ONE),em_color0=[1.,1.,1.,glow],em_color1=[1]*4,
            form_scale=list(ONE),volume=2 if ring else 0,div_circle=[count,1],radius=c3(ring),sweep_long=tau,vel_all=speed,
            vel_dir_scale=mag,vel_dir=list(vel) if mag else [0,1,0],vel_diffusion=c3(scatter),vel_rand_pct=vary,
            gravity=[0,g,0],air_res=drag,size=c3(size),size_rand_pct=c3(vary),rot_init=v3(roll),rot_init_rand=v3(rotjitter),
            rot_add=v3(spin),rot_add_rand=v3(tumble),rot_rev_rand=[int(bool(tumble))]*3,rot_regist=1,
            color=[*c3(col),1.,1.,1.,1.,1.],color_scale=1,uv=uv,anim=([-1.]+[0.]*35)*8)
        self.rows.append(row);self.tables[-1][2]+=1
        s['end']=min(self.end,max(s['end'],s['start']+wait+span+life))
        return self
    def save(self):
        assert 1<=len(self.sets)<=64
        align=bake.a32
        so=64;ro=so+64*len(self.sets);to=ro+len(self.rows)*rec.REC_SIZE;mo=to+32*len(self.tex);base=mo+32*len(self.mesh)
        out=bytearray(base)
        def append(buf):
            pos=len(out);out.extend(buf);out.extend(b'\0'*(align(len(out))-len(out)));return pos
        for i,(name,a,count) in enumerate(self.tables):
            assert count and count<48
            struct.pack_into('>48sHHHH8x',out,so+64*i,name,a,count,count,0)
        out[ro:to]=b''.join(rec.pack(r) for r in self.rows)
        for i,k in enumerate(self.tex):
            n,b,key=texture(k);o=append(b)
            struct.pack_into('>HHBBBBIII12x',out,to+32*i,n,n,bake.GX_IA8,0,0,0,o,len(b),key)
        for i,obj in enumerate(self.mesh):
            n,ni,v,c,b=bake.mesh_bytes(obj.d)
            assert ni%3==0 and np.isfinite(np.asarray(obj.d['pos'])).all()
            struct.pack_into('>IIIIIII4x',out,mo+32*i,n,ni,append(v),append(c),append(b),1,crc(v+c+b))
        struct.pack_into('>4s13I8x',out,0,b'MPTC',2,len(self.sets),so,len(self.rows),ro,len(self.tex),to,len(self.mesh),mo,rec.REC_SIZE,1,len(out),base)
        import os
        dest=Path(os.environ['ORRE_RUN'])/'ordinary/original2/deliver/keys'/f'move-{self.n}'
        dest.mkdir(parents=True,exist_ok=True)
        (dest/'ptcl.bin').write_bytes(out)
        (dest/'placements.json').write_text(json.dumps(dict(script=f'partner-{self.n}',frame_rate=60,sets=self.sets),indent=1)+'\n')
        print(self.n,len(self.sets),len(self.rows),len(self.mesh),len(self.tex),len(out))
