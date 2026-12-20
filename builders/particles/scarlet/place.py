"""Port Scarlet single-battle particle transforms from the source timelines to DMPL."""
from pathlib import Path
import json, sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from objects import catalog, get_map, events
import locators

ZERO = [0.,0.,0.]
ONE = [1.,1.,1.]
POINT = {'':0, 'origin':0, 'eff_center01':31, 'eff_center':31, 'eff_front01':31, 'eff_overhead01':8,
         'eff_headcenter01':8, 'eff_rangeattack01':6, 'eff_rangeattack02':6, 'eff_attack01':6,'feeler_e_02':6}
FORWARD = {'eff_front01':32, 'eff_rangeattack01':66, 'eff_rangeattack02':66, 'eff_attack01':32}
SIDE = {'ATK':0, 'DEF':1, 'DEF01':1}
CONDITIONS = {'side':1, 'target_size':63}
VARIANTS=('20873','30873','40873','20904','30904','40904','50904')
def read(k):
    if str(k) in VARIANTS:return json.load(open(f'../scarletseq/deliver/variants/{k}.json'))
    return json.load(open('../scarletseq/deliver/charge/905.json')) if int(k)==10905 else events(k)
def times(x):
    return {'from':x['start'], 'to':max(x['start'],x['end']-1),'conditions':{}}
def cm(a):
    return [round(100*v,5) for v in a]
def uset(k, src):
    p=read(k)
    selected=sorted([x for x in p['events'] if x['selected']], key=lambda x:x['start'])
    nodes=get_map(src)
    starts=[x for x in selected if x['command']=='Particle/Emit']
    sets=[]
    for begin in starts:
        at=begin['start']; name=begin['target']
        obj=[x for x in selected if x['target']==name]
        next_at=min([x['start'] for x in obj if x['command']=='Particle/Emit' and x['start']>at]+[p['frames']])
        stop=next((x for x in obj if x['command']=='Particle/Stop' and at<=x['start']<next_at),None)
        end=next_at-1
        if stop and stop['args']['Kill']:end=stop['start']
        on=[x for x in obj if x['start']<=end]
        tr=[]; sc=[{'from':0,'to':0,'xyz':[100.,100.,100.],'conditions':{}}]; rot=ZERO[:]
        for x in on:
            c=x['command']; a=x['args']
            if c in ('GameObject/SetTranslation','GameObject/AttachTransform'):
                if not a['Target'] and any(y['command']=='GameObject/AttachTransform' for y in on):
                    continue
                who=SIDE.get(a['Target'],tr[-1]['side_param'] if tr else 0)
                node=a['Node']; pt=POINT[node]
                ofs=cm(a.get('Translation',ZERO))
                ofs[2]+=FORWARD.get(node,0)
                if node=='eff_overhead01':ofs[1]+=30
                if a.get('RayCast') or any(y['command']=='Physics/CastRay' and y['start']==x['start'] for y in on):
                    pt=0; ofs[1]=0
                if c=='GameObject/AttachTransform' and a['Target'] in SIDE:
                    node_name={0:'Origin',31:'Waist',6:'loc_upper',8:'Head'}[pt]
                    tr.append(dict(times(x),to=x['start'],kind='pokemon',cmd=c,node=node_name,side_param=who,offset=ZERO,ref=None,raw=json.dumps(a)))
                    if any(ofs):tr.append(dict(tr[-1],kind='offset',offset=ofs,node=None))
                    continue
                if a['Target']=='front_cast':
                    who,pt,ofs=1,0,[0.,0.,32.]
                if a['Target']=='weapon':
                    who,pt,ofs=1,0,[0.,80.,232.]
                if a['Target']=='moon':
                    who,pt,ofs=0,6,[0.,0.,81.]
                if not a['Target'] and tr:
                    pt=int(tr[-1]['node'].split()[1])
                    ofs=[v+w for v,w in zip(ofs,tr[-1]['offset'])]
                tr.append(dict(times(x),kind='ground' ,cmd=c,node=f'point {pt}',side_param=who,offset=ofs,ref=None,raw=json.dumps(a)))
            elif c=='GameObject/SetScale':
                v=a['Scale']
                sc.append(dict(times(x),xyz=cm(v)))
            elif c=='GameObject/SetRotationByTarget':
                rot=a['Offset'][:]
                if tr and SIDE.get(a['Target'])!=tr[-1]['side_param']:rot[1]+=180
            elif c=='GameObject/SetRotationtoTarget':
                rot=[a['OffsetRotateX'],a['OffsetRotateY'],0.]
                if tr and SIDE.get(a['Target'])==tr[-1]['side_param']:rot[1]+=180
            elif c=='GameObject/SetRotation':
                rot=a['Rotation'][:]
        assert tr,(k,name)
        # The host measures user-relative effects against the user's
        # animated body. A projectile switches to the target only when its
        # scripted glide starts. The 3-D beam lookup accepts both kinds.
        if int(k)==893 and name in ('hammer','hammer_appear'):
            # A native 4:3 composition: match the pivot's reach to the head
            # of the same source hammer after its parent scale is applied.
            tr[-1]['offset']=[0.,74.,310.]
            for ramp in sc:ramp['xyz']=[.54*v for v in ramp['xyz']]
        if int(k)==904 and name=='flash':tr[-1]['offset']=[0.,54.,205.]
        if int(k)==902 and name in ('chawan','chasen','smoke','matcha_bubble','stream','bullet'):
            # The tea service belongs to the user's side, independent of the
            # target's height. The whisk's final tilt is in the emitter frame.
            tr=tr[:1]; rot=ZERO[:]
            tr[0]['offset'][2]-=70.
        if int(k)==878 and name in ('bom','impact','hit','nigiyakasi'):
            # The impact's three overlapping apertures share one focal point.
            # Keep the incoming wheel legible in the narrower XD frame.
            for ramp in sc:ramp['xyz']=[v*.78 for v in ramp['xyz']]
        if int(k)==901 and name in ('moon','beam','cloud'):
            tr[0]['offset']=[0.,16.,104.]
        if int(k)==876 and name in ('at_beam','charge','muzzle'):
            tr[0]['offset'][2]=88.
        if int(k)==835 and name in ('beam','charge','muzzle','muzzleflash'):
            tr[0]['offset'][2]=103.
        updated=[]
        for i,t in enumerate(tr):
            node=t['node']
            if (t['kind']=='ground' and t['side_param']==0 and t['from']==t['to'] and
                (node=='point 6' or (node=='point 31' and int(k) in (902,834,838,859,861,889))) and
                int(k) not in (836,878) and not any(z['kind']=='ground' and z['to']>z['from'] for z in tr[:i])):
                updated.append(dict(t,kind='pokemon',offset=ZERO,node='loc_upper' if node=='point 6' else 'Waist'))
                if any(t['offset']):updated.append(dict(t,kind='offset',node=None))
            else:updated.append(t)
        tr=updated
        anchor={a:tr[0][a] for a in ['kind','node','offset','side_param','ref']}
        assert len(set(v for _,v in nodes[name]))==1,(k,name,nodes[name])
        commands=[dict(cmd=q['command'],name=q['track'],frames=[q['start'],q['end']-1], conditions={},params=json.dumps(q['args'])) for q in on]
        group=begin['group']
        length={(835,'beam'):1.,(876,'at_beam'):1.,(901,'beam'):8.83}.get((int(k),name))
        if length:
            group|=0x4000
            for ramp in sc:
                size=ramp['xyz']
                ramp['xyz']=[size[0],size[2],100./length]
            rot=ZERO[:]
        sets.append(dict(pack=nodes[name][0][1],start=at,end=end,stop=stop['start'] if stop else None,
                         group=group,conditions=CONDITIONS,anchor=anchor,track=tr,scale=sc,
                         rotate_deg=rot,commands=commands,source_object=name))
    locators.stage(k,selected,Path(f'deliver/keys/move-{k}'),sets)
    for s in sets:
        s['anchor']={a:s['track'][0][a] for a in ['kind','node','offset','side_param','ref']}
    return {'script':p['script'],'frame_rate':60,'sets':sets}
if __name__=='__main__':
    for k in (sys.argv[1:] or [*catalog['keys'],'10905',*VARIANTS]):
        path=Path(f'deliver/keys/move-{k}')
        path.mkdir(exist_ok=True,parents=True)
        result=uset(k,int(k)%10000)
        (path/'placements.json').write_text(json.dumps(result,indent=1)+'\n')
        print(k,len(result['sets']))
