from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from shapes import *
Gold='ffb61c'; Sun='ffea50'; Ice='73e2ff'; Lime='90fa58'; Mint='74ffcb'; Rose='ff71b5'; Lava='ff651c'; Lilac='ae83ff'
Delivery=[(0,.07),(.18,.92),(.81,1),(.93,.97),(1,.07)]
def hit(s,t,c,wide=1.,glint='flare',g=1):
    """Two optical layers and a radial shock. Give the pose a clean silhouette on recovery."""
    # The side-one front points toward the attacker. A slight near-shoulder
    # offset keeps the contact star readable without moving it onto the striker.
    z={729:43,731:34,735:34}.get(s.n,28)
    s.actor('impact',t,1,(21,8,z))
    s.emit('halo',c,282*wide,19,glow=.54*g,alpha=Flash,scale=Bloom)
    s.emit(glint,'fff5cf',147*wide,13,glow=.91*g,alpha=Flash,scale=[(0,.72),(.17,1.21),(1,.59)],spin=.035)
    s.emit('ring',c,291*wide,19,scale=Bloom,glow=.47*g)
    s.emit('streak','ffefd2',(15,106,1),21,speed=11*wide,drag=.922,bb=5,count=14,vary=39,rnd=35,glow=.79*g,scale=Dust)
def ground(s,t,who,col,diam,life,kind='ring'):
    s.floor('ripples',t,who)
    s.emit(kind,col,diam,life,bb=4,glow=.75,scale=Bloom)
    s.emit('halo',col,diam*.92,life+6,bb=4,glow=.30,scale=Bloom)
def flecks(s,c,count=15,kind='spark',life=34,size=27,speed=6):
    s.emit(kind,c,size,life,count=count,speed=speed,vel=(0,2.1,0),drag=.969,rnd=39,vary=49,rotjitter=pi,spin=.093,tumble=.08,glow=.81,scale=Dust)
def wake(s,t,span,c,kind='flare',diam=88):
    s.actor('slipstream',t)
    s.emit(kind,c,diam,12,span=span,trail=1,glow=.34,alpha=Flash,scale=Dust,rad=12)
    s.emit('halo',c,diam*1.65,10,span=span,trail=1,glow=.13,alpha=Flash,scale=Dust)
def zigzag(s):
    s.actor('ionize',0)
    s.emit('spark',Sun,31,20,count=8,ring=107,speed=-4,scatter=.61,span=20,step=10,glow=.86,spin=.14,scale=Dust)
    s.emit('halo',Gold,219,31,glow=.41,scale=Pulse)
    ground(s,13,0,Sun,300,20,'dimple')
    s.actor('forked_wake',24)
    for j in range(3):
        for k,c in enumerate((Gold,'fff3af')):
            s.emit('white',c,(177,153,256),10,form=arc(j+5,.043 if k==0 else .016),p=(0,0,-4),roll=j*2.1,spin=.123,
                   span=35,step=8,wait=j*2,glow=.66 if k==0 else .93,add=k,scale=[(0,(1,1,.12)),(.24,ONE),(.66,(1.23,1.2,1)),(1,(.89,.88,.76))])
    wake(s,30,33,Gold,'streak',104)
    for t,x,y,z in ((31,0,9,0),(40,-122,21,430),(48,104,18,785)):
        s.at('corner_snap',t,(x,y,z))
        s.emit('ring',Sun,(214,238,1),14,bb=4,scale=Bloom)
        s.emit('streak',Gold,(12,69,1),18,speed=8,count=8,vel=(0,3,-2),bb=5,vary=41,scale=Dust)
    hit(s,62,Gold,1.03)
    s.actor('ground_strike',62,1,(13,4,14))
    for j in range(6):
        s.emit('white',Sun if j%2 else 'ffeab6',152,15,form=arc(j+17,.018),roll=(1.12+.84*(j%2),0,tau*j/6),spin=.032,wait=j%3*3,span=11,step=10,glow=.67,scale=Pulse)
    flecks(s,Sun,count=23,life=38,size=28)
    ground(s,69,1,Gold,318,24)
    s.actor('residual',78)
    s.emit('spark',Sun,25,20,rad=46,speed=1.3,trail=1,span=31,step=2,rnd=41,vary=49,scale=Dust,spin=.13)
def export(scenes):
    for n,fn in scenes.items():
        if len(sys.argv)>1 and str(n) not in sys.argv:continue
        s=Scene(n);fn(s);s.save()

def breaker(s):
    ground(s,0,0,Ice,372,42,'dimple')
    s.at('tidal_pool',4,(0,6,0))
    s.emit('halo','117ace',243,67,bb=4,add=0,glow=.66)
    s.emit('drop','74d4ff',21,29,ring=64,speed=1.9,count=12,step=15,span=41,vel=(0,5.4,0),scatter=1.13,g=-.32,vary=43,glow=.7)
    for j in (-1,1):
        s.emit('silk',Ice,(181,78,181),54,form=braid(1.3,.45,.38,'up',j*pi/2),spin=(0,-.17,0),glow=.62,wait=9)
    for j,(t,length,width) in enumerate([(42,84,461),(76,58,398)]):
        # Two fronts evolving independently, with the second curl breaking a little later.
        path=[(t,0,0,55 if not j else 405),(t+length//2,11-22*j,0,641 if not j else 873),(t+length,0,0,1350),(t+length+14,0,0,1516)]
        s.at('rolling_crest',t,path)
        life=length+18;sc=[(0,(.42,.03,.54)),(.21,(.85,.73,.83)),(.41,(.94,1,.93)),(.63,(.94,.85,1)),(.79,(1,1.05,1)),(.87,(1.09,.76,.95)),(1,(1.37,.08,.44))]
        for tex,geom,additor in [('white',watercrest(),0),('foam',lacyfoam(),1)]:
            s.emit(tex,W,(width,149-j*29,257),life,form=geom,add=additor,scale=sc,glow=.94 if not additor else .33,alpha=[(0,0),(.13,1),(.84,.98),(1,0)])
        s.emit('dimple',Ice,width,23,p=(0,4,0),bb=4,scale=Bloom,span=length,step=8,trail=1,glow=.37)
        for side in [-1,1]:
            s.emit('drop','b3fbff',24,23,p=(side*83,123-j*27,20),vel=(side*2,6.5,5),g=-.81,rad=43,scatter=2.4,span=length-12,wait=15,step=2,trail=1,rnd=31,vary=41,glow=.85)
    s.actor('breakwater',122,1,(0,3,0),feet=True)
    s.emit('white','88f4ff',(132,135,132),32,form=crown(17,1.14),scale=[(0,.18),(.48,.94),(.67,1),(1,(1.18,.08,1.18))],glow=.74)
    s.emit('drop','58bfff',(28,48,28),46,count=26,ring=48,bb=5,glow=.79,speed=4.7,vel=(0,16,0),g=-.79,scatter=2,rnd=26,vary=38,span=17,step=8,add=0)
    hit(s,126,Ice,1.13,g=.73)
    ground(s,129,1,Ice,389,59,'dimple')
    s.floor('sea_fizz',146,1)
    s.emit('soap',Ice,57,42,ring=120,vel=(0,4,0),g=-.048,scatter=1.5,step=12,span=28,count=10,rnd=44,vary=46,glow=.69)
    s.emit('flare','c1ffff',63,36,p=(0,67,0),rad=126,span=36,step=3,vel=(0,1.7,0),rnd=36,vary=49,glow=.77)
def floaty(s):
    s.actor('air_lift',0,feet=True)
    s.emit('feather','aceeff',(18,47,1),52,ring=72,count=11,speed=.83,vel=(0,2.8,0),g=-.047,vary=38,spin=.12,tumble=.10,rotjitter=pi,trail=1)
    ground(s,10,0,Ice,283,35)
    for j,c in enumerate(['ff88ba','66edff','fff095']):
        a=tau*j/3;pos=(61*cos(a),94+19*sin(a),49*sin(a));t=8+j*4
        s.actor('air_globe',t,p=pos)
        life=83+j*2-t;drift=dict(vel=(.22*cos(a),.54+.18*sin(a),.34*sin(a)),g=-.012)
        sc=[(0,.08),(.28,1),(.47,.94),(.71,1.03),(.90,.91),(.98,1.18),(1,.72)]
        s.emit('soap',c,103,life,**drift,glow=.9,add=0,scale=sc,alpha=[(0,0),(.08,1),(.95,1),(1,.57)])
        s.emit('ring',c,98,life,**drift,glow=.56,scale=sc,alpha=[(0,0),(.08,1),(.95,1),(1,.57)])
        s.emit('flare',W,37,life,**drift,p=(-20,16,-7),glow=.83,spin=.047)
        s.emit('streak','fff7e1',(5,81,1),life,p=(-.4*pos[0],-51,-.4*pos[2]),roll=pos[0]*-.009,glow=.55,scale=Hold)
        s.emit('ring',c,157,17,scale=Bloom,wait=life-2,trail=1,glow=.88)
        s.emit('spark',c,23,23,count=11,speed=4.1,scale=Dust,wait=life-2,trail=1,spin=.11,vary=48)
    wake(s,15,61,'9eeaff','spark',39)
    s.actor('slip_dive',85)
    for j in range(3):
        s.emit('silk','d6faff',(154,147,315),37,form=braid(1.21,.43,.23,'wind',j*tau/3),roll=(.49,0,0),spin=.183,glow=.69)
    s.emit('streak',Ice,(9,102,1),12,bb=5,rad=61,span=31,vel=(0,7,-11),trail=1,count=2,glow=.66)
    hit(s,118,'c6f5ff',.90)
    ground(s,118,1,'bfedff',438,26)
    s.floor('landing_draft',119,1)
    s.emit('feather','eefbff',(36,72,1),63,count=18,ring=44,vel=(0,9,0),speed=3.9,g=-.24,scatter=1.6,drag=.989,spin=.10,tumble=.12,rotjitter=pi,vary=37,add=0,glow=.89)
    s.emit('silk','ace7ff',(294,57,294),32,form=braid(1.36,.5,.31,'up'),spin=(0,.192,0),scale=Bloom,glow=.82)
    s.actor('gliding_home',129)
    s.emit('feather',Ice,(31,55,1),29,span=28,step=4,vel=(0,.85,0),g=-.119,trail=1,spin=.089,vary=38,tumble=.101)
def plasma(s):
    for j,c in enumerate([Sun,Gold]):
        s.actor('induction',15*j)
        s.emit('ring',c,299,28,scale=[(0,1),(.6,.51),(1,.15)],glow=.72)
        s.emit('spark',c,29,26,count=14,ring=135,speed=-4.6,scatter=.48,spin=.072,vary=21)
    s.at('compress',23,(0,121,139))
    sc=[(0,.14),(.25,.71),(.42,1.04),(.67,.53),(.76,.82),(.84,.57),(1,.28)]
    for tex,size,c,a,gl in [('halo',298,Gold,1,.77),('drop',131,'ffb515',0,.92),('star',103,Sun,1,.88),('flare',167,W,1,.96)]:
        s.emit(tex,c,.78*size,94,glow=gl,scale=sc,add=a,spin=.052 if tex in ('star','flare') else .011)
    for j in range(3):
        s.emit('silk',Sun,129,66,form=braid(.981,.48,.161,'trace'),roll=(.84,j*1.95,0),spin=(.063,.032,.062),wait=j*3,scale=sc,glow=.75)
    s.emit('white',Sun,127,27,form=polygon(10,.094,star=.49),bb=0,wait=52,spin=-.087,scale=Pulse)
    s.at('braided_conductor',95,(0,121,139),beam=True)
    # Z length 100 is resolved by the local player against the live endpoint.
    sc=[(0,(.18,.18,.023)),(.22,(.78,.78,.21)),(.52,(1,1,.62)),(.70,ONE),(.80,(1.22,1.22,1)),(1,(.02,.02,1))]
    a=[(0,0),(.08,1),(.82,1),(1,0)]
    for j,c in enumerate((Sun,'ff8a12','fff6b7')):
        s.emit('silk',c,(158,158,100),63,form=braid(2.83,.37,.21,'beam',j*tau/3),spin=.187,scale=sc,alpha=a,glow=.77)
    for j in range(2):
        s.emit('white',Gold if j==0 else 'fffad3',(236-j*153,236-j*153,100),63,form=boltbeam(73,.053),spin=-.29,alpha=a,scale=sc,add=j)
    s.at('storm_tip',95,[(95,0,121,139),(105,0,122,349),(119,0,123,813),(139,0,127,1397)])
    s.emit('flare',Sun,146,49,spin=.072,glow=.74,alpha=Delivery)
    s.emit('streak',Gold,(13,91,1),15,speed=6.3,bb=5,count=3,span=43,trail=1,vary=48,scale=Dust)
    hit(s,139,Gold,1.14,g=.82)
    s.actor('corona',139,1,(21,7,22))
    s.emit('white',Sun,262,25,bb=0,form=polygon(10,.11,star=.43),spin=.059,scale=Bloom,glow=.84)
    for i in range(8):
        s.emit('white',Sun if i%2 else Gold,169,12,form=arc(i+37,.014),roll=(1.39,0,i*pi/4),wait=(i%3)*4,span=23,step=11,spin=.079,scale=Pulse)
    flecks(s,Gold,count=33,size=38,life=51,speed=8)
    ground(s,145,1,Gold,493,32,'dimple')
    s.actor('ion_tail',161,1)
    s.emit('spark',Sun,28,27,rad=128,vel=(0,2,0),scatter=1,vary=45,span=20,spin=.12,glow=.78)
def cure(s,t,c,c2):
    s.actor('recovery',t,0,(0,3,0),feet=True)
    s.emit('ring',c,204,39,bb=4,scale=Bloom)
    for j,col in enumerate((c,c2)):
        s.emit('silk',col,(181,147,181),42,form=braid(1.23,.45,.19,'up',j*pi),spin=(0,-.124,0),glow=.68,wait=j*3)
    s.emit('spark',c2,25,33,ring=63,count=7,vel=(0,4.6,0),scatter=1.42,vary=39,spin=.089,step=13,span=15,glow=.76)
def bubble(s):
    ground(s,0,0,'52bbff',238,28,'dimple')
    path=[(6,0,41,101),(22,0,115,114),(36,0,105,137),(41,0,156,189),(45,0,132,285),(49,0,41,375),(54,0,151,471),(59,0,220,591),(64,0,171,748),(70,0,47,889),(75,0,144,1017),(80,0,190,1150),(85,0,151,1298),(89,0,121,1398)]
    s.at('rebound_globe',6,path)
    sc=[(0,.12),(.33,.91),(.46,1),(.516,(1.26,.44,1.26)),(.62,(.91,1.16,.91)),(.77,(1.21,.49,1.21)),(.86,(.91,1.18,.91)),(1,1.07)]
    aa=[(0,0),(.17,1),(.95,1),(1,0)]
    s.emit('soap','32a1ff',86,85,add=0,glow=.98,scale=sc,alpha=aa)
    s.emit('soap','89fbff',81,85,glow=.76,scale=sc,alpha=aa)
    s.emit('flare',W,46,85,p=(-13,23,6),spin=.12,glow=.9,alpha=aa)
    s.emit('soap',Ice,24,24,span=79,rad=28,speed=1.89,scatter=1.1,vary=38,trail=1,glow=.71)
    for t,z in [(49,375),(70,889)]:
        s.at('elastic_contact',t-1,(0,3,z))
        s.emit('dimple',Ice,177,19,bb=4,scale=Bloom)
        s.emit('drop','93f9ff',27,24,count=13,ring=35,speed=3,vel=(0,6,0),scatter=1.3,vary=37,g=-.52,scale=Dust)
    hit(s,89,'75efff',.93,g=.78)
    s.actor('satellites',89,1)
    s.emit('soap',Ice,64,36,speed=6.5,count=16,glow=.68,vel=(0,1.5,0),drag=.95,scatter=.9,vary=47,rnd=35,spin=.032,scale=Pulse)
    s.emit('ring',Ice,58,12,count=9,rad=136,step=7,span=14,wait=13,scale=Bloom)
    for j in (-1,0,1):
        t=117+3*(j+1)
        s.at('drain_beads',t,[(t,51*j,64,1398),(t+12,121*j,184+j*36,956),(t+26,66*j,142-j*34,250),(t+32,0,73,0)])
        s.emit('drop',Mint if j else Lime,49,36,scale=Swell)
        s.emit('halo',Mint,99,38,glow=.67)
        s.emit('spark',Mint,31,15,span=31,step=2,trail=1,spin=.12,glow=.85)
    cure(s,149,Mint,Lime)

def buzz(s):
    s.at('swarm',0,(0,122,145))
    # Counter-spinning comb planes and packet-sized blue stingers.
    s.emit('white',W,131,69,form=honeycomb(),spin=-.061,glow=.85,scale=[(0,.1),(.49,1),(.77,.93),(1,.25)])
    s.emit('hex',Sun,138,59,roll=pi/6,spin=.059,scale=Pulse,glow=.83)
    for j in range(6):
        a=tau*j/6
        s.emit('spark',Sun,39,44,p=(73*cos(a),58*sin(a),0),vel=(-1.69*cos(a),-1.32*sin(a),.25),spin=.13,wait=4+j*3)
    s.emit('halo',Gold,161,37,wait=29,glow=.68)
    for j in range(3):
        a=56+9*j;b=91+8*j;side=(-1,1,0)[j]
        path=[(a,0,122,145)]
        for i in range(1,7):
            q=i/7
            path.append((a+round((b-a)*q),side*(81+40*sin(pi*q))+29*(-1)**i,112+45*cos(q*3*pi+j)+23*(-1)**i,145+q*1255))
        path.append((b,0,130,1400))
        s.at('stinger_lane',a,path)
        c=['ffb71c','78efff','fff764'][j]
        s.emit('hex',c,95,b-a+3,alpha=Delivery,roll=pi/4,spin=.204,scale=Swell)
        s.emit('spark',c,69,b-a+3,alpha=Delivery,spin=-.173,glow=.92)
        s.emit('halo',c,134,b-a+3,glow=.60)
        s.emit('white',c,127,9,span=b-a-4,step=4,form=arc(8+j,.042),roll=j*1.96,spin=.22,glow=.94,scale=Swell)
        s.emit('hex',c,67,12,span=b-a,step=2,trail=1,spin=.162,glow=.54,scale=Dust)
        s.actor('rapid_sting',b,1,p=(26,8,29))
        s.emit('hex',c,164+j*11,15,scale=Bloom,spin=.16)
        s.emit('flare',c,168,13,alpha=Flash,spin=.09)
        flecks(s,c,count=9,life=26,speed=8)
    s.actor('cage',101,1,p=(16,11,7))
    s.emit('white',W,166,41,form=honeycomb(),spin=.1,roll=(.21,.05,0),glow=.91,bb=0,scale=[(0,.35),(.37,1),(.7,.91),(1,.2)])
    for j in range(3):
        s.emit('white',Gold,136,11,form=arc(j+11),spin=.062,roll=(1.28,0,j*tau/3),wait=4*j,span=26,step=12,scale=Pulse)
    s.emit('spark',Sun,31,27,count=8,ring=81,speed=.7,vel=(0,-1.,0),wait=29,vary=23,spin=.14,scale=Dust)
def slide(s):
    s.actor('embers',0,p=(0,8,0),feet=True)
    for side in (-1,1):
        s.emit('plume','ff7623',(59,101,1),21,p=(side*27,15,1),scatter=.85,vel=(0,1,-.44),span=29,step=5,glow=.82,spin=.02*side)
    s.emit('spark',Sun,21,18,vel=(0,4.5,0),speed=2,scatter=.76,g=-.31,span=36,step=2,glow=.92,scale=Dust)
    s.actor('flame_wake',24)
    for j in range(3):
        s.emit('silk',W,(216,163,306-42*j),59,form=firewake(j),roll=.16*j,spin=(0,0,.029),glow=.96,add=0)
    s.emit('halo','ff6616',151,62,glow=.48)
    s.emit('spark','ffc649',21,23,vel=(0,3,-4),speed=3,rad=16,g=-.16,span=51,count=2,trail=1,glow=.89,spin=.18,scale=Dust,vary=39)
    s.actor('skid',30,p=(0,3,0),feet=True)
    s.emit('halo','c4270d',(119,179,1),34,bb=4,span=48,trail=1,add=0,glow=.72,alpha=Flash,scale=Dust)
    s.emit('plume','ff7028',(71,117,1),26,vel=(0,2.6,0),scatter=(1.2,.4,.71),span=48,trail=1,glow=.66,tint=[(0,'ffed64'),(.34,'ff9d1d'),(1,'ae1117')],vary=41,rad=8)
    for t,x,z in [(32,0,0),(49,-87,470),(62,60,894)]:
        s.at('turn_sparks',t,(x,13,z))
        s.emit('streak','ffea91',(12,82,2),25,count=18,speed=7.3,vel=(0,4.2,1.8),bb=5,scatter=2,g=-.49,vary=41,scale=Dust)
        s.emit('halo','ff501c',181,24,bb=4,glow=.54,scale=Bloom)
    hit(s,78,Lava,1.08,g=.79)
    s.actor('backdraft',77,1,(0,2,2),feet=True)
    s.emit('white','ff5518',(95,108,95),30,form=crown(11,1.27),glow=.84)
    s.emit('plume','ffa432',(76,124,1),30,count=8,ring=64,speed=1.8,vel=(0,5,0),scatter=.79,vary=35,roll=-.11,rotjitter=.22,step=8,span=10,glow=.71,add=0,tint=[(0,'fff463'),(.47,'ff922a'),(1,'bd0d0d')])
    s.emit('plume','ff932c',(61,116,1),28,count=8,ring=53,speed=1.,vel=(0,5.4,0),scatter=1,vary=31,spin=.03,step=11,span=12,glow=.30)
    s.emit('spark',Gold,26,53,vel=(0,6,0),ring=94,count=21,speed=2.8,g=-.13,scatter=3,wait=8,vary=39,spin=.11,scale=Dust)
    s.actor('last_cinders',95)
    s.emit('drop',Lava,16,24,vel=(0,1,0),speed=2,rad=24,trail=1,span=30,tint=[(0,Gold),(1,Lava)],glow=.85,scale=Dust)
def echo(s,t,life,c,c2):
    for j,col in enumerate((c,c2)):
        s.at('return_echo',t,[(t,0,128,1400),(t+9,(-1)**j*77,145+j*41,926),(t+life-6,(-1)**j*52,136-j*48,341),(t+life,0,138,158)])
        s.emit('silk',col,(91,89,221),life+4,form=braid(1.23,.43,.34,'wind',j*pi),roll=(0,pi,0),spin=.12)
        s.emit('spark',col,23,17,trail=1,span=life,step=2,spin=.14,vary=35,rad=12)
        s.emit('flare',col,93,life+3,spin=.082)
def glow(s):
    s.at('lenses',0,(0,139,139))
    s.emit('halo','a95cff',189,82,glow=.59)
    for j,c in enumerate([Rose,Lilac,Ice]):
        s.emit('white',W,112-18*j,76-j*7,form=polygon(8,.041,c,'651bd1',1.,.10),roll=(.18*j,.1*j,j*pi/3),spin=.044*(-1)**j,wait=7*j,add=0,glow=.92,p=(0,0,j*11))
        s.emit('ring',c,85,34,glow=.66,wait=21+j*5,scale=[(0,1.31),(1,.19)])
    s.emit('white',W,(47,81,44),57,form=prism(6,.45,.54),roll=(.2,0,.32),spin=(.01,-.107,.019),wait=18,glow=.89,add=0)
    s.emit('flare','ffebff',192,32,wait=41,spin=.062)
    s.at('diffract',62,(0,139,139),beam=True)
    for j,c in enumerate((Rose,Ice,Lilac,'fff6ff')):
        R=(43,34,26,13)[j]
        m=Form().tube([(R*cos(j*2.05)*sin(pi*u/16),R*sin(j*2.05)*sin(pi*u/16),u*100/16) for u in range(17)],lambda t:(8.3-1.2*j)*(.56+.44*sin(pi*t)),W,7)
        s.emit('white',c,1,60,form=m,spin=.103,glow=.64,alpha=[(0,.44),(.21,.76),(.78,.97),(1,0)],scale=[(0,(.58,.58,.02)),(.3,(.91,.91,.40)),(.75,ONE),(.87,(1.37,1.37,1)),(1,(.1,.1,1))])
    s.at('spectrum_tip',62,[(62,0,139,139),(107,0,133,1397)])
    s.emit('flare','ffbce5',97,48,spin=.11,alpha=Delivery)
    s.emit('white',W,(27,47,26),21,form=prism(5),speed=3.3,trail=1,tumble=(.23,.29,.34),rad=29,vary=39,span=44,add=0,glow=.83,scale=Dust)
    hit(s,107,Lilac,1.17,g=.87)
    s.actor('prismatic_shock',106,1)
    for j,c in enumerate([Rose,'9975ff',Ice]):
        s.emit('white',c,218,29,form=polygon(8,.022,star=1.,opacity=.18),roll=(.32,0,j*.55),spin=.079,wait=j*4,scale=Bloom)
    flecks(s,Ice,26,life=52,size=40)
    echo(s,138,28,Ice,Rose)
    s.actor('light_screen',155,0,(0,78,96),feet=True)
    sc=[(0,(.03,.14,.1)),(.16,(.14,.83,.41)),(.30,(1.07,1.01,1)),(.48,ONE),(.84,ONE),(1,(.94,.15,.42))]
    for j,c in enumerate([Rose,Ice]):
        s.emit('white',W,(171-j*23,142-j*18,91),58,form=polygon(6,.032,c,'6130d1',z=.11,opacity=.52),p=(0,0,j*8),glow=.91,add=j,scale=sc,roll=j*pi/6)
    s.emit('white',Ice,116,52,form=honeycomb(),p=(0,0,13),glow=.45,scale=sc,wait=4)
    s.emit('flare','ffe7ff',(179,98,1),22,glow=.68,wait=10)
    flecks(s,Ice,15,life=56,speed=4.1)
def shadow(s):
    s.floor('eclipse',0)
    s.emit('halo','1d0930',403,77,bb=4,glow=.89,add=0)
    s.emit('silk','46125c',(283,153,283),61,form=braid(1.93,.48,.22,'vortex'),spin=(0,-.108,0),glow=.95,add=0)
    s.emit('streak','bb235d',(12,81,1),24,ring=106,count=11,speed=-3.1,vel=(0,4,0),span=32,step=13,bb=5,glow=.74)
    for sign in [-1,1]:
        path=[(17,sign*23,14,72),(37,sign*91,123,86),(55,sign*61,122,82),(70,sign*156,157,430),(85,sign*189,149,876),(96,sign*113,139,1239),(103,sign*12,126,1351),(110,-sign*54,55,1435)]
        s.at('crescent_flight',17,path)
        s.emit('white',W,(183,185,139),96,form=crescent(),roll=(-.14,.71*sign,pi if sign==1 else 0),add=0,glow=1,scale=[(0,.06),(.26,.73),(.43,.79),(.69,1.12),(.91,1),(1,.11)],alpha=[(0,0),(.19,1),(.92,1),(1,0)])
        s.emit('halo','ad1f57',202,92,glow=.34)
        s.emit('streak','ff3577',(16,97,1),12,span=47,rad=41,trail=1,bb=5,vel=(0,1,-6),wait=38,glow=.69)
        s.emit('spark','ec3b86',31,19,speed=1.52,span=52,rad=56,trail=1,wait=30,glow=.63,spin=.13)
    s.actor('bite',100,1,(25,11,28))
    s.emit('halo','140613',361,35,add=0,glow=.92,scale=Pulse)
    for j in (-1,1):
        s.emit('streak','ff2854',(33,334,1),16,roll=j*.68,wait=2,alpha=Flash)
        s.emit('white','e42451',241,17,form=arc(13+j,.019),roll=(1.57,0,j*.68),wait=4,add=0)
    s.emit('white','752457',(24,60,23),37,count=17,speed=8,form=prism(4),tumble=(.17,.16,.19),scatter=.73,vary=43,drag=.96,add=0,wait=4,scale=Dust)
    s.emit('spark','ff3661',26,33,count=19,speed=6.4,wait=5,vary=36,spin=.12,scale=Dust)
    echo(s,132,26,'a03288','ff4071')
    s.actor('obsidian',146,0,(0,78,96),feet=True)
    sc=[(0,(.13,.18,.12)),(.19,(.57,1.08,.94)),(.29,(1.13,1.02,1)),(.49,ONE),(.74,ONE),(1,(.63,.19,.15))]
    s.emit('white',W,(166,141,84),54,form=bladeshield(),add=0,glow=.82,scale=sc)
    s.emit('white',W,(145,142,86),55,form=polygon(4,.027,'f44572','700b4d',z=.18,opacity=.26),p=(0,0,14),glow=.75,scale=sc)
    s.emit('white',W,(41,67,29),46,form=prism(4,.42,.63),p=(0,0,29),roll=.035,spin=(0,.12,0),glow=.72,add=0,wait=5,tint=[(0,'e8275e'),(.3,'ff84ae'),(1,'8a2357')])
    s.emit('streak','ffe6fa',(28,149,1),19,roll=-.54,wait=11,glow=.74)
    s.emit('spark','ff405e',25,32,speed=4,wait=18,count=13,vary=43,scale=Dust,spin=.11)

def seed(s):
    ground(s,0,0,Lime,212,31)
    path=[(2,0,15,41),(17,0,85,56),(26,0,66,65),(31,0,97,86)]
    for j in range(1,15):
        u=j/14;path.append((31+round(59*u),65*sin(pi*u),95*(1-u)+21*u+185*4*u*(1-u),86+1314*u))
    s.at('seed_pod',2,path)
    sc=[(0,.08),(.15,.84),(.23,1.07),(.36,.88),(.76,1),(.96,.94),(1,.4)]
    alpha=[(0,0),(.1,1),(.94,1),(1,.56)]
    s.emit('white',W,(67,82,67),90,form=seedcase(),spin=(.018,.106,.013),add=0,scale=sc,alpha=alpha)
    s.emit('halo',Lime,159,92,glow=.53,scale=sc,alpha=alpha)
    for j in (-1,1):
        s.emit('white',W,(43,83,55),77,form=leaf(),roll=(.54,0,j*.89),p=(j*18,53,0),spin=(0,.13,0),wait=12,add=0)
    s.emit('spark','deff7e',28,21,trail=1,span=59,wait=29,rad=24,vary=43,spin=.116,glow=.92)
    s.emit('white',W,(24,43,31),29,form=leaf(),tumble=(.12,.13,.17),add=0,trail=1,span=55,step=4,wait=28,rad=25,vel=(0,1,0),g=-.12)
    s.floor('loam',88,1)
    s.emit('halo','512711',226,53,bb=4,add=0,glow=.61,scale=Bloom)
    s.emit('white','c59948',(27,31,27),26,form=prism(4),count=18,speed=4.8,ring=27,vel=(0,9,0),scatter=2.,vary=41,g=-.70,tumble=(.32,.19,.09),add=0,scale=Dust)
    s.emit('flare','e9c369',207,14,p=(0,24,0),wait=2,spin=.067,glow=.94)
    s.emit('streak','abda56',(12,65,1),17,count=13,speed=9,bb=5,drag=.96,wait=2,vary=28)
    for j in range(3):
        s.actor('tendrils',94+4*j,1,(0,1.6,0),feet=True)
        s.emit('white',W,(74+j*4,151-j*7,74+j*4),92-j*4,form=sprig(tau*j/3,.89+.09*j),glow=.93,add=0,spin=(0,.015,0),
               scale=[(0,(.19,.03,.19)),(.17,(1,.11,1)),(.46,(.91,.89,.91)),(.56,(1,1.03,1)),(.72,ONE),(.88,(1.07,.91,1.07)),(1,(.92,.41,.92))])
        s.emit('silk','9aee3f',(187,147,187),63,form=braid(.93,.45,.062,'up',tau*j/3),spin=(0,-.073,0),scale=Bloom,glow=.71)
    for i in range(7):
        a=i*tau/7
        s.actor('canopy_leaf',128+i*2,1,(cos(a)*64,131+14*sin(a*3),sin(a)*64),feet=True)
        s.emit('white',W,(63,104,59),53,form=leaf(),roll=(1.18,pi*.5-a,0),spin=(.008,.006,0),add=0)
        s.emit('flare','fff6ab',47,27,glow=.72,spin=.083,wait=13)
    s.actor('dew',141,1,(0,143,0),feet=True)
    s.emit('white',W,(27,52,35),49,form=leaf(),tumble=(.18,.11,.13),ring=77,count=11,vel=(0,1,0),g=-.21,scatter=2,add=0)
    s.emit('drop',Mint,21,37,ring=94,count=9,scatter=1.9,vary=37,g=-.17,span=17,step=14)
    s.emit('spark','e6ee7b',31,42,ring=85,count=13,scatter=2,vary=42,spin=.095,rotjitter=pi)
def frost(s):
    s.at('snow_glass',0,(0,127,141))
    s.emit('halo','4dbfff',264,77,glow=.58)
    s.emit('white',W,131,73,form=snowwheel(),roll=(.08,.17,0),spin=.083,glow=.91,scale=[(0,.13),(.36,.7),(.57,1),(.76,.93),(.85,1.11),(1,.4)])
    s.emit('white',Ice,139,42,form=polygon(6,.039,'6ccfff','197dba',opacity=.46),spin=-.09,glow=.83,wait=19,add=0)
    s.emit('crystal','b5efff',33,32,ring=77,count=9,speed=-2.1,scatter=1.1,span=39,step=17,rnd=27,vary=34,spin=.12)
    for j in (-1,1):
        s.at('polar_gust',61,[(61,0,127,141),(75,84*j,119,496),(87,0,102,864),(97,-68*j,76,1152),(107,0,128,1392)])
        s.emit('silk',Ice,(131,155,368),53,form=braid(1.14,.38,.25,'wind',j*pi/2),spin=j*.182,glow=.77)
        s.emit('crystal','8cf7ff',86,47,spin=.086*j,alpha=Delivery)
        s.emit('halo','69d2ff',153,21,trail=1,span=46,step=3,glow=.25)
        s.emit('white',W,(21,55,23),23,form=prism(5),bb=5,speed=2.7,vel=(0,0,-4.1),trail=1,span=44,step=2,rad=29,tumble=.27,vary=39,add=0)
        s.emit('spark','bdffff',23,18,count=2,speed=3.4,rad=41,span=43,trail=1,spin=.136,vary=42)
    s.actor('freeze',96,1,(0,1.8,0),feet=True)
    s.emit('white',W,(91,145,91),28,form=icecage(),add=0,glow=.71,alpha=[(0,0),(.28,.82),(.75,.97),(.83,.95),(1,0)],scale=[(0,(.58,.06,.58)),(.39,(1,.77,1)),(.59,(.96,1,.96)),(.8,ONE),(1,(1.14,.95,1.14))])
    s.emit('crystal','9cdafa',269,61,bb=4,glow=.68)
    hit(s,118,'8affff',1.23,'crystal',g=.79)
    s.actor('fracture',118,1)
    s.emit('white',W,(27,76,24),37,form=prism(4),speed=10,count=26,vel=(0,6,0),drag=.954,scatter=2,g=-.34,vary=43,tumble=(.31,.17,.22),rotjitter=(pi,pi,pi),add=0,scale=Dust)
    s.emit('crystal','c5ffff',54,49,ring=63,count=13,speed=4.1,vel=(0,5,0),g=-.22,scatter=3,vary=39,spin=.13,scale=Dust)
    flecks(s,Ice,count=25,life=42,size=32,speed=7)
    s.at('rime',142,(0,117,0),1)
    s.emit('silk','b3faff',(398,84,398),48,form=braid(1.33,.46,.29,'up'),spin=(0,-.111,0),glow=.42,vel=(0,-2.1,0))
    s.emit('crystal',Ice,39,44,rad=128,vel=(1,-2,0),span=18,spin=.062,scatter=1.6,vary=41,glow=.71)
def swirl(s):
    s.actor('pixies',0)
    s.emit('star','ff84d5',31,35,ring=86,count=8,speed=-1.41,vel=(0,3,0),g=-.076,scatter=.98,span=29,step=14,rotjitter=.32,spin=.085,glow=.81,vary=37)
    s.emit('halo','ffa4ce',245,61,glow=.39)
    s.actor('garland',14,0,(0,4,0),feet=True)
    for j,c in enumerate(('ff80b6','84faf5','fff691')):
        s.emit('silk',c,(184,138,184),58-j*3,form=braid(.76,.47,.29,'up',j*tau/3),spin=(0,-.104,0),wait=j*5,glow=.59)
    s.at('sugar_rush',48,[(48,0,113,92),(62,0,121,129),(75,38,146,397),(88,84,213,679),(101,27,175,993),(113,-41,105,1217),(121,0,122,1400)])
    for j,col in enumerate((Rose,'63ede1','ffd872')):
        s.emit('silk',W,(188,177,357),81-j,form=rope(j*tau/3,col),spin=.169,glow=.93,add=0,wait=j,scale=[(0,.08),(.18,(.82,.82,.29)),(.41,ONE),(.77,(1.17,1.17,1)),(.91,ONE),(1,.19)])
        s.emit('star',col,46,27,span=63,wait=11,step=4,trail=1,rad=68,speed=2.87,vary=47,rotjitter=pi,spin=.114,scale=Dust)
    s.emit('white',W,91,76,alpha=Delivery,form=polygon(10,.18,'fff395','ffbdb3',.46,z=.22,opacity=.97),bb=0,spin=.097,glow=.89)
    s.emit('halo',Rose,155,77,glow=.50,alpha=Delivery)
    hit(s,121,Rose,.97,'star',.68)
    s.actor('confetti',119,1)
    for j,c in enumerate(('ff7dbb','78f7f1','ffe884')):
        s.emit('white',W,57-j*5,49,form=polygon(10,.19,'fff9cc',c,.48,.18,.99),bb=0,add=0,speed=7.8,vel=(0,5.,0),drag=.958,g=-.25,scatter=2.,count=8,vary=34,spin=.093,tumble=.11,rotjitter=pi,scale=Dust,wait=j*2)
        s.emit('spark',c,41,41,count=11,ring=84,vel=(0,4,0),speed=3,g=-.36,vary=34,spin=.132,wait=j*7)
    s.at('wish_return',150,[(150,0,102,1400),(162,-62,216,1089),(171,7,149,535),(181,0,97,19)])
    for j,c in enumerate((Rose,Mint)):
        s.emit('silk',c,(103,105,276),43,form=rope(j*pi,c),roll=(0,pi,0),spin=.142,glow=.84)
        s.emit('star',c,37,24,span=32,trail=1,step=3,spin=.15,rad=45,vary=43)
    cure(s,178,Mint,'ffbadd')
    s.actor('last_note',188,p=(0,47,0))
    s.emit('star','fff8b1',64,32,vel=(0,1.5,0),roll=-.35,spin=.029)
def volley(s):
    s.floor('footwork',0)
    for i in range(5):
        s.emit('paw','ffd27b',91,26,p=((i%2-.5)*76,.2,i*25-57),roll=(0,.185*(-1)**i,0),bb=4,wait=i*7,glow=.84,scale=Pulse)
    s.actor('crouch',15)
    s.emit('spark','fff3b5',36,24,ring=92,count=10,speed=-3.56,scatter=.59,rotjitter=pi,spin=.092)
    s.emit('halo','ff9512',169,36,glow=.54,scale=Pulse)
    for j,(t,x,z) in enumerate([(42,0,0),(56,-38,305),(72,56,729)]):
        c=[Gold,Ice,'ffce77'][j]
        s.at('spring',t,(x,3,z))
        s.emit('paw',c,186+j*21,31,bb=4,roll=(0,j*.29,0),glow=.82)
        s.emit('ring',c,248+31*j,24,bb=4,scale=Bloom)
        s.emit('star',c,33,28,ring=58,count=9,speed=2.76,vel=(0,6,0),scatter=1.4,g=-.41,vary=39,spin=.171)
    s.actor('starlight_tail',42,p=(0,9,-18))
    for j,c in enumerate([Gold,'96f7ff']):
        s.emit('silk',c,(122,126,214),66,form=braid(1.018,.41,.21,'candy',j*pi),spin=.118,glow=.87)
        s.emit('spark',c,33,26,speed=.73,vel=(0,2,-2),rad=31,g=-.18,vary=35,span=59,step=3,wait=2*j,trail=1,spin=.105)
    s.actor('last_bound',74)
    s.emit('ring','ffda81',187,31,glow=.66)
    s.emit('paw','ffe59d',86,21,glow=.65,bb=0,trail=1,span=23,step=8,spin=-.03)
    s.actor('check',103,1,(27,11,32))
    s.emit('halo','ff7d1a',275,26,glow=.54)
    s.emit('paw','ca5915',179,26,add=0,glow=.82,alpha=Flash)
    s.emit('paw','fff5bc',154,24,glow=.62,alpha=Flash)
    s.emit('white',W,212,32,form=polygon(10,.064,'ffdf75','ffca5b',.62,opacity=.19),bb=0,spin=-.043,scale=Bloom)
    s.emit('streak','fffada',(13,107,1),22,bb=5,glow=.58,speed=11,count=16,vary=37,drag=.914,scale=Dust)
    for j,c in enumerate([Ice,'ffd669']):
        s.emit('star',c,53,37,count=11,speed=8.,vel=(0,3,0),scatter=2,drag=.961,g=-.17,vary=42,wait=5*j,spin=.092,tumble=.13,rotjitter=pi)
    ground(s,109,1,Gold,386,26)
    s.actor('rebound',114)
    s.emit('spark','ffc070',33,26,vel=(0,1,0),g=-.09,rad=32,speed=1.34,vary=42,trail=1,span=35,step=2,spin=.153)
    ground(s,146,0,'ffcb91',183,22)
    s.actor('dust',146,p=(0,8,0),feet=True)
    s.emit('star',Ice,28,26,ring=51,count=8,speed=1.2,vel=(0,4,0),g=-.21,spin=.158,tumble=.15)
SCENES={729:zigzag,730:breaker,731:floaty,732:plasma,733:bubble,734:buzz,735:slide,736:glow,737:shadow,738:seed,739:frost,740:swirl,741:volley}
if __name__=='__main__':export(SCENES)
