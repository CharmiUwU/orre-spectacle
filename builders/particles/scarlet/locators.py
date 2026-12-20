"""Animate actual Scarlet prop transforms and multi-key rotating particle frames via DMMD."""
import json, shutil
from pathlib import Path

def event(x,c,v,**params):
    return dict(a=x['start'], b=max(x['start'],x['end']-1), c=c,
                ease=x['args'].get('EasingType',0),v=v,**params)

def stage(k,selected,path,sets):
    key=int(k)%10000
    ogerpon = key==904 and int(k)!=904
    if ogerpon:
        # The source elemental animations attach their aura to feeler_e_02.
        # XD lacks that animated joint. Drive the supplied non-exclusive prop
        # along the original toss and swing path, matching the longer charge
        # and the elemental attack's actual impact (frame 146).
        base=Path('deliver/keys/move-904')
        model=json.load(open(base/'model.json'))
        for file in ('model.json','model-source.json',model['gx'],model['low']):
            shutil.copyfile(base/file,path/file)
        fallback=json.load(open('../scarletseq/deliver/events/904.json'))
        def shift(f):
            return f+27 if f>=89 else round(25+(f-45)*91/44)
        selected=selected+[dict(x,start=shift(x['start']),end=shift(x['end'])) for x in fallback['events']
            if x['selected'] and x['target']=='weapon' and x['command'].startswith('GameObject/')]
        selected.sort(key=lambda x:x['start'])
    objects=[]; models=[]
    def obj(group,mi,start,end,events):
        objects.append(dict(group=group,mi=mi,a=start,b=end,size=63,speed=1.,mstart=start,
                            events=sorted(events,key=lambda t:(t['a'],t['b']))))
    if key in (904,919):
        models.append(json.load(open(path/'model.json')))
        name='weapon' if key==904 else 'at_chain'
        ev=[]
        for x in selected:
            c=x['command']; a=x['args']
            if key==904 and x['target']==('ATK' if ogerpon else 'weapon'):
                if c=='Title/BlendColor/RimBlend':
                    ev.extend([event(x,144,a['Color'],i0=0,i1=1),
                               event(x,145,[a['Intensity']*.155],i0=0,i1=2),
                               event(x,145,[a['RimPower']],i0=0,i1=3)])
                elif c=='Title/BlendColor/ResetRim':
                    ev.append(event(x,145,[.1],i0=0,i1=2))
            if x['target']!=name:continue
            if c=='GameObject/SetTranslation':
                off=[round(q*100,5) for q in a['Translation']]
                who=int(a['Target']!='ATK')
                if key==904:
                    # front_cast is placed on DEF's forward point, projected onto the floor.
                    off[2]+=5
                    if off[1]>90:off[1]=74.
                elif not who:off[2]+=32
                ev.append(event(x,125,off,i0=who,i1=0 if key==904 else 31))
            elif c=='GameObject/SetRotationByTarget':
                rot=a['Offset'][:]
                if a['Target']=='ATK':rot[1]+=180
                ev.append(event(x,129,rot))
            elif c=='GameObject/SetScale':ev.append(event(x,128,[v*(.85 if key==904 else 1.) for v in a['Scale']]))
            elif c=='GameObject/Shake':ev.append(event(x,155,[a['StartRate']*2]))
        start,end=(30,168) if ogerpon else (49,141) if key==904 else (72,209)
        obj(220,0,start,end,ev)
    for s in sets:
        name=s['source_object']
        if key==904 and name.startswith('aura_'):
            group=220
        elif (key==893 and name=='hammer') or (key==836 and name.startswith('bullet')) or (key==878 and name in ('ball_ground','hibana')):
            group=240+len(objects)
            ev=[]
            for x in selected:
                if x['target']!=name:continue
                c=x['command']; a=x['args']
                if c=='GameObject/SetTranslation':
                    tr=next(t for t in s['track'] if t['from']==x['start'])
                    ev.append(event(x,125,tr['offset'],i0=tr['side_param'],i1=int(tr['node'].split()[1])))
                elif c=='GameObject/SetRotationByTarget':
                    v=a['Offset'][:]
                    if a['Target']=='ATK':v[1]+=180.
                    ev.append(event(x,129,v))
                elif c=='GameObject/SetRotationtoTarget':
                    ev.append(event(x,129,[a['OffsetRotateX'],a['OffsetRotateY']+(180. if a['Target']=='DEF' else 0.),0.]))
                elif c=='GameObject/SetRotation':
                    ev.append(event(x,129,a['Rotation'],mode=int(a['isRelative'])))
            obj(group,-1,s['start'],s['end'],ev)
        else: continue
        s['source_track']=s['track']
        s['track']=[dict(kind='group',ref=group,cmd='c100',conditions={},offset=[0,0,0],side_param=None,
                         node=None,raw=name,to=s['start'],**{'from':s['start']})]
        if key==904:
            s['track'].append(dict(s['track'][0],kind='offset',offset=[0,50,0]))
        s['rotate_deg']=[0.,0.,0.]
    if objects or key==902:
        data=dict(models=models,objects=objects)
        if ogerpon:data['retarget']='feeler_e_02 mapped to base 904 club. Extended charge precedes 27-tick later impact. Original elemental rim and particles.'
        (path/'props.json').write_text(json.dumps(data,indent=1))
