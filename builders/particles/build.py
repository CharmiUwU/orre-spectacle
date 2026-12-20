"""Build the full 11g effects bank from local game files in a fresh work tree."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.common import require,sha

EXPECTED='979f3d35b07f12c12b5602405f39a13bce3e8ee2d536df34817ce008679b4d3b'


def build(ctx):
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        work=Path(tmp)
        runpy.run_path(str(here.parent/'gmax-models/build.py'))['compile_tools'](ctx,work)
        env=dict(os.environ,ORRE_RUN=tmp,ORRE_WORK=ctx['work'],
                 ORRE_SCRIPTS=str(Path(ctx['launcher'])/'scripts/3ds2pkx'),
                 ORRE_SWORD=ctx['sword'],ORRE_SCARLET=ctx['scarlet'],
                 ORRE_SCARLET_BASE=ctx['scarlet-base'],ORRE_ZA=ctx['za'])
        env.pop('ORRE_RESERVE',None)

        def step(name,*args):
            print('Particle conversion',name,flush=True)
            subprocess.run([sys.executable,'-I','-B',here/(name+'.py'),*args],
                           cwd=work,check=True,env=env)

        def later():
            for name in ('scarlet/convert','scarlet/reserve','other/convert','original2/scenes'):
                step(name)

        with ThreadPoolExecutor(max_workers=1) as pool:
            extra=pool.submit(later)
            step('max/convert')
            step('max-models/convert')
            step('sword/convert')
            extra.result()
        step('models/dmmd','--add-shots')
        step('assemble')
        bank=work/'moves-ptcl-13.bin'
        require(sha(bank)==EXPECTED,'The generated particle pack differs from 11g. Check your game revisions.')
        target=Path(ctx['mods'])/'effects'
        target.mkdir(parents=True,exist_ok=True)
        shutil.move(bank,target/bank.name)
        print('Verified particle data against 11g',flush=True)


if __name__=='__main__':
    build(json.loads(Path(sys.argv[1]).read_text()))
