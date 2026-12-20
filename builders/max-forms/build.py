"""Build the 11g form pack, animated special attacks and two move-only props."""
from pathlib import Path
import tempfile
import json
import sys
import subprocess
import runpy

here=Path(__file__).resolve().parent
source=here.parent/'gmax-models'
scripts=runpy.run_path(str(source/'build.py'))
from tools.common import copy_dir


def build(ctx,dest):
    dest.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        scratch=Path(tmp)
        root=scratch/'models'
        prepared=Path(ctx['mods'])/'gmax-models'
        if prepared.is_dir():
            copy_dir(prepared,root)
        else:
            scripts['build'](ctx,root)
        scripts['compile_tools'](ctx,scratch)
        sys.path.insert(0,str(here))
        import wide
        targets=json.loads((source/'targets.json').read_text())
        wide.generate(Path(ctx['sword']),root,dest,dest,targets)
        subprocess.run(['node',here/'compile.cjs',ctx['launcher'],ctx['colo'],root,dest/'gigantamax-3.bin'],check=True)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'max-forms')
