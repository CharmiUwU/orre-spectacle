"""Resolve c148 names, convert authored geometry and sample named attachment tracks once."""
from pathlib import Path
import functools, struct, sys
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parent))
from asset import D, ENTRIES, M, G, ROM, gmm, records, attached, model_name, sha
from gmodel import convert_model

def resolve_motion(obj,rows):
    m=obj['motion']
    if not m or (ROM/'anm'/(m+'.gfbanm')).exists():return m,None
    for r in rows:
        if r['g']!=obj['group'] or r['c']!=148 or not obj['a']<=r['a']<=obj['b']: continue
        p=ROM/'anm'/Path(M.text(r)).name
        cfg=p.stem
        if (cfg+'.gfbanm').encode() in p.read_bytes() and (ROM/'anm'/(cfg+'.gfbanm')).exists():
            return cfg, {'requested':m,'config':p.name,'sha256':sha(p.read_bytes()),'resolved':cfg}
    raise ValueError(('Missing named motion',m))
def raw_model(name,motion,nodes):
    c=convert_model(name,motion,nodes)
    c['info']['sha256']={str(Path(p).relative_to(ROM)):sha(Path(p).read_bytes()) for p in c['info'].pop('files')}

    return c
def adapt_tint(screen,notes):
    """Map opacity-weighted c28 ramps to XD's RGB multipliers before interpolating.

    The old renderer never reads W. An unweighted zero-black endpoint therefore
    renders the user's entire body black on the first tick of a brightening
    shot. Preserve the original raw values for review. Color-only tracks with
    both weights zero are authored as direct multipliers.
    """
    first={}
    for e in screen:
        if e['c'] not in (28,29):continue
        group=(e['i0'],e['size'],e['a'],e['b'])
        if e['c']==29:
            first[group]=e
            continue
        a=first[group]
        if max(a['v'][3],e['v'][3])<=0:continue
        for record in (a,e):
            r,g,b,w=record['v'][:4]
            if max(r,g,b)==0. and 0<=w<1.:
                new=[1.-w]*3
            elif r==g==b and r>=.5 and r<=1. and w>0.:
                # A bright layer must change a channel even when the raw
                # endpoint is exactly white. Gentle gain preserves detail.
                new=[r*(1.+.55*min(w,2.))]*3
            else:
                continue
            record['source_v']=list(record['v'])
            record['v'][:3]=new
            notes.append(f'c28 subject {e["i0"]} {e["a"]}-{e["b"]}, adapted neutral tint endpoint with W={w:.2f}')

def adapt_exposure(key,screen,notes):
    """Keep the fade's hue, entrance, crest and exit. Leave the subject legible.
    A long white hold begins its release after two ticks. Room swaps need
    stronger masking on both edges than a brief on-hit flash.
    """
    crest=None
    for e in screen:
        if e['c']==333 and max(e['v'][:3])<=.11 and key!='move-720':
            limit=.68 if key in ('move-620','move-613','move-714') else .8
            if e['v'][3]>limit:
                e['source_v']=list(e['v'])
                e['v'][3]=limit
                notes.append(f'c333 dark plate at {e["a"]} retains field at opacity {limit:.2f}')
        if key=='move-720' and e['c']==333 and e['a']==104:
            e['source_v']=list(e['v'])
            e['v'][3]=.72
            notes.append('Reduced dimming from .95 to .72 on the airborne shot.')
        if e['c']==197:
            crest=None
            if max(e['v'][:3])<.4 and e['v'][3]>.85:
                e['source_v']=list(e['v'])
                e['v'][3]=.88
                crest=e
                notes.append(f'c197 at {e["a"]}, retained a trace of the stage under the black cover')
            if min(e['v'][:3])>.65 and e['v'][3]>.85:
                e['source_v']=list(e['v'])
                e['v'][3]=.90 if key=='move-816' else .46 if e['b']-e['a']<=3 else .72
                crest=e
                notes.append(f'c197 at {e["a"]}, softened white overlay to opacity {e["v"][3]:.2f}')
        elif e['c']==196 and crest is not None:
            # Jungle Healing changes its room at frame 224. Preserve that cover.
            start=max(crest['b']+2,224) if key=='move-816' and e['a']>200 else crest['b']+2
            if e['a']>start:
                e['source_a']=e['a']
                e['a']=start
                notes.append(f'c196 release begins at {start}, reaches clear at its original {e["b"]}')
            crest=None
    screen.sort(key=lambda x:(x['a'],x['b'],x['c']!=29))

def preprocess(k):
    # gmm's parser reads records by name. Preselect ordinary branching and adapt three commands
    # which the Max-move reader never needed. Use a private, non-file cache key.
    frames,choice,rows=records(k)
    stamp='ordinary@'+k['script']
    refs=[r for r in rows if r['c']==120]
    notes=[]
    for ref in refs:
        g=ref['g']
        if ref['a']==ref['b']:
            ends=[r['b'] for r in rows if r['g']==g and r['c'] in gmm.MODEL_CMDS]
            if max(ends,default=0)>ref['b']:
                ref['b']=max(ends)
                notes.append(f'c120 group {g} zero-length load extended through authored transform at {ref["b"]}')
        for r in rows:
            if r['g']==g and r['c']==123 and ref['a']<=r['a']<=ref['b']:
                ref['b']=r['a']
                notes.append(f'c123 group {g} release at {ref["b"]}')
    out=[]
    for r in rows:
        cmd=r['c']
        d=dict(r,cond={a:b for a,b in r['cond'].items() if a in ('side','target_size')})
        if cmd==126:
            who=M.u(r,0)
            # c126 uses a ground position plus xyz, c125 also takes a body point (0 means feet).
            xyz=[M.f(r,i) for i in (1,2,3)]
            raw=struct.pack('<II3f10I',0 if who==0 else 1,0,*xyz,100,1,1,1,1,0,M.u(r,6),1,1,1)
            d.update(c=125,raw=raw)
            notes.append(f'c126 ground {who} mapped to c125 on group {r["g"]} at {r["a"]}')
        elif cmd==130:
            # c130 carries a point to look at, plus a yaw bias. Align in target space.
            yaw=M.f(r,2)+(0 if M.u(r,0)==1 else 180.0)
            d.update(c=129,raw=struct.pack('<3fII',0.,yaw,0.,1,M.u(r,4)))
            notes.append(f'c130 group {r["g"]} approximated with facing yaw {yaw:g}')
        elif cmd==135:
            # The roller attaches to the shared locator. Reuse its authored c125 track.
            parent=M.u(r,0)
            ref=next(t for t in refs if t['g']==r['g'])
            for p in rows:
                if p['g']==parent and p['c']==125 and ref['a']<=p['a']<=ref['b']:
                    out.append(dict(p,g=r['g'],cond={}))
            notes.append(f'c135 group {r["g"]} copied locator {parent} tracking')
            continue
        out.append(d)
    M._cache[stamp]=(frames,out)
    objects,skipped=gmm.key_objects(k['key'],stamp)
    assert not skipped and len(objects)==len(refs)
    for o in objects:
        o['motion'],alias=resolve_motion(o,rows)
        if alias:o['alias']=alias
        o['nodes']=attached(rows,o['group'])
    screen=gmm.key_screen(k['key'],stamp)
    adapt_tint(screen,notes)
    adapt_exposure(k['key'],screen,notes)
    # Preserve camera-space silhouettes against XD's larger body reference.
    for o in objects:
        name=o['model']
        for e in o['events']:
            v=e['v']; tag=(name,e['c'])
            if tag==('fxm_ew587_lock_y',124):
                e['source_v']=v.copy();v[1]=335.
            if tag==('fxm_ew587_lock_y',128) and v[0]>1:
                e['source_v']=v.copy();v[:3]=[2.25]*3
            if tag==('ew616_floor',128):
                e['source_v']=v.copy();v[:3]=[1.42]*3
            if tag==('ew508_gear',128):
                e['source_v']=v.copy();v[:3]=[.53]*3
            if tag==('ew508_gear',125) and e['a']==15:
                e['source_v']=v.copy();v[1]=-6.;v[2]=-104.
            if name in ('ew674_gearA','ew674_gearB'):
                if e['c']==128:
                    e['source_v']=v.copy();v[:3]=[.32]*3
                if e['c']==125:
                    e['source_v']=v.copy();v[:3]=[v[0]*.72,v[1]+36,v[2]*.4]
            if tag==('ew447_df_grass01',125):
                e['source_v']=v.copy();v[2]=42.
            if tag==('ew447_df_grass01',128) and v[0]>.02:
                e['source_v']=v.copy();v[:3]=[q*1.32 for q in v[:3]]
            if 'source_v' in e:
                notes.append(f'c{e["c"]} on {name} fitted to XD actor proportions and field')
    if k['key']=='move-720':
        # At the c47 shot the scripted c124 track switches from user-relative
        # to an absolute world-space path. Mode 2 is measured in field units.
        for o in objects:
            for e in o['events']:
                if e['c']==124:
                    e['mode']=2
                if e['c']==155:
                    e['source_v']=list(e['v'])
                    e['v'][:3]=[6.,4.,.7]
        notes.append('c124 absolute field path follows the c47 cut at 104. Reduced c155 oscillation to keep the ball in the tight shot.')
    return frames,choice,rows,objects,notes,screen
