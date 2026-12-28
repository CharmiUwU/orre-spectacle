"""Primal Kyogre and Primal Groudon of Legends Z-A, with the roar that Ultra Sun plays for them.

    <dest>/<species row>-<form>/model.pkx, model-shiny.pkx"""
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import multiprocessing
import os
from pathlib import Path
import runpy
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
sys.path[:0] = [str(HERE), *(str(BUILDERS / name) for name in ('gmax-models', 'switch-models', 'za-models', 'motion')), str(BUILDERS.parent)]
from tools.common import require

MODELS = 'model.pkx', 'model-shiny.pkx'
SUM = '94a94764936df3130796e532098792a08b1654361c5354cf6982835492e17067'      # (of 11n's four files)


def scripts(ctx):
    """the launcher's model tools can be imported"""
    folder = Path(ctx['launcher']) / 'scripts/3ds2pkx'
    sys.path.append(str(folder))
    sys.modules.pop('sitecustomize', None)
    return folder


def prepare(ctx, tools):
    """what is compiled or fetched once, before both workers start"""
    folder, shared = scripts(ctx), Path(ctx['work']) / 'pbr-tools'
    import make_models
    shared.mkdir(exist_ok=True)
    os.environ.update(SKIN_SIZE='auto', ROM_za=ctx['za'], TMPDIR=str(tools))
    tempfile.tempdir = None
    os.environ.pop('GAMECUBE_ADDON', None)
    os.environ['GAMECUBE_ADDON'] = str(make_models.addon(json.loads((folder / 'downloads.json').read_text(encoding='utf8')), str(shared)))
    runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, tools)


def convert(ctx, model_id, dest):
    """one look, in a process of its own: the corrections change the shared converter for this look"""
    scripts(ctx)
    import fixes4
    import legs_fix
    import primal
    import run_trinity
    import skinbake
    dest.mkdir(parents=True)
    legs_fix.install()
    primal.install(model_id, ctx['usum'])
    fixes4.install()
    skinbake.install(log=lambda *a: None)
    fs = run_trinity.fs_for('za')
    try:
        runpy.run_path(str(BUILDERS / 'switch-models/build.py'))['convert'](dict(game='za-base', model=model_id, variant=None), fs, dest)
    finally:
        fs.f.close()
    for path in dest.iterdir():         # (the menu pictures it also draws)
        if path.name not in MODELS:
            path.unlink()


def build(ctx, dest):
    rows = {model_id: how['row'] for model_id, how in json.loads((HERE / 'settings.json').read_text(encoding='utf8')).items()}
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='primals-') as tmp:
        prepare(ctx, Path(tmp))
        with ProcessPoolExecutor(max_workers=min(2, int(ctx['jobs'])), max_tasks_per_child=1, mp_context=multiprocessing.get_context('spawn')) as pool:
            for running in [pool.submit(convert, ctx, model_id, dest / row) for model_id, row in rows.items()]:
                running.result()
    digest = hashlib.sha256()
    for row in rows.values():
        for name in MODELS:
            require((dest / row / name).is_file(), f'{name} of {row} is missing')
            digest.update((dest / row / name).read_bytes())
    print('Both Primals:', 'the same as in 11n' if digest.hexdigest() == SUM else 'not the same as in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
