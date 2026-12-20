"""Run the roster recipes without keeping intermediate game libraries in the install."""
from pathlib import Path
import json
import runpy
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from spectacle import build_data, INPUTS
from tools.common import require,verify


def build(ctx):
    assembler=runpy.run_path(str(here.parent/'roster-core/build.py'))
    root=Path(ctx['mods'])
    with tempfile.TemporaryDirectory(dir=ctx['work']) as folder:
        private={**ctx,'mods':str(Path(folder)/'materials')}
        paths={key:Path(ctx[key]) for key in INPUTS['roster']}
        for key in assembler['INPUTS']:
            print('Roster component',key,flush=True)
            if (root/key).exists():
                from tools.common import copy_dir
                verify(root/key)
                copy_dir(root/key,Path(private['mods'])/key)
            else:build_data(key,private,paths)
        assembler['build'](private,root/'roster')


if __name__=='__main__':
    build(json.loads(Path(sys.argv[1]).read_text()))
