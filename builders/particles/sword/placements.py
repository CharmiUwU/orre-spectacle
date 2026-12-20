"""Read particle placement tracks directly from Sword BSEQ, including field and screen anchors."""
from pathlib import Path
import collections,struct,sys,json,math
sys.path.insert(0,str(Path(__file__).resolve().parent))
import os
import scene,placement as deliver

import show
from bseq import Bseq
def cstr(data):return data.split(b'\0',1)[0].decode('latin1')
count=collections.Counter()
def typed_rows(script):
    data=Bseq((Path(os.environ['ORRE_SWORD'])/'bin/battle/waza/sequence'/(script+'.bseq')).read_bytes(),script)
    rows=[]
    for r in data.records:
        cond={show.COND.get(i,'c%d'%i):v for i,v in enumerate(r.opts) if v}
        par=show.fmt(r.params) if 96<=r.idx<=119 else ''
        if r.idx in (98,99,100,104,105,111,115):
            # The text preview mistakes IEEE floats in the printable ASCII range for strings.
            if '"' in par:count[f'recovered_c{r.idx}']+=1
            par=' '.join(show.words(r.params))
        rows.append(dict(a=r.start,b=r.end,group=r.group,cmd=f'c{r.idx}',name=show.NAMES.get(r.idx,''),params=par,
                         cond=cond,binary=r.params))
    return rows
def floats(row,off):
    return list(struct.unpack_from('<3f',row['binary'],off))
def track(row):
    return {'from':row['a'],'to':row['b'],'cmd':row['cmd'],'conditions':row['cond'],'offset':[0.0]*3,
       'node':None,'side_param':None,'ref':None,'raw':row['params']}
def place(pr,stops,script):
    placed=deliver.placement(pr,stops,script)
    cmds=[r for r in scene.group_commands(script,pr) if scene.effect_cmd(r)]
    models=scene.model_groups(script)
    tr=[]
    for r in cmds:
        i=r['cmd']; a=r['a']; raw=r['binary']
        if i in scene.PLACE_CMDS:
            t=deliver.anchor_entry(r,script)
            if i=='c99':t['offset']=floats(r,8)
            if i=='c98':
                t['offset']=floats(r,0)
                if not any(x['kind']!='offset' and x['from']<=a for x in tr):t['kind']='camera'
            if i in ('c101','c102','c110'):
                group,=struct.unpack_from('<i',raw)
                if group==-1:
                    t.update(kind='release',side_param=None,ref=None)
                elif group in models:
                    t.update(kind='model',ref=group,side_param=None,node=cstr(raw[4:36]))
                    count['model_'+i]+=1
                else:count['unmatched_'+i]+=1
        elif i in ('c100','c111','c115'):
            # c99 and c111 at one tick are a placement and a follow flag on the same actor.
            # The port follows c99 live. Keep its more specific body point and authored offset.
            if i!='c115' and any(x['a']==a and x['cmd']=='c99' and scene.compatible(x['cond'],r['cond']) and
                                   (i=='c111' or r['b']==a) for x in cmds):continue
            t=track(r)
            if i=='c111':
                attached,who,point=struct.unpack_from('<iii',raw)
                if not attached and tr:t.update(kind='release')
                else:t.update(kind='ground',side_param=who,node=f'point {point}',offset=floats(r,12),move=False)
            elif i=='c100':
                who,=struct.unpack_from('<i',raw)
                off=floats(r,4)
                if who==2:
                    # Mid-field positions use the defender's axes, plus half Sword's gap.
                    who=1;off[2]+=700.
                    count['field_origin']+=1
                t.update(kind='ground',side_param=who,node='point 0',offset=off,move=(r['b']>a))
            else:
                depth,x,y,z=struct.unpack_from('<4f',raw)
                t.update(kind='camera',offset=[x,y,depth-z])
            count['extra_'+i]+=1
        else:continue
        assert len(t['offset'])==3 and all(math.isfinite(v) for v in t['offset']), (pr,t)
        tr.append(t)
    tr.sort(key=lambda t:t['from'])
    if placed['pack'] in ('ew370_df_hit','ew444_hit','ew414_hit'):
        # Attach the strikes above the floor. The stock target point 15 is on the feet.
        # Use body-relative point 5 for small and large battlers, preserving the vertical bias.
        for t in tr:
            if t['kind']=='ground' and t['side_param']==1:
                t['node']='point 5'
                if placed['pack']=='ew370_df_hit':t['offset'][1]=-12.
    if tr:placed['anchor']={k:tr[0][k] for k in ('kind','node','offset','side_param','ref')}
    placed['track']=tr
    scales=[r for r in cmds if r['cmd']=='c104']
    assert len(placed['scale'])==len(scales)
    for s,r in zip(placed['scale'],scales):
        s['xyz']=floats(r,0)
        assert max(map(abs,s['xyz']))<10000
    return placed
def make(entry):
    sc=entry['script']
    lines=scene._lines[sc]=typed_rows(sc)
    stops={}
    for r in lines:
        if r['cmd']=='c96':stops.setdefault(r['group'],[]).append(r['a'])
    placed=[place(s,stops,sc)for s in entry['particles']]
    if sc=='ew615':
        import waves
        for s in placed:waves.placement(s)
    if sc=='ew620':
        import flight
        for s in placed:flight.placement(s)
    if sc=='ew694':
        # Aurora Veil uses c0=1 for the camera only. Pick c0=7 (the first
        # visible attack branch) without modifying selected camera, model or pose.
        for prop in placed:
            if prop['conditions'].get('c0')!=7:continue
            for r in [prop,*prop['track'],*prop['scale']]:
                if r['conditions'].get('c0')==7:
                    r['conditions']={k:v for k,v in r['conditions'].items() if k!='c0'}
    return dict(script=sc,frame_rate=60,sets=placed)
