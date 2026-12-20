"""Partner actor choreography and contact corrections for the 11g field."""
import math

def interpolate(nodes,t):
    """Piecewise cubic with sign-limited tangents through every mark."""
    if t<=nodes[0][0]:return nodes[0][1:]
    if t>=nodes[-1][0]:return nodes[-1][1:]
    def slope(i,k):
        a,b=nodes[i],nodes[i+1]
        return (b[k]-a[k])/(b[0]-a[0])
    def tan(i,k):
        if i in (0,len(nodes)-1):return 0.
        a,b=slope(i-1,k),slope(i,k)
        return 2*a*b/(a+b) if a*b>0 else 0.
    i=next(i for i in range(len(nodes)-1) if t<=nodes[i+1][0])
    a,b=nodes[i],nodes[i+1]
    h=b[0]-a[0];u=(t-a[0])/h;w=u*u*(3-2*u)
    return [a[k]+w*(b[k]-a[k])+h*u*(1-u)*((1-u)*tan(i,k)-u*tan(i+1,k))
            for k in range(1,len(a))]

def path(p):
    # Only the approach of moving attackers changes. Ground marks,
    # authored heights, take-off, landing and return ticks stay fixed.
    # Leave different clearances for a tucked, diving or sliding attack.
    gap={62:154,118:151,78:143,104:147}
    if not p['path'] or p['hit'] not in gap:return p['path']
    peak=max(row[3] for row in p['path'])
    if peak<1100:return p['path']
    taper=(peak-(1400-gap[p['hit']]))/(peak-1100)
    return [[t,x,y,round(z-taper*max(0,z-1100),3)] for t,x,y,z in p['path']]

def tracks(n,p):
    cues=[]
    def cue(a,b,c,xyz=(0,0,0),w=0,ease=0):
        assert 0<=a<=b<p['frames'] and all(math.isfinite(x) for x in xyz)
        cues.append(dict(start=a,end=b,command=c,who=w,ref=w,node=0,relative=0,ease=ease,
                         xyz=[round(x,3) for x in xyz]))
    h=p['hit'];nodes=path(p)
    if nodes:
        assert nodes[0]==[0,0,0,0] and nodes[-1][1:]==[0,0,0]
        # Host interpolation is linear on these short spans. Each authored
        # mark lands exactly on its tick without causing a stop in midair.
        for a,b in zip(nodes,nodes[1:]):
            assert b[0]>a[0]
            for t in range(a[0],b[0],3):
                end=min(t+3,b[0])
                cue(t,end,2,interpolate(nodes,end))
    # Restrained pitch, yaw and bank. Avoid scaling the rig or displacing
    # charge shots away from the field-based particle origins.
    banks={
       729:[(0,0,0,0),(26,-4,0,0),(37,9,-11,8),(46,7,12,-9),(59,11,-2,2),(68,3,0,0),(82,-8,4,5),(103,0,0,0)],
       730:[(0,0,0,0),(17,-5,-6,3),(39,5,8,-8),(61,-4,4,6),(86,3,0,0),(99,0,0,0)],
       731:[(0,0,0,0),(11,6,0,0),(32,-8,8,-6),(60,-5,-8,6),(82,0,0,2),(110,16,0,-5),(122,6,0,0),(142,-10,9,8),(163,0,0,0)],
       735:[(0,0,0,0),(25,-5,-6,2),(43,10,-11,9),(59,9,7,-10),(74,12,0,3),(86,0,0,0),(105,-6,8,5),(125,0,0,0)],
       741:[(0,0,0,0),(33,6,0,0),(49,-6,-5,6),(56,5,0,2),(64,-5,6,-6),(72,6,0,-3),(88,-6,-4,6),(102,12,0,1),(112,4,0,0),(130,-7,-8,-5),(149,0,0,0)]}
    if n in banks:
        for a,b in zip(banks[n],banks[n][1:]):cue(a[0],b[0],9,b[1:],ease=1)
    else:
        launch={732:95,733:36,734:57,736:62,737:55,738:31,739:61,740:62}[n]
        sign=1 if n%2 else -1
        cue(launch-20,launch-5,9,(-3,4*sign,-2*sign),ease=1)
        cue(launch-5,launch+3,9,(5,-3*sign,sign),ease=1)
        cue(launch+3,launch+19,9,ease=1)
    # The main battle reaction runs once at contact. Add a short recoil
    # behind it, then settle the same rig back onto its original anchor.
    impulse={729:25,730:21,731:22,732:31,733:12,734:14,735:26,736:19,
             737:21,738:13,739:17,740:14,741:28}[n]
    cue(h,h,18,w=1)
    cue(h,h+6,2,(0,impulse*.16,-impulse),w=1,ease=1)
    cue(h+6,h+27,2,w=1,ease=1)
    cue(h,h+15,32,(impulse*.27,impulse*.13,0),w=1)
    if n==734: cue(h+16,h+30,32,(3,1.5,0),w=1)
    # Shorten the approach to match the defender's size at impact.
    if n in (731,741):
        end,peak=(1179,1249) if n==731 else (1193,1253)
        for q in cues:
            z=q['xyz'][2]
            if not q['who'] and q['command']==2 and z>1100:
                q['xyz'][2]=round(1100+(z-1100)*(end-1100)/(peak-1100),3)
    return sorted(cues,key=lambda q:q['start'])

