"""Looks from the player's games, each as the two files of a normal and a shiny model. A few worker processes load the shared
converter, put the modules of this folder and the plug-ins over it, and make one look after the other.

    convert_looks(ctx, rows, dest)

A row says what the look is and where it goes: {'sub': 'form/493-1', 'game': 'arceus', 'model': 'pm0493_00_00', 'colour': 1}
(colour: only where several looks share a model). It leaves model.pkx and model-shiny.pkx in dest/<sub>. Finished looks stay in
ctx['parts'], so a run that was stopped goes on."""
from concurrent.futures import ProcessPoolExecutor, as_completed
from concurrent.futures.process import BrokenProcessPool
import contextlib
import hashlib
import importlib
import json
import multiprocessing
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

import usum_looks
from sources import archive
from tools.common import PINS, clone, files, require, seal, sha, verify

HERE = Path(__file__).resolve().parent
LOWER = ('gmax-models', 'switch-models', 'za-models', 'motion')       # (the shared converter)
PLUGINS = ('ground', 'expr', 'swordfix', 'swordpaint', 'glow', 'points', 'steps', 'carry', 'turns', 'hop', 'detailfix')
GAMES = ('scarlet', 'za', 'arceus', 'sword', 'sword-base')
MODELS = ('model.pkx', 'model-shiny.pkx')
LOOK = {}                                                            # (the row being converted, for the modules that ask)


def _search(search, env):
    os.environ.update(env)
    tempfile.tempdir = None                                          # (temporary files in the work folder)
    sys.path[:] = search + [p for p in sys.path if p not in search]
    sys.modules.pop('sitecustomize', None)


def _tools(ctx, folder, search, plugins):
    """what is compiled or measured once, before the first look -> the environment the workers need"""
    before = dict(os.environ)
    folder = Path(folder)
    _search(search, dict({'ROM_' + game: ctx[game] for game in GAMES}, SKIN_SIZE='auto', NEWEST_TOOLS=str(folder), TMPDIR=str(folder)))
    runpy.run_path(str(HERE.parent / 'gmax-models/build.py'))['compile_tools'](ctx, folder)
    subprocess.run(['cc', '-O2', '-o', folder / 'skin3', HERE / 'skin3.c', '-lm'], check=True)
    import make_models
    pins = json.loads((Path(ctx['launcher']) / 'scripts/3ds2pkx/downloads.json').read_text(encoding='utf8'))
    shared = Path(ctx['work']) / 'pbr-tools'
    shared.mkdir(exist_ok=True)
    os.environ.pop('GAMECUBE_ADDON', None)
    os.environ['GAMECUBE_ADDON'] = str(make_models.addon(pins, str(shared)))
    for name in plugins:
        prepare = getattr(importlib.import_module(name), 'prepare', None)
        if prepare:
            prepare(folder, ctx)
    return {k: v for k, v in os.environ.items() if before.get(k) != v}


def _start(search, plugins, env):
    """a worker: the shared converter with everything over it. The order counts: each stands before what was there"""
    _search(search, env)
    import bake3
    import fasthull
    import fixes4
    import legs_fix
    import parts
    import skinbake
    import sources
    import stances
    import switch2pkx
    import variants
    switch2pkx.convert_pair = _pair
    sources.install(LOOK)
    stances.install()
    bake3.install(os.path.join(os.environ['NEWEST_TOOLS'], 'skin3'))
    fasthull.install()
    legs_fix.install()
    parts.install()
    for name in plugins:
        importlib.import_module(name).install()
    variants._normalised_paths()
    fixes4.install()
    fixes4.install_sword()
    skinbake.install(log=lambda *a: None)


def _pair(model, shiny, name, out_dir, max_texture=256, log=print):
    """switch2pkx.convert_pair without the menu pictures it also draws"""
    import stances
    import switch2pkx
    data, made = switch2pkx.build(model, name, model['texture_data'], max_texture, log)
    Path(out_dir, MODELS[0]).write_bytes(stances.loosen(data, name))
    data, _made = switch2pkx.build(model, name + '_rare', shiny, max_texture, log, reuse=made)
    Path(out_dir, MODELS[1]).write_bytes(stances.loosen(data, name))


def _read(game, model_id):
    """the model with its materials and the shiny look's pictures"""
    import sources
    if game == 'sword':
        import run_sword
        import sword
        path = archive(model_id, {game: os.environ['ROM_' + game] for game in GAMES})
        model = sword.load(path, model_id)
        model['materials'] = run_sword.materials(model)
        rare = sword.load(path, model_id, shiny=True)['texture_data']
        return model, {k: dict(rare.get(k + '_rare') or rare.get(k) or t, name=k + '_rare') for k, t in model['texture_data'].items()}
    import run_trinity
    import trinity
    fs = sources.files(game, model_id)
    folder, layout = run_trinity.where(game, model_id)
    require(fs.read(folder + (layout['mdl'] if layout else '') + model_id + '.trmdl'), 'the game has no such model')
    model = trinity.load(fs, folder, model_id, 256, layout=layout)
    model['materials'] = run_trinity.materials(model['materials_raw'], model['material_textures'])
    run_trinity.see_through(model, fs, folder, layout)
    shiny = {}
    for material, key in model['material_textures'].items():
        t = model['shiny_texture_data'].get(model['shiny_material_textures'].get(material)) or model['texture_data'][key]
        shiny[key] = dict(t, name=t['name'] if 'rare' in t['name'] else t['name'] + '_rare')
    return model, shiny


@contextlib.contextmanager
def look_folder(row, ready):
    """a folder for one look, which appears as `ready` when it is finished"""
    ready = Path(ready)
    with tempfile.TemporaryDirectory(dir=ready.parent, prefix='.new-') as tmp:
        folder = Path(tmp) / 'tree' / row['sub']                     # (its last two names say which look it is)
        folder.mkdir(parents=True)
        yield folder
        seal(folder)
        folder.rename(ready)


def _convert(row, ready):
    import switch2pkx
    LOOK.clear()
    LOOK.update(row)
    with look_folder(row, ready) as folder:
        model, shiny = _read(row['game'], row['model'])
        require(model['meshes'], 'it has no meshes')
        switch2pkx.convert_pair(model, shiny, row['model'][:24], str(folder), log=lambda *a: None)


def _convert_usum(row, ready, rom):
    with look_folder(row, ready) as folder:
        for name, data in zip(MODELS, usum_looks.convert(rom, row['model'])):
            (folder / name).write_bytes(data)


def _token(ctx, rows, search, plugins):
    """row -> a name for what its look is made from: the code, the game's file, the row"""
    code = hashlib.sha256(json.dumps([PINS, plugins], sort_keys=True).encode())
    for folder in dict.fromkeys(search[:-2]):
        for name, path in files(Path(folder)) if Path(folder).is_dir() else ():
            if '__pycache__' not in name and name not in ('build.py', 'looks.json') and not name.startswith('plugins/'):
                code.update(f'{name} {sha(path)}\n'.encode())
    for game in ('sword', 'sword-base'):                             # (its models help to find the points on the newer bodies)
        archives = sorted(Path(ctx[game], 'bin/archive/pokemon').glob('*.gfpak'))
        code.update(json.dumps([(path.name, path.stat().st_size) for path in archives]).encode())
    whole = {}
    for game in {row['game'] for row in rows} & {'scarlet', 'za'}:
        arc = Path(ctx[game]) / 'arc'
        whole[game] = sha(arc / 'data.trpfd') + str((arc / 'data.trpfs').stat().st_size)
    if any(row['game'] == 'usum' for row in rows):
        with open(ctx['usum'], 'rb') as stream:                      # (its first part names the game and its version)
            whole['usum'] = hashlib.sha256(stream.read(1 << 20)).hexdigest() + str(os.path.getsize(ctx['usum']))

    def token(row):
        game, model = row['game'], row['model']
        if game == 'sword':
            made_from = sha(archive(model, ctx))
        elif game == 'arceus':
            made_from = sha(Path(ctx[game]) / 'bin/archive/pokemon' / (model + '.gfpak'))
        else:
            made_from = whole[game]
        own = code.copy()
        own.update(json.dumps([row, made_from], sort_keys=True).encode())
        return own.hexdigest()[:32]
    return token


def convert_looks(ctx, rows, dest, plugins=PLUGINS, paths=()):
    """plugins: modules with an install() each, in this order; paths: more folders to look for them, before this one"""
    require(len({row['sub'] for row in rows}) == len(rows), 'Two looks for one folder')
    search = [str(p) for p in (*paths, HERE, HERE / 'plugins', *(HERE.parent / name for name in LOWER),
                               Path(ctx['launcher']) / 'scripts/3ds2pkx', HERE.parents[1])]
    kept = Path(ctx['parts']) / 'looks'
    kept.mkdir(parents=True, exist_ok=True)
    apart = multiprocessing.get_context('spawn')                     # (this process loads nothing: the next call may have other modules of the same names)
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='looks-') as tmp:
        with ProcessPoolExecutor(max_workers=1, mp_context=apart) as once:
            env = once.submit(_tools, ctx, tmp, search, plugins).result()
        token = _token(ctx, rows, search, plugins)
        ready = {row['sub']: kept / token(row) for row in rows}
        waiting = [row for row in rows if not ready[row['sub']].is_dir()]
        if len(waiting) < len(rows):
            print(len(rows) - len(waiting), 'of', len(rows), 'looks are there already', flush=True)
        failed, done = [], 0
        # (Ultra Sun's need other changes to the same converter: a process each)
        for usum, begin in ((False, dict(initializer=_start, initargs=(search, plugins, env))),
                            (True, dict(initializer=_search, initargs=(search, env), max_tasks_per_child=1))):
            lane = [row for row in waiting if (row['game'] == 'usum') == usum]
            if not lane:
                continue
            with ProcessPoolExecutor(max_workers=max(1, min(int(ctx['jobs']), len(lane))), mp_context=apart, **begin) as pool:
                running = {pool.submit(_convert_usum, row, str(ready[row['sub']]), ctx['usum']) if usum else pool.submit(_convert, row, str(ready[row['sub']])): row
                           for row in lane}
                for job in as_completed(running):
                    error, done = job.exception(), done + 1
                    if isinstance(error, BrokenProcessPool):
                        raise error
                    if error:
                        row = running[job]
                        failed.append(row['sub'])
                        print('Failed: %s (%s %s): %s: %s' % (row['sub'], row['game'], row['model'], type(error).__name__, str(error)[:300]), flush=True)
                    if done % 50 == 0 or done == len(waiting):
                        print('Looks done:', done, 'of', len(waiting), flush=True)
        require(not failed, 'Looks that could not be converted (%d): %s' % (len(failed), ', '.join(failed[:12])))
    for row in rows:
        folder = ready[row['sub']]
        verify(folder)
        for name, path in files(folder):                             # (the two models, and what a plug-in may have left beside them)
            if name != 'SHA256SUMS':
                clone(path, Path(dest) / row['sub'] / name)
