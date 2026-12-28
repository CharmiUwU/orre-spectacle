"""Finished trainers are kept one by one: <work>/trainers/<stage>/<key>/<name>/.

The key is made of the converter's code and of all that this trainer is made from. So a longer list converts only the new ones, and a run
that was stopped goes on where it ended."""
from concurrent.futures import ProcessPoolExecutor, as_completed
import hashlib
import json
import multiprocessing
from pathlib import Path
import shutil
import sys
import tempfile

BUILDERS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(BUILDERS.parent))
from tools.common import PINS, copy_dir, files, sha


def digest(sources):
    """one key for files, folders (their files with their names) and texts"""
    total = hashlib.sha256()
    for source in sources:
        if not isinstance(source, Path):
            total.update(f'{source}\n'.encode())
            continue
        for name, path in files(source) if source.is_dir() else ((source.name, source),):
            total.update(f'{name} {sha(path)}\n'.encode())
    return total.hexdigest()[:24]


def code(folders):
    """what the code of these builder folders comes to; the lists of trainers have no part in it"""
    rows = [json.dumps(PINS, sort_keys=True)]
    for folder in folders:
        rows += [f'{folder}/{name} {sha(path)}' for name, path in files(BUILDERS / folder)
                 if '__pycache__' not in name and not name.startswith('trainers')]
    return digest(rows)


def make_one(ctx, name, place, make):
    """one trainer: the folder gets its place when it is complete, and what older code made of the same trainer goes"""
    root = place.parents[1]
    with tempfile.TemporaryDirectory(dir=root, prefix='.new-') as temp:
        folder = Path(temp) / name
        folder.mkdir()
        make(ctx, name, folder)
        place.parent.mkdir(exist_ok=True)
        folder.rename(place)
    for old in root.glob(f'[!.]*/{name}'):
        if old != place:
            shutil.rmtree(old)
            if not any(old.parent.iterdir()):
                old.parent.rmdir()


def convert(ctx, stage, names, sources, make, others=()):
    """{name: the folder with the trainer's finished files}. What is not there yet is made by make(ctx, name, folder), which writes into
    an empty folder and has to be a function of a module, because each trainer is made in a process of its own. sources(name): the files,
    folders and texts the trainer is made from. others: more builder folders whose code has a part in it."""
    root = Path(ctx['work']) / 'trainers' / stage
    root.mkdir(parents=True, exist_ok=True)
    for left in root.glob('.new-*'):                                # (of a run that was stopped hard)
        shutil.rmtree(left)
    ours = code((stage, *others))
    places = {name: root / digest([ours, *sources(name)]) / name for name in names}
    missing = [name for name in names if not places[name].is_dir()]
    if len(missing) < len(names):
        print(f'{len(names) - len(missing)} of {len(names)} trainers are there already', flush=True)
    if not missing:
        return places
    with ProcessPoolExecutor(min(int(ctx['jobs']), len(missing)), multiprocessing.get_context('spawn')) as pool:
        running = {pool.submit(make_one, ctx, name, places[name], make): name for name in missing}
        for done, job in enumerate(as_completed(running), 1):
            try:
                job.result()
            except Exception as error:
                pool.shutdown(cancel_futures=True)
                raise ValueError(f'{running[job]}: {error}') from error
            if done % 50 == 0 or done == len(missing):
                print(f'Converted {done} of {len(missing)} trainers', flush=True)
    return places


def deliver(places, dest):
    """the finished files of every trainer into the stage's result: <dest>/trainers/<name>/"""
    for name, place in places.items():
        copy_dir(place, Path(dest) / 'trainers' / name)
