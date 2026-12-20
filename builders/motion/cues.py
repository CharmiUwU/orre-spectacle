"""Translate Sword and Scarlet actor cues to local XD axes."""
import math,struct
def words(p):
    out = []
    for i in range(0, len(p) - 3, 4):
        u = struct.unpack_from('<I', p, i)[0]
        f = struct.unpack_from('<f', p, i)[0]
        if u == 0:
            out.append('0')
        elif 0x00800000 <= (u & 0x7fffffff) < 0x7f800000 and 1e-5 < abs(f) < 1e7 and not (u < 0x01000000):
            out.append('%.6g' % f)
        elif u > 0x7fffffff:
            out.append(str(u - (1 << 32)))
        else:
            out.append(str(u))
    return out


def f(x):
    assert math.isfinite(float(x)),x
    return str(float(x))+'f'
def row(r):
    i=r.idx
    if i not in (2,3,5,7,8,9,18,23,32):return
    a=list(map(float,words(r.params)))
    who=int(a[0]);ref=who;node=rel=ease=0
    if who not in (0,1):return
    if i in (2,7,9):
        xyz=a[1:4];rel=int(a[4]);ease=int(a[7 if i==2 else -1])
    elif i==3:
        ref,node=int(a[1]),int(a[2]);xyz=a[3:6];rel=int(a[7]);ease=int(a[11])
        if ref not in (0,1):return
    elif i==5:xyz=(0,0,0)
    elif i==8:node=int(a[1]);xyz=a[3:6];rel=int(a[6]);ease=int(a[7])
    elif i in (18,23):
        if not ((who==1 and i==18 and a[1]==16) or (who==0 and a[1]>=30)):return
        xyz=(a[1],0,0)
    elif i==32:xyz=a[1:4]
    return dict(start=r.start,end=r.end,command=i,who=who,ref=ref,node=node,relative=rel,ease=ease,xyz=xyz)
def scarlet(k):
    out=[]
    for e in sorted(k['events'],key=lambda z:z['start']):
        who=int(e['who']); xyz=e.get('xyz',[float(e.get('motion',0)),0,0])
        cmd={'hit':18,'attack':23,'scale':7,'rotation':9,'offset':3}[e['kind']]
        rel=2 if cmd==3 and 'ref' not in e else int(e.get('relative',False))
        out.append(dict(command=cmd,start=e['start'],end=e['end'],who=who,ref=e.get('ref',who),
                        relative=rel,ease=e['ease'],node=0,xyz=xyz))
    return out

