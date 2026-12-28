"""The readers and tools that the modules of this folder stand on."""
from functools import lru_cache
import os
from pathlib import Path
import runpy
import sys

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
READERS = ('sword-data', 'gmax-models', 'particles/max-models', 'particles/models')


def prepare(ctx, work):
    """Compile the picture decoder into a work folder and name the games. Call it before anything else here is imported."""
    work = Path(work)
    work.mkdir(parents=True, exist_ok=True)
    os.environ.setdefault('ORRE_RUN', str(work))
    os.environ.setdefault('ORRE_SCRIPTS', str(Path(ctx['launcher']) / 'scripts/3ds2pkx'))
    for game in ('sword', 'scarlet'):
        if game in ctx:
            os.environ.setdefault('ORRE_' + game.upper(), str(ctx[game]))
    if 'TEXDEC' not in os.environ:
        runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, work)
    for folder in [BUILDERS / name for name in READERS] + [HERE]:
        if str(folder) not in sys.path:
            sys.path.insert(0, str(folder))
    sys.path.append(str(BUILDERS / 'motion'))      # (Scarlet's archive and scripts)


@lru_cache(None)
def archive():
    import trpfs
    return trpfs.FS(Path(os.environ['ORRE_SCARLET']) / 'arc')


def scarlet(path):
    """a file of Scarlet"""
    data = archive().read(path)
    if data is None:
        raise ValueError('Scarlet has no file ' + path)
    return data
