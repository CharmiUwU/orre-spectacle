"""Create independent Pokédex folders for the original launcher."""
from pathlib import Path
import json
import os
import sys
import hashlib
import subprocess
import tempfile

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.common import require, PINS, sha, verify, seal


def reveal(ctx,models,dest):
    import struct
    tools=Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.insert(0,str(tools))
    os.environ['GAMECUBE_ADDON']=str(Path(ctx['work'])/'pbr-tools/addon')
    sys.modules.pop('sitecustomize',None)
    import make_models
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(json.loads((tools/'downloads.json').read_text()),
                                                    str(Path(ctx['work'])/'pbr-tools')))
    import rom3ds,convert
    with rom3ds.Rom3DS(ctx['usum']) as rom:
        data=rom.read_pokemon_slot(658,2)
    select=convert._select_battle_motions
    def extended(raw):
        parsed,actions,used=select(raw)
        require(actions[14]==(4,None) and used==[0,12,8,16,17] and parsed[7]['frames']==90 and
                not parsed[7]['loop'],'Unexpected Battle Bond reveal')
        actions[14]=(4,[7])
        return parsed,actions,used+[7]
    def metadata(blob):
        a,b,count=struct.unpack_from('>3I',blob)
        require(count==17,'Unexpected number of action slots')
        pos=64+((a+31)&~31)+((b+31)&~31)
        return [blob[pos+i*208:pos+(i+1)*208] for i in range(count)]
    try:
        convert._select_battle_motions=extended
        fresh=convert.convert_pair(data,'658_ash-greninja','658_ash-greninja_rare',
                                   log=lambda *a:None,portraits={},bake=False)
    finally:
        convert._select_battle_motions=select
    for name,blob in zip(('model.pkx','model-shiny.pkx'),fresh,strict=True):
        old=metadata((models/'658/forms/ash-greninja'/name).read_bytes())
        new=metadata(blob)
        require([i for i in range(17) if old[i]!=new[i]]==[14] and struct.unpack_from('>II',new[14],140)==(0,5),
                'Changed an unrelated action slot')
        (dest/name).write_bytes(blob)


def selected(ctx,wanted):
    numbers=json.loads((here/'numbers.json').read_text())
    ids=sorted({n for group in wanted for n in numbers[group]})
    tag=hashlib.sha256(json.dumps([ids,PINS['launcher'],sha(here/'numbers.json')]).encode()).hexdigest()
    work=Path(ctx['work'])
    cache=work/'stock-library'/sha(ctx['usum'])/tag
    if cache.is_dir():
        verify(cache)
        return cache
    cache.parent.mkdir(parents=True,exist_ok=True)
    scripts=Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.insert(0,str(scripts))
    import make_models
    tools=work/'pbr-tools'
    tools.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON',None)
    addon=make_models.addon(json.loads((scripts/'downloads.json').read_text()),str(tools))
    env=dict(os.environ,GAMECUBE_ADDON=str(addon),USUM2PKX_JOBS='2')
    with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
        models=Path(tmp)/'models'
        whole=','.join(str(n) for n in ids if n in (6,282,383) or 387<=n<494)
        subprocess.run([sys.executable,'-s','-E','-B',scripts/'make_pack.py','--by-number','--whole='+whole,
                        ctx['usum'],models,'Ultra Sun / Ultra Moon',*map(str,ids)],check=True,env=env)
        for n in ids:
            require((models/str(n)/'forms/forms.json').is_file(),f'Incomplete model conversion for {n}')
        seal(models)
        models.rename(cache)
    return cache


def build(ctx):
    models=Path(ctx['mods'])/'usum-models/models'
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        scratch=Path(tmp)
        wanted=[k.removeprefix('stock-') for k in ctx['packs'] if k in {'stock-ash','stock-mega','stock-special','stock-regional'}]
        if not models.exists():
            models=selected(ctx,wanted)
        else:
            verify(models)
        if 'ash' in wanted:
            reveal(ctx,models,scratch)
        subprocess.run(['node',here/'pokemon.cjs',ctx['launcher'],models,scratch,ctx['stock'],*wanted],check=True)
        subprocess.run(['node',here.parents[1]/'tests/check_pokemon.cjs',ctx['launcher'],ctx['colo'],ctx['stock']],check=True)


if __name__=='__main__':
    build(json.loads(Path(sys.argv[1]).read_text()))
