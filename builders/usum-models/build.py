"""Build the Alola library, the optional earlier models and all previous alternate forms."""
import json
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from tools.common import PINS,copy_dir,sha,verify,seal


def convert(ctx):
    scripts=Path(ctx['launcher'])/'scripts/3ds2pkx'
    work=Path(ctx['work'])
    cache=work/'alola'/PINS['launcher'][1]/sha(ctx['usum'])
    env=dict(os.environ,USUM2PKX_JOBS='2')
    tool=work/'pbr-tools/addon'
    if tool.is_dir():
        env['GAMECUBE_ADDON']=str(tool)
    else:
        env.pop('GAMECUBE_ADDON',None)
    numbers=[6,282,383,*range(387,808)]
    models=cache/'models'
    if (models/'SHA256SUMS').exists():
        verify(models)
    missing=[n for n in numbers if not all((models/str(n)/f).is_file() for f in ('model.pkx','model-shiny.pkx'))]
    if missing:
        subprocess.run([sys.executable,'-I','-B',scripts/'make_models.py',ctx['usum'],cache,*map(str,numbers)],
                       check=True,env=env)
    if any(not (models/str(n)/f).is_file() for n in numbers for f in ('model.pkx','model-shiny.pkx')):
        raise ValueError('The Ultra Sun model library is incomplete.')
    seal(models)
    copy_dir(models,Path(ctx['mods'])/'usum-models/models')


if __name__=='__main__':
    convert(json.loads(Path(sys.argv[1]).read_text()))
