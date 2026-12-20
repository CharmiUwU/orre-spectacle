"""Convert all 34 Gigantamax and Eternamax models from an extracted Sword update."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parents[1])]
from tools.common import require, source, sha, seal, verify, copy_dir


def compile_tools(ctx,local):
    work=Path(ctx['work'])
    ooz=source('ooz',work,ctx.get('ooz'))
    sse=source('sse2neon',work,ctx.get('sse2neon'))
    bc=source('bcdec',work,ctx.get('bcdec'))
    # Compile the upstream decoder on arm64 with the local CLI entry point.
    body=(ooz/'kraken.cpp').read_text().splitlines(keepends=True)
    require('int main(' in body[4319],'Unexpected ooz revision')
    (local/'decoder.cpp').write_text(''.join(body[:4286])+(here/'decoder.cpp').read_text())
    for name in ('lzna.cpp','bitknit.cpp'):
        shutil.copyfile(ooz/name,local/name)
    shutil.copyfile(here/'stdafx.h',local/'stdafx.h')
    subprocess.run(['clang++','-std=c++17','-O3','-Wno-everything','-I',sse,
                    'decoder.cpp','lzna.cpp','bitknit.cpp','-o','ooz_dec'],cwd=local,check=True)
    for tool,name in [('skinbake','SKIN_EXE'),('texdec','TEXDEC')]:
        subprocess.run(['clang','-std=c11','-O3','-I',bc,here/(tool+'.c'),'-o',local/tool],check=True)
        os.environ[name]=str(local/tool)
    os.environ['OOZ_DEC']=str(local/'ooz_dec')


def setup(ctx,local):
    os.environ['SKIN_SIZE']='auto'
    os.environ['SWORD_BIN']=str(Path(ctx['sword'])/'bin')
    sys.path.insert(1,str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    sys.modules.pop('sitecustomize',None)
    require(os.environ.get('GAMECUBE_ADDON'),'Missing prepared GameCube tools')
    import final4_build,fixes4,gmaxfix,skinbake
    final4_build._sword_hidden()
    fixes4.install()
    fixes4.install_sword()
    gmaxfix.install()
    skinbake.install(log=lambda *a:None)


def convert(mid,pak,dest):
    import sword,run_sword,switch2pkx
    model=sword.load(str(pak),mid)
    model['materials']=run_sword.materials(model)
    rare=sword.load(str(pak),mid,shiny=True)
    shiny={n:dict(rare['texture_data'].get(n+'_rare') or rare['texture_data'].get(n) or
                  model['texture_data'][n],name=n+'_rare') for n in model['texture_data']}
    switch2pkx.convert_pair(model,shiny,mid[:24],str(dest),256,log=lambda *a:None)
    for suffix in ('','-shiny'):
        for feat,ext in [('model','pkx'),('body','png'),('face','png')]:
            require((dest/(feat+suffix+'.'+ext)).is_file(),'Missing '+feat+' for '+mid)


def build(ctx,dest):
    from tools.common import files, PINS
    import hashlib
    work=Path(ctx['work'])
    # Resolve the shared download once before starting conversion processes.
    scripts=Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.insert(1,str(scripts))
    sys.modules.pop('sitecustomize',None)
    import make_models
    work=Path(ctx['work'])/'pbr-tools'
    work.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON',None)
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(json.loads((scripts/'downloads.json').read_text()),str(work)))
    targets=json.loads((here/'targets.json').read_text())
    require(len(targets)==34,'Incomplete form registry')
    key=hashlib.sha256(json.dumps(PINS,sort_keys=True).encode())
    for name,path in files(here):
        if '__pycache__' not in name:key.update(sha(path).encode())
    archive=Path(ctx['sword'])/'bin/archive'
    key.update(sha(archive/'g_effect/g_effect.gfpak').encode())
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        from concurrent.futures import ThreadPoolExecutor
        compile_tools(ctx,Path(tmp))
        job=Path(tmp)/'model-job.json'
        job.write_text(json.dumps(ctx))
        def one(pair):
            i,r=pair
            mid=r['model']
            pak=archive/'pokemon'/(mid+'.gfpak')
            config=archive/'gpokemon'/(mid+'.gfpak')
            token=key.copy()
            for f in (pak,config):
                if f.is_file():token.update(sha(f).encode())
            cache=work/'gmax'/token.hexdigest()
            target=dest/r['sub']
            require(target.resolve().is_relative_to(dest),'Invalid form path')
            if cache.exists():
                verify(cache)
                copy_dir(cache,target)
                (target/'SHA256SUMS').unlink()
            else:
                subprocess.run([sys.executable,'-I','-B',Path(__file__).resolve(),job,mid,pak,target],check=True)
                cache.parent.mkdir(parents=True,exist_ok=True)
                with tempfile.TemporaryDirectory(dir=cache.parent) as staging:
                    ready=Path(staging)/'ready'
                    copy_dir(target,ready)
                    seal(ready)
                    ready.rename(cache)
            return mid
        with ThreadPoolExecutor(max_workers=3) as pool:
            for i,mid in enumerate(pool.map(one,enumerate(targets))):
                print('Converted',mid,i+1,'of',len(targets),flush=True)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    if len(sys.argv)==5:
        setup(ctx,Path(sys.argv[1]).parent)
        convert(sys.argv[2],Path(sys.argv[3]),Path(sys.argv[4]))
    else:
        build(ctx,Path(ctx['mods'])/'gmax-models')
