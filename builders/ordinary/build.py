"""Select the 514 11g playback keys and build the MVFX table from local scripts."""
import sys
import json
import os
import runpy
import struct
import tempfile
from pathlib import Path

here=Path(__file__).resolve().parent
models=here.parent/'gmax-models'
sys.path[:0]=[str(here),str(here.parents[1]),str(here.parent/'sword-data'),str(here.parent/'motion'),str(models)]
from bseq import Bseq
from tools.common import require
import cues
import scarlet
from timing_sv import timeline

kinds={n:k for k,ids in json.loads((here/'kinds.json').read_text()).items() for n in ids}
plan=json.loads((here.parent/'motion/selectors.json').read_text())
multi={458,530,541,544,813,814,818,860,865,742}
suffix={905:'attack',20873:'fire',30873:'water',40873:'fighting',20904:'fire',30904:'water',40904:'grass',
        50904:'rock',851:'00',906:'1',907:'2',30906:'poke_only_2',888:'1',20888:'2',
        911:'poke_only_1',20911:'poke_only_2'}


def sword(ctx,n):
    key=n%10000
    name='ew%03d'%key+('_attack' if n+10000 in plan['sword'] else '')
    seq=Bseq((Path(ctx['sword'])/'bin/battle/waza/sequence'/(name+'.bseq')).read_bytes(),name)
    v0=next((i for i in (1,7,6,4,2) if any(r.opts[0]==i for r in seq.records)),1)
    allowed={0:(v0,),1:(1,),4:(63,),5:(64,),6:(66,),8:(100,102),12:(61,),23:(173,)}
    extra=n in plan['reserve']
    if extra:allowed={756:{6:(66,)},811:{0:(7,)}}.get(n,{})
    by={}
    for r in sorted(seq.records,key=lambda x:x.start):
        if all(not v or (i not in allowed and not extra) or v in allowed.get(i,()) for i,v in enumerate(r.opts)):
            by.setdefault(r.idx,[]).append(r)
    pair=lambda r:struct.unpack_from('<ii',r.params)
    def times(i,cond=lambda r:True):
        return [r.start for r in by.get(i,[]) if cond(r)]
    hits=(times(18,lambda r:pair(r)==(1,16)) or
          times(95,lambda r:b'hit' in r.params.split(b'\0')[0].split(b'/')[-1].lower()) or times(185) or times(183))
    status=kinds[key]=='status'
    hit=hits[0] if hits and not status and n<10000 else seq.frames-1
    react=hit if hits and not status and n<10000 and n not in plan['self'] else -1
    starts=times(10,lambda r:pair(r)[0]==0 and pair(r)[1]!=0)
    if extra:
        starts=times(23,lambda r:(row:=cues.row(r)) and row['who']==0) or starts
    default=0 if extra or (not status and key not in plan['self']) else -1
    visibility=[(r.start,*pair(r)) for r in by.get(14,[]) if all(v in (0,1) for v in pair(r))]
    return seq.frames,hit,starts[0] if starts else default,react,visibility


def usum(ctx,tmp):
    os.environ['ORRE_CARTRIDGE']=ctx['usum']
    os.environ['ORRE_SCRIPTS']=str(Path(ctx['launcher'])/'scripts/3ds2pkx')
    source=here.parent/'z-effects/extra'
    cwd=Path.cwd()
    os.chdir(tmp)
    try:
        runpy.run_path(str(source/'source.py'),run_name='__main__')
        import timing
        return {k-20000:timing.meta(i)[0] for k,i in timing.MAPPING.items()}
    finally:
        os.chdir(cwd)


def actions(m):
    hide=[]
    for h in m.get('hide',[]):
        if h['who'] in (0,1):
            hide.extend([(h['from'],h['who'],0),(h['to'],h['who'],1)])
    tm=m['target_motion']
    return m['frames'],m['hit'],m['user_motion']['frame'],tm['frame'] if tm['kind'] else -1,sorted(hide,key=lambda x:x[0])


def sv(fs,n):
    if n in (860,865):
        d=scarlet.track(fs,n,None)
        hit=min(e['start'] for e in d['events'] if e['kind']=='hit')
        if n==860:return 231,hit,0,hit,[]
        hides=[(t,0,v) for a,b in [(23,30),(90,96),(156,162),(257,276)] for t,v in [(a,0),(b,1)]]
        return 332,hit,20,hit,hides
    base=n%10000
    src='ew%04d'%base+('_'+suffix[n] if n in suffix else '')
    d=scarlet.read(fs,n,src)
    if n==40913:
        for g in d['groups']:
            if g['conditions'].get('TargetMulti')=='DEF02':
                g['selected']=scarlet.select({k:v for k,v in g['conditions'].items() if k!='TargetMulti'})
        for e in d['events']:e['selected']=d['groups'][e['group']]['selected']
    m=timeline(d,{'category':kinds[base]},n)
    if n in (888,20888,911,20911):
        m['frames']={888:180,20888:160,911:140,20911:140}[n]
    return actions(m)


def za(fs):
    path='ik_effect/data/battle/ew09/ew0920/ew0920.trtml'
    raw=fs.read(path)
    require(raw,'Missing Z-A attack script ew0920')
    d=scarlet.decode(920,'ew0920',raw)
    fire=next(c['start'] for c in d['events'] if c['command']=='Title/Bullet/Shoot')
    return 189,fire+24,10,fire+24,[]


def build(ctx,target):
    rows=[]
    hides=[]
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        runpy.run_path(str(models/'build.py'))['compile_tools'](ctx,Path(tmp))
        from trpfs import FS
        alola=usum(ctx,tmp)
        keys=sorted([*plan['sword'],*plan['scarlet'],*alola,888,911,920,20888,20911])
        keys.extend([*range(729,742),*sorted(plan['reserve']),40913])
        require(len(set(keys))==len(keys)==514 and {k%10000 for k in keys}==set(kinds),'Unexpected move inventory')
        data=FS(Path(ctx['za'])/'arc')
        try:stellar=za(data)
        finally:data.f.close()
        data=FS(Path(ctx['scarlet'])/'arc')
        try:
            for n in keys:
                if str(n) in plan['partner']:
                    m=plan['partner'][str(n)]
                    sid=7
                    vals=m['frames'],m['hit'],m['launch'],m['hit'],[]
                elif n==920:sid,vals=5,stellar
                elif n in alola:sid,vals=3,actions({**alola[n],'hide':[]})
                elif n in plan['sword'] or n in plan['reserve'] and n<829:sid,vals=1,sword(ctx,n)
                else:sid,vals=4,sv(data,n)
                frames,hit,start,react,vis=vals
                kind=0 if start<0 else {'physical':1,'special':2,'status':3}[kinds[n%10000]]
                flags=int(n!=30906 and (n in plan['spread'] or n==920 or (n in alola and alola[n]['spread'])))
                flags+=2*int(n in plan['self'] or n in (837,842,849,850,852,908,10905) or (n in alola and alola[n]['self']))
                flags+=4*int(n in multi)
                require(0<=hit<frames<4096 and -1<=start<frames,'Invalid move timing '+str(n))
                rows.append(struct.pack('>HH16shhhBBhBB',n,flags,f'move-{n}'.encode(),frames,hit,start,kind,
                                        sid,react,int(react>=0),0))
                for t,who,shown in vis:
                    hides.append(struct.pack('>HhBBH',n,t,who,shown,0))
        finally:data.f.close()
    require(len(hides)==609,'Wrong update or missing visibility events')
    target.mkdir(parents=True,exist_ok=True)
    blob=struct.pack('>4sIII',b'MVFX',2,len(rows),0)+b''.join(rows)+struct.pack('>I',len(hides))+b''.join(hides)
    (target/'moves-table-13.bin').write_bytes(blob)
    print('Compiled',len(rows),'keys and',len(hides),'visibility events')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'ordinary')
