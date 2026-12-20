"""mscript.py: Sword's battle scripts as records for the move-model work (reads dynamax/sequence/tools/bseq.py, read-only).

rec = {'a', 'b', 'g', 'cond' {name: value}, 'c' (command row), 'raw' (param bytes)}; helpers u(rec, i), s(rec, i),
f(rec, i) (word i as u32 / s32 / f32), text(rec) (the first string)."""
import json
import os
import re
import struct
import sys

SEQ = os.path.join(os.environ['ORRE_RUN'],'sequence')
sys.path.insert(0,os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(__file__))), 'sword-data'))
from bseq import Bseq  # noqa: E402

COND = {1: 'side', 4: 'target_size', 9: 'land', 25: 'stadium', 27: 'variant', 30: 'trainer'}
_cache = {}


def load(script):
    if script not in _cache:
        b = Bseq(open(os.path.join(os.environ['ORRE_SWORD'],'bin/battle/waza/sequence',script+'.bseq'),'rb').read(),script+'.bseq')
        out = []
        for r in b.records:
            cond = {}
            for k, v in enumerate(r.opts):
                if v:
                    cond[COND.get(k, 'c%d' % k)] = v
            out.append({'a': r.start, 'b': r.end, 'g': r.group, 'cond': cond, 'c': r.idx, 'raw': bytes(r.params)})
        _cache[script] = (b.frames, out)
    return _cache[script]


def u(r, i):
    return struct.unpack_from('<I', r['raw'], 4 * i)[0] if 4 * i + 4 <= len(r['raw']) else 0


def s(r, i):
    return struct.unpack_from('<i', r['raw'], 4 * i)[0] if 4 * i + 4 <= len(r['raw']) else 0


def f(r, i):
    return struct.unpack_from('<f', r['raw'], 4 * i)[0] if 4 * i + 4 <= len(r['raw']) else 0.0


def num(r, i):
    """word i as the script printer shows it: a float when it looks like one, else an integer"""
    v = u(r, i)
    x = f(r, i)
    if v == 0:
        return 0
    if 0x00800000 <= (v & 0x7fffffff) < 0x7f800000 and 1e-5 < abs(x) < 1e7 and v >= 0x01000000:
        return x
    return v - (1 << 32) if v > 0x7fffffff else v


def text(r, start=0):
    m = re.search(rb'[\x20-\x7e]{3,}\x00', r['raw'][start:])
    return m.group(0)[:-1].decode() if m else None


def strings(r):
    return [m.group(0)[:-1].decode() for m in re.finditer(rb'[\x20-\x7e]{3,}\x00', r['raw'])]


def words_after_text(r, n):
    """n words after the first string (4-aligned)"""
    m = re.search(rb'[\x20-\x7e]{3,}\x00', r['raw'])
    if not m:
        return [num(r, i) for i in range(n)]
    at = m.end()
    at += (-at) % 4
    return [num({'raw': r['raw'][at:]}, i) for i in range(n)]


def key_scripts():
    E = json.load(open(SEQ + '/EFFECTS.json'))['keys']
    return {k: v['script'] for k, v in E.items()}
