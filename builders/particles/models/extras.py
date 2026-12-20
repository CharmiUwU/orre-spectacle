"""Read approved ordinary shots, optional DMMD props, and locator-only objects."""
from pathlib import Path
import json
from asset import D, PLAN, gmm, sha

def valid_keys(src):
    out={f"move-{r['national']}" for r in PLAN[src]}
    if src=='scarlet':out.update(f'move-{n}' for n in (10905,20873,30873,40873,20904,30904,40904,50904))
    if src=='champions':out.add('move-20888')
    if src=='custom':out.update(('move-20911','move-30906'))
    return out

def import_props(models,keys,path):
    key=path.parent.name
    assert key in keys and not keys[key]['objects'],f'{path}: no unique ordinary key'
    raw=path.read_bytes()
    item=json.loads(raw)
    k=keys[key]
    k['props_sha256']=sha(raw)
    def payload(p):
        src=(path.parent/p).resolve()
        assert src.parent==path.parent.resolve(),p
        return src.read_bytes()
    base=19+len(models)
    for j,m in enumerate(item.get('models',[])):
        label=str(m['name'])
        gx,low=payload(m['gx']),payload(m['low'])
        label=f'{key}/{label}'
        dyn=(20*m['nv']+31)&~31
        assert m.get('dyn',dyn)==dyn
        c={attr:m[attr] for attr in ('nv','nb','nf','nsub')}
        c.update(label=label,low=low,gx=gx,flags=m.get('flags',0),dyn=dyn,
                 attach=m.get('attach',0xffffffff)&0xffffffff,
                 info=dict(name=m['name'],origin=key,source=k['source'],frames=m['nf'],verts=m['nv'],bones=m['nb'],
                           subs=m['nsub'],low=len(low),gx=len(gx),dyn=dyn,
                           sha256={m['low']:sha(low),m['gx']:sha(gx)}))
        models.append(c)
    def ev(e):
        vals=list(e.get('v',[]));assert len(vals)<=5
        c=e.get('c',e.get('command'))
        assert c in gmm.MODEL_CMDS,(key,c)
        a=e.get('a',e.get('from'))
        return dict(a=a,b=e.get('b',e.get('to',a)),c=c,size=e.get('size',0),ease=e.get('ease',0),
                    mode=e.get('mode',0),mask=e.get('mask',7),i0=e.get('i0',0),i1=e.get('i1',0),
                    v=vals+[0.]*(5-len(vals)))
    for item0 in item.get('objects',[]):
        mi=item0.get('mi',-1)
        assert -1<=mi<len(models)+19-base
        a=item0['a']; b=item0['b']
        e=sorted([ev(x) for x in item0.get('events',[])],key=lambda x:(x['a'],x['b']))
        o=dict(group=item0['group'],mi=base+mi if mi>=0 else -1,a=a,b=b,size=item0.get('size',0),
               speed=item0.get('speed',1.),mstart=item0.get('mstart',a),events=e)
        k['objects'].append(o)
    assert len(k['objects'])<=16,key

def fill_optional(models,keys):
    for src in ('scarlet','champions','custom','za','pbr'):
        for key in sorted(valid_keys(src),key=lambda n:int(n[5:])):
            if key not in keys:
                keys[key]=dict(source=src,script=None,sha256=None,objects=[],cameras=[],screen=[],
                    notes=['Empty DMMD slot allows a mesh scratch allocation for ordinary particle keys without shot records.'])
    for source in ('scarlet','other'):
        root=D.parent/source/'deliver/keys'
        for p in sorted(root.glob('move-*/props.json'),key=lambda p:int(p.parent.name[5:])):
            import_props(models,keys,p)
