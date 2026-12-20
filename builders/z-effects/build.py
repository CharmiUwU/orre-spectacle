"""Rebuild the 11g ZFX viewer bank, including the additional Ultra Sun sequences."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent


def build(ctx,dest):
    env=dict(os.environ,ORRE_CARTRIDGE=ctx['usum'],
             ORRE_SCRIPTS=str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        for name,output in [('signature','zfx-4.bin'),('extra','zfx-ordinary-4.bin')]:
            folder=Path(tmp)/name
            (folder/'tools').mkdir(parents=True)
            for stage in ('source','parsez','inspect_z','bakeassets','package'):
                print(f'Ultra Sun {name} effects, {stage}',flush=True)
                cmd=[sys.executable,'-I','-B',here/name/(stage+'.py')]
                if stage=='package':
                    cmd.append(folder/output)
                subprocess.run(cmd,env=env,cwd=folder,check=True)
        dest.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(folder/output,dest)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'z-effects/zfx-ordinary-4.bin')
