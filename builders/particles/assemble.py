"""Link locally built moves, model references and camera branches."""
import json, os,sys,struct
from pathlib import Path
from types import SimpleNamespace
here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here/'models')]
import pack, cameras, direct
import dmmd,extras,asset,conversion,gmodel
base=Path(os.environ['ORRE_RUN'])
root=base/'ordinary'

def read(f):
    return json.loads(f.read_text())

def sword_scene(n,key,script,pl,models):
    branch={756:{'c6':66},811:{'c0':7}}.get(n,{})
    def active(r):
        return all(branch.get(k)==v for k,v in r['conditions'].items())
    pl['sets']=[r for r in pl['sets'] if active(r)]
    for r in pl['sets']:
        r['conditions']={}
        for field in ('track','scale'):
            r[field]=[x for x in r[field] if active(x)]
            for x in r[field]:x['conditions']={}
    def records(_):
        frames,cmds=asset.M.load(script)
        return frames,branch,[dict(r,cond={})for r in cmds if all(branch.get(c)==v for c,v in r['cond'].items())]
    conversion.records=records
    dmmd.ENTRIES=[dict(key=key,script=script)]
    dmmd.raw_model=gmodel.convert_model
    props,scenes,addresses,_=dmmd.sword()
    assert not addresses
    scene=scenes[key]
    for obj in scene['objects']:
        if obj['mi']>=0:obj['mi']+=103+len(models)-19
    models.extend(props)
    return scene

def reserve_scene(n,path,models):
    rec=dict(source='scarlet',cameras=[],objects=[],screen=[])
    for e in read(path/'shots.json')['screen']:
        rec['screen'].append(dict(a=e['from'],b=e['to'],c=e['command'],**{k:e[k] for k in ('size','ease','mode','mask','i0','i1','v')}))
    if (path/'props.json').exists():
        extras.import_props(models,{str(n):rec},path/'props.json')
        for obj in rec['objects']:
            if obj['mi']>=0:obj['mi']+=103-19
    return rec

def link():
    selection=read(here.parent/'motion/selectors.json')
    sword=read(root/'sword/placements.json')
    original=read(here/'original2/direction.json')
    reserve=set(selection['reserve'])
    dirs={int(p.name[5:]):p for src in ['scarlet','other','original2'] for p in (root/src/'deliver/keys').glob('move-*')}
    numbers=sorted(({int(k[5:])for k in sword}|set(dirs))-reserve-set(range(729,742)))
    assert len(numbers)==431
    numbers.extend([*range(729,742),*sorted(reserve),40913])
    models=[];scenes={};moves=[]
    for n in numbers:
        key=f'move-{n}'
        if key in sword:
            script=f'ew{n%10000:03d}'+('_attack' if f'move-{n+10000}' in sword else '')
            blob=root/'sword/keys'/(key+'.bin')
            pl=sword[key]
            pack.initial_c0[key]=asset.select(asset.M.load(script)[1])['c0'] or 1
            if n in reserve:scenes[key]=sword_scene(n,key,script,pl,models)
            cams=cameras.move_cams(key,script)
        else:
            rows=None
            if n in reserve or n==40913:
                parent=root/'reserve/deliver'/str(n%10000)
                folder=parent/'ally' if n==40913 else parent
                blob=parent/'ptcl.bin'
                pl=read(folder/'placements.json')
                for s in pl['sets']:s['conditions']['target_size']=0
                scenes[key]=reserve_scene(n%10000,parent,models)
            else:
                folder=dirs[n]
                pl=read(folder/'placements.json')
                blob=folder/'ptcl.bin'
                if folder.parents[2].name=='scarlet':folder=root/'scarletseq/deliver/keys'/key
                if 729<=n<=741:
                    p=original[str(n)]
                    rows=direct.cameras(n,p)
                    scenes[key]=dict(objects=[],screen=direct.light(n,p),cameras=[])
            if (folder/'camrows.bin').is_file():rows=(folder/'camrows.bin').read_bytes()
            cams=[(key+'@all',rows,len(rows)//32,0)] if rows else []
        moves.append((n,dict(key=key),SimpleNamespace(blob=blob,cams=cams,place={key:pl})))
    old=(root/'models/deliver/dmmd.bin').read_bytes()
    assert len(models)==5 and len(scenes)==40
    # These five props were serialized as independent sections with 32-byte alignment.
    for model in models:model['low']+=bytes(-len(model['low'])%32)
    # The standalone whistle follows five branch records, with an extra half block.
    next(m for m in models if m['label']=='ew811_whistle')['low']+=bytes(16)
    sec=dmmd.write_draft(old,models,scenes)
    (base/'merged.dmmd').write_bytes(sec)
    # Preserve the original two publication passes so all offsets and hashes match 11g.
    prefix=pack.model_input(base/'max-8.bin',root/'models/deliver/dmmd.bin',base/'prefix.bin')
    pack.assemble(prefix,moves[:431],base/'standard.bin')
    inp=pack.model_input(base/'standard.bin',base/'merged.dmmd',base/'extended.bin')
    pack.assemble(inp,moves[431:],base/'moves-ptcl-13.bin')

if __name__=='__main__':link()
