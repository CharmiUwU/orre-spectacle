"""Swept geometry, facets and ribbons for the audition. Author in normalized units."""
from engine import *

W='ffffff'
def mix(a,b,t):return np.array(c3(a))*(1-t)+np.array(c3(b))*t

@functools.lru_cache(None)
def arc(seed=1,thick=.025,halo=False):
    """Bolt trails from a near bead to the back, with thinning branches."""
    rng=random.Random(seed)
    x=y=0;pts=[]
    for j in range(13):
        x=.30*x+rng.uniform(-.074,.074);y=.28*y+rng.uniform(-.083,.083)
        pts.append((x if j else 0,y if j else 0,-j/12))
    m=Form().tube(pts,lambda t:thick*(1-t)**.61,'ffffff',5,lambda t:1-.52*t)
    for j in (3,6,9):
        x,y,z=pts[j];dx=rng.choice([-1,1])
        m.tube([(x,y,z),(x+dx*.133,y+.033,z-.05),(x+dx*.11,y-.055,z-.102),(x+dx*.22,y-.011,z-.214)],lambda t:.51*thick*(1-t),W,4)
    return m

@functools.lru_cache(None)
def crown(count=10,up=.79,offset=.18):
    m=Form();rng=random.Random(count)
    for i in range(count):
        a=tau*i/count;y=up*rng.uniform(.65,1.12);l=rng.uniform(.76,1.07);u,v=cos(a),sin(a)
        p=[(u*offset,0,v*offset),(u*(offset+.27),y*.67,v*(offset+.27)),(u*l,y,v*l)]
        m.tube(p,lambda t:.009+.051*sin(pi*t),lambda t:mix('88baff',W,t),5,lambda t:1-t*.38)
    return m

@functools.lru_cache(None)
def braid(turns=2.0,r=.32,w=.06,mode='beam',phase=0.,end='ffffff'):
    """A luminous corkscrew swept in +Z, +Y or around a tilted orbit."""
    if mode in ('up','vortex'):
        # Flat unrolled strips project vertical walls at the left and right turns.
        # Sweep two concentric, smoothly shaded tubes instead. Each closes to
        # a point at both ends, with a separate tapered luminous core.
        steps=max(34,int(38*turns))
        line=[]
        for j in range(steps+1):
            t=j/steps;a=phase+tau*t*turns
            R=r*(.60+.38*sin(.23+2.53*t)) if mode=='up' else r*(1-.81*t)
            line.append((R*cos(a),.02+.95*t,R*sin(a)))
        m=Form();m.facing=(.05,1.07)
        for v,op in ((.29,.165),(.104,.39)):
            m.tube(line,lambda t:v*w*max(0,sin(pi*t))**.62,lambda t:mix(W,end,t),10,
                   lambda t:op*max(0,sin(pi*t))**.42)
        return m
    def fn(t,s):
        a=tau*t*turns+phase;si=sin(pi*t);R=r;v=(s-.5)*w*(.07+si**.48)
        if mode=='beam':
            R=r*(.21+.79*si);pt=((R+v)*cos(a),(R+v)*sin(a),t)
        elif mode=='wind':pt=((R+v)*cos(a),(R+v)*sin(a),-t)
        elif mode=='orbit':pt=(R*cos(a),R*sin(a),v+.105*sin(a*2))
        elif mode=='trace':pt=((R+v)*cos(a),R*sin(a),.05*sin(2*a))
        elif mode=='candy':
            R=r*(.14+.86*sin(pi*t));pt=((R+v)*cos(a),(R+v)*sin(a),-t)
        return pt,(t,s),mix(W,end,t),si**.37
    return Form().grid(max(18,int(turns*26)),6,fn)
@functools.lru_cache(None)
def prism(n=6,a=.3,b=.74,w=.5):
    m=Form()
    for i in range(n):
        u=tau*i/n;v=tau*(i+1)/n;k=.01+.17*((i*5)%7)/6
        x,z=cos(u)*w,sin(u)*w;X,Z=cos(v)*w,sin(v)*w
        p=m.pt((x,a-.5,z),col=mix('5bb5e6','dbf8ff',(i%3)*.34))
        q=m.pt((x,b-.5,z),col=mix('b4d9f9','ffffff',.4+i%2*.58))
        r=m.pt((X,b-.5,Z),col=mix('9bc8ff','ffffff',k))
        s=m.pt((X,a-.5,Z),col=mix('5482ec','cfebff',.37))
        m.quad(p,q,r,s)
        m.tri(q,m.pt((0,.5,0),col='ffffff'),r);m.tri(p,m.pt((0,-.5,0),col='70aaff'),s)
    return m
@functools.lru_cache(None)
def polygon(n,s,skin='ffffff',middle='704fe8',star=1.,z=0.,opacity=.37):
    """An edged plate. The tint of each facet changes as the plate turns."""
    m=Form()
    def point(i,f):
        a=tau*i/n;r=(star if i%2 else 1)*f;return (.50*r*sin(a),.5*r*cos(a),z*f)
    for i in range(n):
        p=m.pt(point(i,1),col=skin)
        q=m.pt(point(i,1-s),col=skin);r=m.pt(point(i+1,1-s),col=skin)
        m.quad(p,q,r,m.pt(point(i+1,1),col=skin))
        if opacity:
            a=m.pt((0,0,0),col=middle,alpha=.18*opacity)
            b=m.pt(point(i,1-s),col=mix(skin,middle,(i%3)*.24),alpha=.87*opacity)
            c=m.pt(point(i+1,1-s),col=middle,alpha=opacity)
            m.tri(a,b,c)
    return m
@functools.lru_cache(None)
def boltbeam(seed,r=.3):
    g=random.Random(seed)
    return Form().tube([(g.uniform(-r,r)*sin(pi*u/27),g.uniform(-r,r)*sin(pi*u/27),u/27) for u in range(28)],lambda t:.033+.019*sin(pi*t),W,5)
@functools.lru_cache(None)
def watercrest():
    """A thick breakers' curl. Attenuated ends bend back toward the wake."""
    def fn(u,v):
        x=2*u-1;w=(1-x*x)**.46;ep=.05*sin(12*u-.29)+.036*cos(24*u+.1)
        t=v*3.68;z=-.05-.32*sin(t)+.10*v-.37*x*x
        y=(.56-.52*cos(t)+ep*v+.025*cos(u*41+v*4))*(.33+.67*w)
        col=mix('0749c7','26e6fa',v**.74)
        if v>.65:col=mix(col,'e8ffff',min(1,(v-.65)/.27))
        return (.5*x,y,z),(u,v),col,(.57+.38*v)*w*(.28+.72*min(1,v*4))
    return Form().grid(28,16,fn)
@functools.lru_cache(None)
def lacyfoam():
    def fn(u,v):
        x=2*u-1;w=(1-x*x)**.46;ep=.05*sin(12*u-.29)+.036*cos(24*u+.1)
        f=.76+.28*v+.038*sin(61*u-.3)+.043*cos(90*u+12*v)
        t=f*3.68;z=-.05-.32*sin(t)+.10*f-.37*x*x
        y=(.617-.52*cos(t)+ep*f+.025*cos(u*41+f*4))*(.33+.67*w)
        return (.5*x,y,z),(u,v),'deffff',w*min(1,1.8*sin(pi*v))
    return Form().grid(46,7,fn)
@functools.lru_cache(None)
def crescent():
    def fn(t,v):
        a=-1.49+t*2.98
        p=sin(pi*t);r=.5-.19*p*v
        return (r*cos(a)-.25,r*sin(a),.12*sin(a*2)+.05*sin(pi*v)),(t,v),mix('ff4967','39153e',min(1,v*1.62)),p**.28
    return Form().grid(32,8,fn)
@functools.lru_cache(None)
def leaf():
    def fn(t,v):
        w=sin(pi*t)**.65
        return ((v-.5)*w,t-.5,.31*t*t-.22*w*abs(.5-v)),(t,v),mix('61ba1c','e4ff7d',1-abs(v-.5)*1.94)
    return Form().grid(8,4,fn)
@functools.lru_cache(None)
def sprig(phase,twists=1.05):
    m=Form();pts=[]
    for i in range(33):
        t=i/32;a=phase+t*tau*twists
        r=.81+.18*sin(t*4.9)
        pts.append((r*cos(a),t,r*sin(a)))
    m.tube(pts,lambda t:.048*(1.09-t**4),lambda t:mix('3d860e','cfed52',t),6)
    for j in (7,13,20,26,30):
        def fn(t,v):
            a=phase+j*tau*twists/32;w=.38*sin(pi*t)**.7*(v-.5)
            x,y,z=pts[j];r=.39*t
            return (x+r*cos(a)+w*sin(a),y+.07*t+.072*sin(pi*t)-.28*abs(w),z+r*sin(a)-w*cos(a)),(t,v),mix('4daa16','ecff7d',1-1.94*abs(v-.5))
        m.grid(6,2,fn)
    return m
@functools.lru_cache(None)
def snowwheel():
    m=Form()
    for i in range(6):
        a=tau*i/6
        xy=lambda v,w:(v*cos(a)-w*sin(a),v*sin(a)+w*cos(a),0)
        m.tube([xy(.031,0),xy(.32,0),xy(.5,0)],lambda t:.018-.012*t,W)
        for k in (-1,1):
            for j in (.188,.317):m.tube([xy(j,0),xy(j+.089,k*.091)],lambda t:.017-.012*t,'a9eaff')
    return m
@functools.lru_cache(None)
def firewake(j):
    def flame(t,v):
        a=(j-1)*2.11+1.05*t+.39*sin(t*6+j);r=(.11+.066*sin(pi*t))*(1-.35*t);f=(v-.5)*(.26+.26*sin(t*7.13+.4))*sin(pi*t)**.45
        c=mix('fff4ab','ff5617',t**.64)
        return ((r+f)*cos(a),.34*t**2+(r+f)*sin(a),-t),(t,v),c,(1-t**2)*min(1,5*t)
    return Form().grid(21,8,flame)
@functools.lru_cache(None)
def honeycomb():
    m=Form()
    for k in range(7):
        a=tau*k/6;d=.31 if k!=6 else 0;x=d*cos(a);y=d*sin(a)
        for i in range(6):
            def hexpt(j,r,alpha):
                b=tau*(j+.5)/6
                return m.pt((x+r*cos(b),y+r*sin(b),-.25*d),col=('ffca31' if k<6 else 'ffffff'),alpha=alpha)
            m.quad(hexpt(i,.171,1.),hexpt(i,.159,.82),hexpt(i+1,.159,.82),hexpt(i+1,.171,1.))
            m.tri(hexpt(0,0,.03),hexpt(i,.159,.23),hexpt(i+1,.159,.14))
    return m
@functools.lru_cache(None)
def bladeshield():
    """A convex six-feather ward. The shoulder and tail tips define the outer silhouette."""
    m=Form()
    for j in (-1,1):
        # Each facet arcs from the bevel around the centre stone to an outer point.
        # A gap between panes admits the arena colour through the shield.
        for i,(tip,notch) in enumerate([((.502,.278),(.402,.083)),((.464,.044),(.30,-.169)),((.349,-.172),(.067,-.461))]):
            def fn(u,v):
                inn=(.012+.074*sin(pi*(i+v)/3), .411-(i+v)*.272)
                vx=tip[0]*(1-v)+notch[0]*v;vy=tip[1]*(1-v)+notch[1]*v
                x=(1-u)*inn[0]+u*vx;y=(1-u)*inn[1]+u*vy
                z=.24*(1-u)+.105*sin(pi*u)-.10*(i+v-1.5)**2
                sheen=.10+.89*abs(1-v*2)**4
                col=mix('30103a','9e2c6c',sheen)
                if u>.83:col=mix(col,'fd7395',(u-.83)*5.7)
                if v<.10:col=mix(col,'dd3462',.75*(1-10*v))
                alpha=(.63+.20*sheen)*min(1,.45+8*u)
                return (j*x,y,z),(u,v),col,alpha
            m.grid(8,6,fn)
    return m
@functools.lru_cache(None)
def seedcase():
    def pod(u,v):
        a=tau*u;r=.5*(sin(pi*v)**.59)*(1.19-.43*v);y=v-.5
        c=mix('864417','e2ba50',.12+.55*v+.20*sin(5*a))
        c=mix(c,'f6d778',max(0,cos(7*a))**8)
        return (r*cos(a),y,r*sin(a)),(u,v),c
    return Form().grid(32,13,pod)
@functools.lru_cache(None)
def icecage():
    m=Form()
    for i in range(9):
        a=tau*i/9
        x,z=cos(a),sin(a);r=.65+.26*sin(2*a+.34);h=.73+.166*cos(3*a+.14)-.23*max(0,.83*x+.57*z)
        for j in range(5):
            def pt(k,q,b,t,col):
                return m.pt(((r+.18*b)*x+q*cos(k*tau/5),t*h,(r+.18*b)*z+q*sin(k*tau/5)),col=col)
            c=mix('68c2f4','edfbff',.17+.38*(j%3))
            p=pt(j,.21,0,0,'4186d8');q=pt(j,.23,1,.62,c)
            t=pt(j+1,.23,1,.62,mix('b9efff',c,.6));u=pt(j+1,.21,0,0,'2c86da')
            m.quad(p,q,t,u);m.tri(q,pt(j,0,2,1,W),t)
    return m
@functools.lru_cache(None)
def rope(phase,end):
    def fn(t,v):
        a=phase+tau*1.45*t
        r=(.093+.36*sin(pi*t)**.63+.126*(v-.5))
        y=.096*sin(pi*4*t)
        return (r*cos(a),r*sin(a)+y,-t),(t,v),mix(W,end,.3+.6*t),sin(pi*t)**.41
    return Form().grid(51,6,fn)
