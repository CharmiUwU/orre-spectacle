"""Sword camera tracks for ordinary moves, in DMXK's three-row format.

Read the local sequence/show.py text export. No database, environment mutation
or imports from another packer are required. Set SEQ to redirect the exports.
The first two rows retain the original A/B endpoints; the last six fields of
row 3 add cut timing, command, bank, event identity and an encoding marker.
"""
import math
from pathlib import Path
import re
import struct

SEQ = Path(__import__('os').environ['ORRE_SEQ'])
_MAGIC = 404.0
_CMD = re.compile(r'^\s*(\d+)-(\d+)\s+g\d+\s+(.*?)\s*c(47|48|50|51|57|58)\s+(?:camera_\S+\s+)?(.*)$')
_PAIR = re.compile(r'(\w+)=(\d+)')
_ROWS = struct.Struct('>24f')


def records(script, size):
    src = (Path(SEQ) / 'scripts' / (script + '.txt')).read_text()
    choices = {int(x) for x in re.findall(r'\bc0=(\d+)', src)}
    c0 = next((v for v in (1, 7, 6, 4, 2) if v in choices), 1)
    rec = []
    for line in src.splitlines():
        m = _CMD.match(line)
        if not m:
            continue
        cond = {k: int(v) for k, v in _PAIR.findall(m[3])}
        exact = {'side': 1, 'target_size': size, 'c0': c0, 'c6': 66, 'c5': 64, 'c12': 61}
        if any(cond.get(k, v) != v for k, v in exact.items()) or cond.get('c8', 100) not in (100, 102):
            continue
        if cond.get('c23') is not None:
            use173 = re.search(r'target_size=%d,c23=173|c23=173,target_size=%d' % (size,size), src)
            if cond['c23'] != (173 if use173 else 170 if size == 63 else 172):
                continue
        data = re.sub(r'\b0\*(\d+)', lambda t: '0 ' * int(t[1]), m[5])
        values = tuple(float(x) for x in data.split())
        rec.append((int(m[1]), int(m[2]), int(m[4]), values))
    return sorted(rec, key=lambda e: e[0])


def _curve(family, t):
    if family == 0:
        return 1 - math.cos(t * math.pi / 2)
    if family < 5:
        return t ** (family + 1)
    if family == 5:
        return 2.0 ** (10 * (t - 1)) if t else 0.0
    if family == 6:
        return 1 - math.sqrt(max(0, 1 - t * t))
    if family == 7:
        return t * t * (2.70158 * t - 1.70158)
    return t * t * (3 - 2*t)


def ease(code, t):
    if code <= 0 or code > 33 or t == 0 or t == 1:
        return t
    fam, kind = divmod(int(code) - 1, 3)
    if kind == 0:
        return _curve(fam, t)
    if kind == 1:
        return 1 - _curve(fam, 1-t)
    if t < .5:
        return _curve(fam, 2*t) * .5
    return 1 - _curve(fam, 2-2*t) * .5


def _track(events):
    keys, shakes, banks = [], [], []
    lens = 40.0
    for a, b, kind, p in events:
        if kind == 57:
            shakes.append((a, b, p[0], p[1], max(1, p[2])))
            continue
        if kind == 58:
            banks.append((a, b, p[0], p[4]))
            continue
        if kind == 50:
            who, axis, value, e = int(p[0])*64 + int(p[1]), p[2:8], p[8], p[14]
        elif kind == 47:  # world, or relative to the preceding camera
            who, axis, value, e = 128 + int(bool(p[8])), p[:6], p[6], p[7]
        else:  # c51's 2 is a fixed view of a side, framed on the target here.
            who, axis, value = 64 if p[0] else 0, p[1:7], p[7]
            e = p[10] if kind == 51 else p[8]
        prev_lens = lens
        if value > 1:
            lens = value
        keys.append((a, b, kind, who, axis, e, prev_lens, lens))
    n = max([b for a, b, *_ in events] + [0]) + 1
    dest = bytearray(n * _ROWS.size)
    zero = (0.0,)*6
    j = -1
    for f in range(n):
        while j+1 < len(keys) and keys[j+1][0] <= f:
            j += 1
        if j < 0:
            a = b = -1
            kind, t, lens, ca, cb, A, B = 0, 0, 40, 192, 192, zero, zero
        else:
            a, b, kind, cb, B, e, start, end = keys[j]
            ca, A = keys[j-1][3:5] if j else (192, zero)
            t = ease(e, (f-a)/(b-a)) if f < b else 1.0
            lens = start + (end-start)*t
        sx = sy = bank = 0.0
        for sa, sb, ax, ay, per in shakes:
            if sa <= f < sb:
                fade = min(1.0, (sb-f)/max(1.0, (sb-sa)/3))
                phase = 2*math.pi*(f-sa)/per
                sx += ax * math.sin(phase) * fade
                sy += ay * math.sin(phase*1.37 + 1.1) * fade
        for ba, bb, deg, e0 in banks:
            if f >= ba:
                bank += (deg-bank) * (ease(e0, (f-ba)/(bb-ba)) if f < bb else 1)
        _ROWS.pack_into(dest, _ROWS.size*f, *A, lens, t, *B, ca, cb, sx, sy, a, b, kind, bank, j, _MAGIC)
    return bytes(dest), 3*n


def move_cams(key, script):
    out = []
    for kind, size in ((2, 63), (3, 62)):
        events = records(script, size)
        if events:
            data, count = _track(events)
            out.append((f'{key}@{size}', data, count, kind))
    return out
