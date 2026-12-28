#!/usr/bin/env python3
"""Private conversion stages. Each is built once for a set of games and a revision of its converter, then reused by the packs.

A stage lives in builders/<name>/build.py and defines build(ctx, dest). ctx is a plain dictionary of strings:

    xd, colo, usum, pbr, sword-base, sword, scarlet-base, scarlet, arceus, za-base, za    the player's games
    masters                    a folder with the player's Pokemon Masters EX trainers as .pmx models, one folder each
    trainers                   a text file with the trainers to convert, a pair on each line
    launcher, port, decomp     pinned upstream sources
    work                       the player's work folder
    parts                      a folder of this stage alone, kept until it is finished (so that a stopped run can go on)
    jobs                       how many processes may be busy at once
    stages                     {name: folder} of the finished stages it needs

Stages named 11g-* hold what the converters of the first edition make. They are the base the later stages build on.

    python3 -I -B tools/stages.py run NAME --inputs inputs.json --work WORK [--jobs 4] [--have NAME=FOLDER ...]
"""
import argparse
from concurrent.futures import Future, ThreadPoolExecutor, as_completed
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.common import CONVERTERS, PINS, clone, files, input_digest, require, seal, sha, source, stop_with_us, verify, write_json

SWITCH = ('sword-base', 'sword', 'scarlet-base', 'scarlet', 'arceus', 'za-base', 'za')
TRAINERS = ROOT / 'builders/masters-source/trainers.txt'          # the list of trainers for a player who gives none

# name: (games, stages it needs, other builder folders whose code it uses)
STAGES = {
    # models
    'newest-tree': (('colo', 'usum') + SWITCH, (), ('gmax-models', 'switch-models', 'za-models', 'battle-forms', 'motion', 'pbr-models', 'usum-models')),
    'newest-corrections': (('usum',) + SWITCH, ('newest-tree',),
                           ('newest-tree', 'gmax-models', 'switch-models', 'za-models', 'battle-forms', 'motion', 'pbr-models', 'usum-models', 'z-body')),
    'newest-primals': (('usum', 'za'), (), ('gmax-models', 'switch-models', 'za-models', 'motion')),
    'newest-giants': (('sword',), ('11g-max',), ('newest-tree', 'gmax-models', 'z-body')),
    'newest-faces': (('xd',), ('newest-corrections', 'newest-primals', 'newest-giants', '11g-roster', '11g-max'), ('newest-corrections', 'z-body')),
    'newest-roster': (('sword-base', 'sword', 'scarlet-base', 'scarlet', 'arceus', 'za'),
                      ('newest-corrections', 'newest-primals', 'newest-giants', 'newest-faces', '11g-roster', '11g-max'),
                      ('newest-tree', 'newest-faces', 'z-body', 'voices', 'gmax-models', 'motion')),
    'newest-rush': (('sword-base', 'sword', 'scarlet', 'arceus', 'za'), ('newest-roster', 'move-tables'),
                    ('newest-roster', 'newest-faces', 'newest-corrections', 'newest-tree', 'gmax-models', 'switch-models', 'za-models', 'motion', 'z-body')),
    'newest-small': (('sword', 'scarlet', 'arceus', 'za'), ('newest-rush',), ('newest-tree', 'gmax-models', 'motion', 'z-body')),
    # trainers of Pokemon Masters EX
    'masters-source': (('masters',), (), ()),
    'masters-models': (('xd', 'usum', 'sword'), ('masters-source',), ('masters-source', 'z', 'z-newest', 'z-body', 'max', 'gmax-models')),
    'masters-faces': (('masters',), ('masters-source', 'masters-models'), ('masters-source',)),
    'masters-tracks': (('usum', 'sword'), (), ('z', 'z-body', 'max', 'gmax-models')),
    # attacks
    'attack-classic': (('sword',), (), ('gmax-models', 'sword-data', 'particles', 'motion', 'attack-models')),
    'attack-bake': (('sword', 'scarlet', 'za'), ('attack-classic', '11g-effects'), ('particles', 'sword-data', 'gmax-models', 'motion', 'attack-classic')),
    'attack-models': (('sword', 'scarlet'), ('11g-effects',), ('particles', 'sword-data', 'gmax-models', 'max-audio', 'motion')),
    'attack-max': (('sword',), ('attack-bake', 'attack-models', 'attack-classic'),
                   ('particles', 'sword-data', 'gmax-models', 'max-audio', 'motion', 'attack-classic', 'attack-bake', 'attack-models')),
    'attack-common': (('sword', 'scarlet'), (),
                      ('particles', 'attack-bake', 'attack-classic', 'attack-models', 'attack-sound', 'regular-audio', 'max-audio', 'voices',
                       'motion', 'sword-data', 'gmax-models')),
    'attack-sound': (('sword',), ('attack-classic', '11g-effects', '11g-ordinary'), ('max-audio', 'sword-data', 'attack-classic')),
    'attack-usum': (('usum', 'scarlet'), (),
                    ('usum', 'effects', 'attack-sound', 'attack-bake', 'attack-classic', 'attack-models', 'regular-audio', 'voices', 'motion', 'gmax-models',
                     'particles')),
    'z-newest': (('xd', 'usum', 'scarlet', 'za', 'arceus', 'sword', 'sword-base'), ('11g-effects', '11g-z', '11g-mega'),
                 ('attack-usum', 'usum', 'z', 'z-body', 'z-effects', 'newest-corrections', 'newest-tree', 'gmax-models', 'switch-models', 'za-models',
                  'motion')),
    'attack-join': (('sword', 'usum'), ('attack-bake', 'attack-max', 'attack-common', 'attack-sound', 'attack-usum', 'z-newest'),
                    ('usum', 'z-effects', 'particles', 'sword-data', 'gmax-models', 'max-audio', 'attack-bake', 'attack-models', 'attack-common',
                     'attack-sound', 'attack-usum', 'z-newest')),
    # tables the game is compiled with
    'move-tables': (('usum', 'sword', 'scarlet'), ('attack-classic', '11g-ordinary', '11g-max'),
                    ('attack-classic', 'motion', 'sword-data', 'gmax-models', 'particles', 'usum', 'attack-bake', 'attack-usum')),
    'move-programs': (('usum', 'sword', 'scarlet', 'za'), ('attack-classic', 'attack-join'),
                      ('attack-classic', 'gmax-models', 'sword-data', 'motion', 'particles')),
}
# stages of the first edition: the builders that make each one, and the games they read
FIRST = {
    '11g-roster': (('roster',), ('colo', 'usum', 'pbr') + SWITCH),
    '11g-max': (('max-forms', 'max'), ('sword', 'colo', 'xd')),
    '11g-effects': (('effects',), ('usum', 'sword', 'scarlet-base', 'scarlet', 'za')),
    '11g-ordinary': (('ordinary',), ('usum', 'sword', 'scarlet', 'za')),
    '11g-z': (('z',), ('xd', 'usum', 'pbr')),
    '11g-mega': (('mega',), ('usum',)),
}
FIRST_PACKS = ['roster', 'effects', 'z', 'max', 'ordinary', 'mega']


def needed(names):
    """every stage behind these, in the order they have to be built"""
    order = []

    def visit(name):
        require(name in STAGES or name in FIRST, 'Unknown stage ' + name)
        if name in order:
            return
        for other in STAGES.get(name, ((), ()))[1]:
            visit(other)
        order.append(name)
    for name in names:
        visit(name)
    return order


def games(names):
    """the games that these stages and everything behind them read"""
    wanted = set()
    for name in needed(names):
        wanted.update(FIRST[name][1] if name in FIRST else STAGES[name][0])
    return sorted(wanted)


def folders(name):
    """builder folders whose code decides what a stage makes; the first edition's converters use each other freely"""
    if name in FIRST:
        apart = {*STAGES, 'rooms', 'stadiums', 'previews', 'items', 'bond', 'theme', 'stock-later'}
        return sorted(p.name for p in (ROOT / 'builders').iterdir() if p.is_dir() and p.name not in apart)
    return list(dict.fromkeys((name,) + STAGES[name][2]))


def revision(name):
    """what the code of a stage and of everything behind it comes to"""
    digest = hashlib.sha256(json.dumps(PINS, sort_keys=True).encode())
    roots = {folder for key in needed([name]) for folder in folders(key)}
    for folder in sorted(roots):
        root = ROOT / 'builders' / folder
        require(root.is_dir(), 'No converter for ' + folder)
        for rel, path in files(root):
            if '__pycache__' not in rel:
                digest.update(f'{folder}/{rel} {sha(path)}\n'.encode())
    for rel in ('common.py', 'gcdisc.py'):
        digest.update(f'tools/{rel} {sha(ROOT / "tools" / rel)}\n'.encode())
    return digest.hexdigest()


def busy():
    """processes at once: leave a few cores free, and four gigabytes of memory for each"""
    memory = os.sysconf('SC_PAGE_SIZE') * os.sysconf('SC_PHYS_PAGES') >> 30
    return max(1, min((os.cpu_count() or 4) - 4, memory // 4))


class Stages:
    def __init__(self, paths, work, jobs=None, have=None, digests=None):
        self.paths = {'trainers': TRAINERS, **{k: Path(v) for k, v in paths.items()}}
        self.work = Path(work).resolve()
        self.jobs = int(jobs or busy())
        self.have = {k: Path(v).resolve(strict=True) for k, v in (have or {}).items()}
        self.digests = {} if digests is None else digests
        self.finished = {}

    def prepare(self, names):
        """Build every stage behind these. The first edition's converters are busy with one or two processes,
        so they run beside the later stages; a stage starts when all it needs is there."""
        order = [name for name in needed(names) if name not in self.have]
        if not order:
            return
        for name in order:
            self.token(name)
        for key in PINS:
            source(key, self.work, self.paths.get(key))
        self.model_tools()
        ready = {name: Future() for name in order}

        def lane(rows):
            for i, name in enumerate(rows):
                try:
                    for other in STAGES[name][1] if name in STAGES else ():
                        if other in ready:
                            ready[other].result()
                    ready[name].set_result(self.path(name))
                except BaseException as error:
                    for rest in rows[i:]:
                        ready[rest].set_exception(error)
                    raise
        lanes = [[n for n in order if n in FIRST], [n for n in order if n not in FIRST]]
        with ThreadPoolExecutor(max_workers=2) as pool:
            try:
                for running in as_completed([pool.submit(lane, rows) for rows in lanes]):
                    running.result()
            except BaseException:
                CONVERTERS.stop()                 # (the other lane would go on for an hour)
                raise

    def model_tools(self):
        """The converters share one copy of the add-on Orre reads and writes models with. It is fetched before two of them can look for it at once."""
        shared = self.work / 'pbr-tools'
        if (shared / 'addon/.commit').is_file():
            return
        shared.mkdir(parents=True, exist_ok=True)
        code = ("import json, os, sys; os.environ.pop('GAMECUBE_ADDON', None); sys.path.insert(0, sys.argv[1]); import make_models; "
                "make_models.addon(json.load(open(sys.argv[1] + '/downloads.json')), sys.argv[2])")
        scripts = source('launcher', self.work, self.paths.get('launcher')) / 'scripts/3ds2pkx'
        subprocess.run([sys.executable, '-I', '-B', '-c', code, scripts, shared], check=True)

    def token(self, name):
        row = {}
        for key in games([name]):
            path = self.paths[key]
            if path not in self.digests:
                print('Checking source files for', key, flush=True)
                self.digests[path] = input_digest(path)
            require(self.digests[path], f'{key} holds linked files. Use a plain folder.')
            row[key] = self.digests[path]
        if 'masters' in row:
            row['trainers'] = sha(self.paths['trainers'])
        return hashlib.sha256(json.dumps([name, revision(name), row], sort_keys=True).encode()).hexdigest()[:24]

    def path(self, name):
        """the finished folder of a stage, built first when it is not there"""
        if name in self.have:
            return self.have[name]
        if name in self.finished:
            return self.finished[name]
        missing = [k for k in games([name]) if k not in self.paths]
        require(not missing, f'{name} needs ' + ', '.join(missing))
        folder = self.work / 'stages' / name / self.token(name)
        if folder.is_dir():
            verify(folder)
            self.finished[name] = folder
            return folder
        behind = STAGES[name][1] if name in STAGES else ()
        ready = {other: str(self.path(other)) for other in behind}
        started = time.monotonic()
        print('Stage', name, flush=True)
        folder.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=folder.parent, prefix='.new-') as tmp:
            dest = Path(tmp) / 'result'
            self.run(name, dest, ready)
            seal(dest)
            dest.rename(folder)
        shutil.rmtree(self.work / 'parts' / name, ignore_errors=True)
        print('Stage %s finished in %d min' % (name, (time.monotonic() - started) / 60), flush=True)
        self.finished[name] = folder
        return folder

    def context(self, name, dest, ready):
        ctx = {k: str(v) for k, v in self.paths.items()}
        parts = self.work / 'parts' / name
        parts.mkdir(parents=True, exist_ok=True)
        ctx.update(work=str(self.work), parts=str(parts), jobs=str(self.jobs), stages=ready, dest=str(dest),
                   packs=FIRST_PACKS)
        for key in ('launcher', 'port', 'decomp'):
            ctx[key] = str(source(key, self.work, self.paths.get(key)))
        return ctx

    def run(self, name, dest, ready):
        ctx = self.context(name, dest, ready)
        if name in FIRST:
            self.first(name, dest, ctx)
            return
        with tempfile.TemporaryDirectory(dir=self.work) as tmp:
            job = Path(tmp) / 'job.json'
            write_json(job, ctx)
            script = ROOT / 'builders' / name / 'build.py'
            require(script.is_file(), 'No converter for ' + name)
            CONVERTERS.run(script, job)
        require(dest.is_dir(), name + ' left nothing behind')

    def first(self, name, dest, ctx):
        """the converters of the first edition write to <mods>/<builder>; all files of a stage end up side by side"""
        from spectacle import invoke
        base = Path(ctx['parts']) / self.token(name)
        ctx = dict(ctx, mods=str(base / 'mods'), out=str(base))
        for key in FIRST[name][0]:
            made = base / 'mods' / key
            if not (made / 'SHA256SUMS').is_file():
                shutil.rmtree(made, ignore_errors=True)
                made.parent.mkdir(parents=True, exist_ok=True)
                invoke(ROOT / 'builders' / key / 'build.py', ctx)
                seal(made)
            verify(made)
        dest.mkdir(parents=True)
        for key in FIRST[name][0]:
            for rel, path in files(base / 'mods' / key):
                if rel != 'SHA256SUMS' and not (dest / rel).exists():
                    clone(path, dest / rel)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='cmd', required=True)
    sub.add_parser('list')
    run = sub.add_parser('run')
    run.add_argument('name', choices=sorted(STAGES) + sorted(FIRST))
    run.add_argument('--inputs', type=Path, required=True)
    run.add_argument('--work', type=Path, required=True)
    run.add_argument('--jobs', type=int)
    run.add_argument('--have', action='append', default=[], metavar='NAME=FOLDER', help='use this folder for a stage')
    run.add_argument('--out', type=Path, help='write here and keep no copy (for trials)')
    args = parser.parse_args()
    if args.cmd == 'list':
        for name, (need, behind, _) in STAGES.items():
            print(f'{name:20} games: {", ".join(need)}   after: {", ".join(behind) or "-"}')
        return
    from spectacle import read_config
    stages = Stages(read_config(args.inputs.resolve(strict=True)), args.work, args.jobs, dict(x.split('=', 1) for x in args.have))
    stages.work.mkdir(parents=True, exist_ok=True)
    if args.out:
        out = args.out.absolute()
        require(not out.exists(), 'Choose a new folder')
        stages.run(args.name, out, {k: str(stages.path(k)) for k in STAGES[args.name][1]} if args.name in STAGES else {})
        print(out)
    else:
        print(stages.path(args.name))


if __name__ == '__main__':
    stop_with_us()
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
    except KeyboardInterrupt:
        sys.exit('Stopped.')
