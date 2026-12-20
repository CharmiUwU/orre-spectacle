"""Build cut, launch and targeting ranges from game scripts. No scene logs required."""
from pathlib import Path
import json
import runpy
import sys
import tempfile

here=Path(__file__).resolve().parent
models=here.parent/'gmax-models'
sys.path[:0]=[str(here),str(here.parent/'sword-data'),str(models),str(here.parents[1])]
from tools.common import require
from bseq import Bseq
import cues
import scarlet
import partner


def sword(path,key,attacks):
    name='ew%03d'%(key%10000)+('_attack' if key in attacks else '')
    seq=Bseq((path/(name+'.bseq')).read_bytes(),name)
    v0=next((i for i in (1,7,6,4,2) if any(r.opts[0]==i for r in seq.records)),1)
    allowed={0:(v0,),1:(1,),4:(63,),5:(64,),6:(66,),8:(100,102),12:(61,),23:(173,)}
    def selected(r):
        return all(not v or i not in allowed or v in allowed[i] for i,v in enumerate(r.opts))
    steps=[q for r in sorted(seq.records,key=lambda r:r.start) if selected(r) and (q:=cues.row(r))]
    contacts=[q['start'] for q in steps if q['command']==18 and q['who']==1]
    start=[q['start'] for q in steps if q['command']==23 and not q['who']]
    if not start:start=[q['start'] for q in steps if q['command']==18 and not q['who']]
    return name,steps,[t for t in start if t<seq.frames],min(contacts,default=seq.frames-1)


def build(ctx,dest):
    plan=json.loads((here/'selectors.json').read_text())
    keys=plan['sword']+plan['scarlet']
    require(len(keys)==len(set(keys))==426,'Invalid actor track selection')
    scripts=Path(ctx['sword'])/'bin/battle/waza/sequence'
    rows=[]
    markers={}
    index=[]
    def add(n,source,steps,start):
        pos=len(rows)
        index.append('    {'+','.join(str(k) for k in
            [n,pos,len(steps),start[0] if start else -1,*[int(n in plan[f]) for f in ('status','self','spread','all')]])+'},')
        if not steps and n==880:markers[pos]=source
        for q in steps:
            vals=[q[x] for x in ('start','end','command','who','ref','node','relative','ease')]
            require(all(0<=v<=65535 for v in vals[:2]) and all(0<=v<=255 for v in vals[2:]),f'Invalid actor cue {n}')
            rows.append(('    /* '+markers.pop(len(rows))+' */\n' if len(rows) in markers else '')+('    /* '+source+' */\n' if len(rows)==pos else '')+
                        '    {'+','.join(map(str,vals))+',{'+','.join(map(cues.f,q['xyz']))+'}},')
    attacks={n-10000 for n in plan['sword'] if n>10000}
    for n in sorted(plan['sword']):
        name,steps,start,hit=sword(scripts,n,attacks)
        add(n,name,steps,[t for t in start if n in plan['status'] or n>=10000 or t<=hit])
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        runpy.run_path(str(models/'build.py'))['compile_tools'](ctx,Path(tmp))
        from trpfs import FS
        fs=FS(Path(ctx['scarlet'])/'arc')
        suffix={905:'attack',20873:'fire',30873:'water',40873:'fighting',20904:'fire',30904:'water',
                40904:'grass',50904:'rock',851:'00',906:'1',907:'2',30906:'poke_only_2'}
        try:
            for n in plan['scarlet']:
                stem='ew%04d'%(n%10000)+('_'+suffix[n] if n in suffix else '')
                steps=cues.scarlet(scarlet.track(fs,n,stem))
                add(n,'Scarlet '+str(n),steps,[q['start'] for q in steps if q['command']==23 and q['who']==0])
            for key,scene in plan['partner'].items():
                n=int(key)
                add(n,'Partner '+key,partner.tracks(n,scene),[scene['launch']])
            for n in sorted(plan['reserve']):
                if n<829:
                    src=Bseq((scripts/f'ew{n}.bseq').read_bytes())
                    opts={756:{6:66},811:{0:7}}.get(n,{})
                    chosen=[r for r in src.records if all(not v or opts.get(i)==v for i,v in enumerate(r.opts))]
                    steps=[c for r in sorted(chosen,key=lambda r:r.start) if (c:=cues.row(r))]
                    start=[q['start'] for q in steps if q['command']==23 and q['who']==0]
                    if not start:
                        start=[r.start for r in chosen if r.idx==10 and r.params[:4]==bytes(4) and r.params[4:8]!=bytes(4)]
                    add(n,'Sword '+str(n),steps,start or [0])
                else:
                    d=scarlet.read(fs,n,f'ew{n:04d}')
                    q=scarlet.active(d)
                    action=next((c['start'] for c in q if c['target']=='ATK' and
                                (c['command']=='GameObject/SetTranslation' or c['command'].startswith('Animation/'))),0)
                    emit=next((c['start'] for c in q if c['command']=='Particle/Emit'),0)
                    attack=next((c['start'] for c in q if c['command']=='Title/Battle/AttackMotion' and
                                 scarlet.who(c['target'])==0),min(action,emit))
                    add(n,'Scarlet '+str(n),cues.scarlet(scarlet.convert(n,d)),[attack])
            branch=scarlet.read(fs,913,'ew0913')
            for group in branch['groups']:
                if group['conditions'].get('TargetMulti')=='DEF02':
                    group['selected']=scarlet.select({k:v for k,v in group['conditions'].items() if k!='TargetMulti'})
            for ev in branch['events']:ev['selected']=branch['groups'][ev['group']]['selected']
            steps=cues.scarlet(scarlet.convert(913,branch))
            require(len(steps)==2,'Unknown Dragon Cheer timeline')
            add(40913,'Dragon Cheer with an active ally',steps,[steps[0]['start']])
        finally:
            fs.f.close()
    index.sort(key=lambda r:int(r.split('{')[1].split(',')[0]))
    require(len(index)==466 and len(rows)==3120,'Unexpected motion track count')
    dest.mkdir(parents=True,exist_ok=True)
    (dest/'motion_tracks.inc').write_text(
        '/* Generated from the supplied battle scripts by motion/tools/tracks.py */\nstatic const MvCue mvcues[]={\n'
        +'\n'.join(rows)+'\n};\nstatic const MvRange mvranges[]={\n'+'\n'.join(index)+'\n};\n')
    print(f'Built {len(index)} actor tracks and {len(rows)} cues')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'motion')
