"""Build the 26 updated Legends Z-A models and their portraits from the supplied update."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import importlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parents[1])]
switch=runpy.run_path(str(here.parent/'switch-models/build.py'))
from tools.common import PINS,files,copy_dir,require,seal,verify,sha,write_json


def convert(ctx,t,dest):
    sys.path.append(str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    sys.modules.pop('sitecustomize',None)
    os.environ['SKIN_SIZE']='auto'
    os.environ['ROM_za']=ctx['za']
    import legs_fix
    legs_fix.install()
    group=t['group']
    fix=importlib.import_module('fix_'+group)
    if group=='c':fix.CURRENT[0]=t['name']
    fix.install()
    if group=='a':
        fix.CURRENT[0]=t['model']
        fix.FACE_VIEW.update(json.loads((here/'face_view.json').read_text()))
        fix.install_pictures()
    elif group=='b':
        import convert as model_tools
        fix.install_pictures(model_tools.portrait)
    import variants,final4_build,fixes4,skinbake,run_trinity
    variants._normalised_paths()
    variants._form_colours()
    final4_build._sword_hidden()
    fixes4.install()
    fixes4.install_sword()
    skinbake.install(log=lambda *a:None)
    fs=run_trinity.fs_for('za')
    try:switch['convert'](t,fs,dest)
    finally:fs.f.close()


def build(ctx,dest):
    work=Path(ctx['work'])
    tools=work/'pbr-tools'
    tools.mkdir(exist_ok=True)
    scripts=Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.append(str(scripts))
    import make_models
    os.environ.pop('GAMECUBE_ADDON',None)
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(json.loads((scripts/'downloads.json').read_text()),str(tools)))
    targets=json.loads((here/'targets.json').read_text())
    require(len({r['sub'] for r in targets})==26,'Wrong update model count')
    cache=work/'za-models'
    cache.mkdir(exist_ok=True)
    sig=hashlib.sha256(json.dumps(PINS,sort_keys=True).encode())
    for tree in (here,here.parent/'switch-models',here.parent/'gmax-models',here.parent/'motion'):
        for name,p in files(tree):
            if '__pycache__' not in name:sig.update(sha(p).encode())
    for suffix in ('trpfd','trpfs'):sig.update(sha(Path(ctx['za'])/'arc'/('data.'+suffix)).encode())
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        local=Path(tmp)
        switch['shared']['compile_tools'](ctx,local)
        os.environ['SKIN_ART']=str(local/'skinbake_art')
        subprocess.run(['clang','-std=c11','-O3',here/'skinbake_art.c','-o',local/'skinbake_art'],check=True)
        job=local/'job.json'
        write_json(job,ctx)
        def one(pair):
            i,t=pair
            token=sig.copy()
            token.update(json.dumps(t,sort_keys=True).encode())
            location=cache/token.hexdigest()
            if not location.exists():
                with tempfile.TemporaryDirectory(dir=cache) as folder:
                    model=Path(folder)/'model'
                    model.mkdir()
                    subprocess.run([sys.executable,'-I','-B',Path(__file__).resolve(),job,str(i),model],check=True)
                    seal(model)
                    model.rename(location)
            verify(location)
            output=dest/t['sub']
            require(output.resolve().is_relative_to(dest),'Invalid form path')
            copy_dir(location,output)
            (output/'SHA256SUMS').unlink()
            print('Verified',t['name'],flush=True)
        with ThreadPoolExecutor(max_workers=2) as pool:list(pool.map(one,enumerate(targets)))


if __name__=='__main__':
    job=json.loads(Path(sys.argv[1]).read_text())
    if len(sys.argv)==4:
        row=json.loads((here/'targets.json').read_text())[int(sys.argv[2])]
        convert(job,row,Path(sys.argv[3]))
    else:build(job,Path(job['mods'])/'za-models')
