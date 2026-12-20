"""Rebuild the ordinary Sword effects, including both phases of charging moves."""
import os
import sys
import json
import collections
from pathlib import Path
here=Path(__file__).resolve().parent
builders=here.parents[1]
root=Path(os.environ['ORRE_RUN'])
out=root/'ordinary/sword'
work=out/'work'
rom=Path(os.environ['ORRE_SWORD'])/'bin'
seq=out/'sequence'
os.environ.update(ORRE_FX=str(out),ORRE_SEQ=str(seq),ORRE_MODELS=str(builders/'gmax-models'))
sys.path[:0]=[str(here),str(here.parent/'max'),str(builders/'gmax-models'),str(builders/'sword-data'),str(builders.parent)]
from tools.common import require,write_json
import bake,rec,textures,vfxb,tuning,placements,show,commands,scene,gfpak
from bseq import Bseq


def read_script(n,keys):
    name=f'ew{n%10000:03d}'+('_attack' if n+10000 in keys else '')
    path=rom/'battle/waza/sequence'/(name+'.bseq')
    data=Bseq(path.read_bytes(),path.name)
    with (seq/'scripts'/(name+'.txt')).open('w') as stream:show.show(data,stream)
    particles=[]
    for r in data.records:
        if r.idx!=95:continue
        pack=Path(placements.cstr(r.params[:256])).stem
        require(pack and '..' not in pack,'Invalid effect path')
        particles.append(dict(pack=pack,group=r.group,conditions=commands.cond(r),frames=[r.start,r.end]))
    return dict(script=name,particles=particles)


def unpack(packs):
    out=work/'vfxb'
    out.mkdir(exist_ok=True,parents=True)
    index=collections.defaultdict(list)
    for i,pk in enumerate(sorted(packs)):
        file=out/(pk+'.vfxb')
        if not file.exists():
            src=rom/'archive/battle/effect'/(pk+'.gfpak')
            p=gfpak.GFPak(str(src))
            entries=[d for j in range(len(p.hashes)) if (d:=p.read_index(j))[:4]==b'VFXB']
            require(len(entries)==1,f'Expected one VFXB in {pk}')
            file.write_bytes(entries[0])
        data=file.read_bytes()
        for c in vfxb.top_sections(data)[1]:
            if c.magic!='GRTF':continue
            for t in c.children():
                if t.magic=='GTNT':
                    for tid,name in vfxb.gtnt(t).items():index['%x'%tid].append([pk,name])
        if i%100==0:print('Sword archive',i+1,'of',len(packs),flush=True)
    for k,v in json.loads((root/'effects/work/texindex.json').read_text()).items():index.setdefault(k,v)
    write_json(work/'texindex.json',index)


def main():
    plan=json.loads((builders/'motion/selectors.json').read_text())
    keys=sorted(plan['sword'])+[n for n in plan['reserve'] if n<829]
    require(len(set(keys))==352,'Missing Sword script selectors')
    (seq/'scripts').mkdir(exist_ok=True,parents=True)
    (out/'keys').mkdir(exist_ok=True)
    selections={n:read_script(n,keys) for n in keys}
    unpack({r['pack'] for s in selections.values() for r in s['particles']})
    all_rows={}
    for n,entry in selections.items():
        key=f'move-{n}'
        pl=placements.make(entry)
        all_rows[key]=pl
        file=out/'keys'/(key+'.bin')
        if not file.exists():
            temp=work/(key+'.tmp')
            rec.TRIMMED.clear()
            bake.edits.clear()
            bake.bake(sorted(set(r['pack'] for r in pl['sets'])),str(temp),log=lambda *args:None)
            if key in tuning.KEYS:tuning.stage(key,temp,bake.edits)
            temp.replace(file)
        if len(textures._cache)>160:textures._cache.clear()
        print('Sword key',key,flush=True)
    write_json(out/'placements.json',all_rows)


if __name__=='__main__':main()
