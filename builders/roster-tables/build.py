"""Build command aliases from the local game and generation tables. Write authored size adjustments."""
import hashlib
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
from tools.common import require,sha,verify


def build(ctx,dest):
    plan=json.loads((here/'aliases.json').read_text())
    scales=json.loads((here/'scale.json').read_text())
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        root=Path(tmp)
        src=here.parent/'later-tables'
        tables=Path(ctx['mods'])/'later-tables'
        if tables.exists():verify(tables)
        else:
            tables=root/'tables'
            runpy.run_path(str(src/'build.py'))['build'](ctx,tables)
        for name in ('package.json','package-lock.json'):shutil.copyfile(src/name,root/name)
        subprocess.run(['npm','ci','--ignore-scripts','--no-audit','--no-fund','--no-progress',
                        '--registry=https://registry.npmjs.org'],cwd=root,check=True)
        output=root/'words.json'
        subprocess.run(['node',here/'source.cjs',ctx['launcher'],ctx['colo'],tables,root,output],check=True)
        vocab=json.loads(output.read_text())
    for key,expected in plan['vocabulary'].items():
        require(hashlib.sha256('\n'.join(vocab[key]).encode()).hexdigest()==expected,
                f'Unexpected alias vocabulary {key}. Check your game and tool versions.')
    dest.mkdir(exist_ok=True,parents=True)
    with (dest/'names.tsv').open('x') as f:
        for kind,slot,selector in plan['rows']:
            source=vocab['m' if kind in ('g','x') else kind]
            word=source[selector] if isinstance(selector,int) else selector
            f.write(f'{kind}\t{word}\t{slot}\n')
    require(sha(dest/'names.tsv')==plan['expected'],'Roster aliases differ from 11g')
    require(len({(a,b) for a,b,*_ in scales})==len(scales) and
            all(len(row) in (3,7) and 0<float(row[2])<10 and all(0<float(x)<200 for x in row[3:]) for row in scales),'Invalid scale configuration')
    with (dest/'pokemon-scale-5.txt').open('x') as f:
        f.write('# Species, form, scale, optional doubles scale, send-out width, height and half-depth\n')
        for row in scales:f.write(' '.join(map(str,row))+'\n')
    print(f'Checked {len(plan["rows"])} names and {len(scales)} size corrections')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'roster-tables')
