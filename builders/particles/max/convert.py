"""Regenerate the Max effects library from the local Sword archive and sequences."""
import json
import os
from pathlib import Path
import runpy
import sys

here=Path(__file__).resolve().parent
base=here.parents[1]
root=Path(os.environ['ORRE_RUN'])
fx=root/'effects'
seq=root/'sequence'
rom=Path(os.environ['ORRE_SWORD'])/'bin'
os.environ.update(ORRE_FX=str(fx),ORRE_SEQ=str(seq),ORRE_MODELS=str(base/'gmax-models'))
sys.path[:0]=[str(here),str(base/'sword-data'),str(base/'gmax-models'),str(base.parent)]
from tools.common import require,write_json
import show,commands,scene,placement,bake,dmxpack,vfxb,gfpak
from bseq import Bseq


def sequence(name):
    file=rom/'battle/waza/sequence'/(name+'.bseq')
    script=Bseq(file.read_bytes(),file.name)
    with (seq/'scripts'/(name+'.txt')).open('w') as stream:show.show(script,stream)
    shots=[]
    for r in script.records:
        if r.idx!=95:continue
        path=r.params[:256].split(b'\0',1)[0].decode('latin1')
        pack=Path(path).stem
        require(pack and '/' not in pack and '..' not in pack,'Invalid effect name')
        mods=[dict(cmd='c%d'%q.idx,name=show.NAMES.get(q.idx,''),params=show.fmt(q.params),
                   frames=[q.start,q.end]) for q in script.records
              if q.group==r.group and q.start==r.start and q.idx in commands.EFFECT_CMDS]
        shots.append(dict(frames=[r.start,r.end],group=r.group,conditions=commands.cond(r),path=path,
                          tail_params=show.fmt(r.params[256:]),same_group_commands=mods,pack=pack))
    return dict(script=name,particles=shots)


def archive(packs):
    folder=fx/'work/vfxb'
    folder.mkdir(exist_ok=True,parents=True)
    index={}
    source=rom/'archive'
    files=sorted((source/'battle/effect').glob('*.gfpak'))+[source/'g_effect/g_effect.gfpak']
    for file in files:
        pack=gfpak.GFPak(str(file))
        for i in range(len(pack.hashes)):
            data=pack.read_index(i)
            if data[:4]!=b'VFXB':continue
            name=file.stem+(f'#{i}' if len(pack.hashes)>1 else '')
            if name in packs:(folder/(name+'.vfxb')).write_bytes(data)
            for tid,tag in vfxb.load(data)['textures'].items():
                index.setdefault('%x'%tid,[]).append([name,tag])
    require(all((folder/(key+'.vfxb')).exists() for key in packs),'Missing effect archive')
    write_json(fx/'work/texindex.json',index)
    print('Sword texture identifiers',len(index),flush=True)


def main():
    sources=runpy.run_path(str(base/'max-audio/build.py'))['sets']()
    (seq/'scripts').mkdir(exist_ok=True,parents=True)
    keys={st['key']:sequence(st['script']) for st in sources if (rom/'battle/waza/sequence'/(st['script']+'.bseq')).exists()}
    require(len(keys)==113,'Expected 113 Sword playback keys')
    write_json(seq/'EFFECTS.json',dict(keys=keys))
    packs={s['pack'] for entry in keys.values() for s in entry['particles']}
    if not (fx/'work/texindex.json').exists():archive(packs)
    bake.THIN_CACHE.update(json.loads((here/'limits.json').read_text()))
    target=fx/'deliver'
    (target/'keys').mkdir(exist_ok=True,parents=True)
    groups={1:{},3:{},4:{}}
    built=set()
    for name,rec in keys.items():
        script=rec['script']
        stops=scene.stops(script)
        placements=[placement.placement(pr,stops,script) for pr in rec['particles']]
        group=3 if name.startswith('max-') else 4 if name.startswith('gmax-') else 1
        groups[group][name]=dict(script=script,frame_rate=60,sets=placements)
        if script in built:continue
        built.add(script)
        out=target/'keys'/(name+'.bin')
        if not out.exists():
            bake.bake(sorted({s['pack'] for s in placements}),str(out),log=lambda *args:None)
        print('Sword effect',name,flush=True)
    for group,row in groups.items():write_json(target/f'placements-{group}.json',dict(keys=row))
    dmxpack.main(str(root/'max-base.bin'))


if __name__=='__main__':main()
