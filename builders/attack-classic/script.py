"""Sword's battle scripts: the records of a script with their conditions and parameters."""
import os
from pathlib import Path
import struct
import sys

_builders = Path(__file__).resolve().parents[1]
_before = sys.path[:]
sys.path += [str(_builders / 'sword-data'), str(_builders / 'particles/max')]
from bseq import Bseq  # noqa: E402
from show import COND, NAMES, fmt, words  # noqa: E402,F401
sys.path[:] = _before    # show.py puts its own folder first, where other modules have the names of ours

_loaded = {}


def folder():
    return Path(os.environ['ORRE_SWORD']) / 'bin/battle/waza/sequence'


def names():
    """every script the game has"""
    return sorted(p.stem for p in folder().glob('*.bseq'))


def load(name):
    """a script by its name ('ew053'): .frames (60 a second) and .records (start end group opts idx params)"""
    if name not in _loaded:
        file = folder() / (name + '.bseq')
        _loaded[name] = Bseq(file.read_bytes(), file.name)
    return _loaded[name]


def cstr(b):
    return b.split(b'\0', 1)[0].decode('latin1')


def cond(record):
    """{name: value} of the conditions a record is played under"""
    return {COND.get(i, 'c%d' % i): v for i, v in enumerate(record.opts) if v}


def ints(record, word, n):
    return struct.unpack_from('<%di' % n, record.params, 4 * word)


def floats(record, word, n):
    return list(struct.unpack_from('<%df' % n, record.params, 4 * word))


def stem(record):
    """the name of the file that an effect (c95) or a model (c120) comes from, without folder and ending"""
    return cstr(record.params[:256]).rsplit('/', 1)[1].rsplit('.', 1)[0]


def effects(name):
    """the effects a script starts: [{pack, group, conditions, frames}]"""
    return [dict(pack=stem(r), group=r.group, conditions=cond(r), frames=[r.start, r.end])
            for r in load(name).records if r.idx == 95]
