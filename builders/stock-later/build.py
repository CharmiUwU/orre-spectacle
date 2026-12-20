"""Convert stock G-Max, later species and variants using the selected games only."""
import json
from pathlib import Path
import subprocess
import runpy
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.common import write_json,verify,copy_dir,require


def voices(config,root):
    # The launcher lets a form inherit its base species' cry. Extract just the
    # Ultra Sun voices needed by the selected fixed forms, without rebuilding art.
    tracks=root/'voices'
    runpy.run_path(str(here.parent/'voices/build.py'))['build'](config,tracks)
    sys.path.insert(0,str(Path(config['launcher'])/'scripts/3ds2pkx'))
    import rom3ds,cries
    required=set()
    for folder in ('switch-models','gmax-models','za-models'):
        for key in ('forms-b','forms-overlay-all'):
            path=root/folder/key
            if path.exists():
                required.update(int(k.name) for k in path.iterdir() if k.name.isdigit() and int(k.name)<=807)
    with rom3ds.Rom3DS(config['usum']) as rom:
        table=cries.build_cry_map(rom)
        for number in sorted(required):
            index=cries.cry_entry_for_species(rom,table,number)
            if index is not None:
                target=tracks/'models-all'/str(number)/'cry.wav'
                target.parent.mkdir(exist_ok=True,parents=True)
                data=rom.garc('/a/0/7/3').get_entry(index,decomp=False)
                target.write_bytes(cries.cry_wav(data)[0])


def build(ctx):
    selected=set(ctx['packs'])
    with tempfile.TemporaryDirectory(dir=ctx['work']) as name:
        jobs=Path(name)
        job=jobs/'selection.json'
        base=Path(ctx['mods'])
        config={**ctx, 'mods':str(jobs), 'recipes':str(here.parent),
                'farm':str(jobs/'switch-models'), 'gmax':str(jobs/'gmax-models'),
                'tables':str(jobs/'later-tables')}
        config['za_models']=str(jobs/'za-models')
        groups={'stock-later':'models-all','stock-variants':'forms-overlay-all','stock-za':'forms-b'}
        config['model_sets']=[folder for key,folder in groups.items() if key in selected]
        write_json(job,config)
        def prepare(key):
            if (base/key).exists():
                verify(base/key)
                copy_dir(base/key,jobs/key)
            else:
                subprocess.run([sys.executable,'-I','-B',here.parent/key/'build.py',job],check=True)
        prepare('later-tables')
        if 'stock-za' in selected:
            prepare('za-models')
        if config['model_sets']:
            prepare('switch-models')
        if 'stock-max' in selected:
            prepare('gmax-models')
        if ctx.get('with_cries'):
            voices(config,jobs)
            config['voices']=str(jobs/'voices')
            write_json(job,config)
        subprocess.run(['node',here/'create.cjs',job],check=True)
        subprocess.run(['node',here.parents[1]/'tests/check_pokemon.cjs',ctx['launcher'],ctx['colo'],ctx['stock']],check=True)
        for label in ('later','variants','max','za'):
            if 'stock-'+label in selected:
                require((Path(ctx['stock'])/('orre-'+label)/'pack.json').is_file(),'Missing '+label)


if __name__=='__main__':
    build(json.loads(Path(sys.argv[1]).read_text()))
