"""Convert the extra battle states including the separate crown geometry."""
from pathlib import Path
import json
import os
import runpy
import sys
import subprocess
import tempfile

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parents[1]),str(here.parent/'za-models')]
switch=runpy.run_path(str(here.parent/'switch-models/build.py'))
from tools.common import require,write_json


def one(ctx,t,output):
    sys.path.append(str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    sys.modules.pop('sitecustomize',None)
    os.environ['ROM_scarlet-upd']=ctx['scarlet']
    os.environ['SKIN_SIZE']='auto'
    import legs_fix
    legs_fix.install()
    if t['art']:
        import artfix
        artfix.install()
    switch['prepare'](ctx,4)
    import run_trinity
    fs=run_trinity.fs_for(t['game'])
    try:switch['convert'](t,fs,output)
    finally:fs.f.close()


def build(ctx,dest):
    work=Path(ctx['work'])
    scripts=Path(ctx['launcher'])/'scripts/3ds2pkx'
    sys.path.insert(0,str(scripts))
    import make_models
    tools=work/'pbr-tools'
    tools.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON',None)
    os.environ['GAMECUBE_ADDON']=str(make_models.addon(json.loads((scripts/'downloads.json').read_text()),str(tools)))
    with tempfile.TemporaryDirectory(dir=work) as folder:
        tmp=Path(folder)
        switch['shared']['compile_tools'](ctx,tmp)
        os.environ['SKIN_ART']=str(tmp/'skinbake_art')
        subprocess.run(['clang','-std=c11','-O3',here.parent/'za-models/skinbake_art.c','-o',tmp/'skinbake_art'],check=True)
        rows=json.loads((here/'targets.json').read_text())
        require(len(rows)==7,'Wrong number of extra battle states')
        for row in rows:
            output=dest/row['sub']
            require(output.resolve().is_relative_to(dest),'Invalid battle form path')
            output.mkdir(parents=True,exist_ok=False)
            write_json(tmp/'job.json',dict(ctx=ctx,t=row,output=str(output)))
            subprocess.run([sys.executable,'-I','-B',here/'build.py',tmp/'job.json','one'],check=True)
            print('Built',row['sub'],flush=True)


if __name__=='__main__':
    job=json.loads(Path(sys.argv[1]).read_text())
    if sys.argv[2:]==['one']:one(job['ctx'],job['t'],Path(job['output']))
    else:build(job,Path(job['mods'])/'battle-forms')
