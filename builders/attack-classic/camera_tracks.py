"""The cameras of the older moves in the pack's form (three rows a tick), for a target of normal size and for a giant one."""
from pathlib import Path
import struct
import sys

import script

sys.path.append(str(Path(__file__).resolve().parents[1] / 'particles'))
import cameras  # noqa: E402

COMMANDS = (47, 48, 50, 51, 57, 58)
FILE = 59
DEGREES = 57.29578


def camera_file(path):
    """a camera animation: its places, one a tick (metres, from the joint it hangs on), and its lens in degrees"""
    folder = script.folder().parent / 'camera'
    d = (folder / path).read_bytes()
    for at in range(0, len(d) - 8, 4):               # the first list of vectors: a count, then as many places
        n = struct.unpack_from('<I', d, at)[0]
        if 30 < n < 2000 and at + 4 + 12 * n <= len(d):
            places = [struct.unpack_from('<3f', d, at + 4 + 12 * i) for i in range(n)]
            if all(abs(x) < 100 for p in places for x in p):
                break
    else:
        raise ValueError('No places in the camera file ' + path)
    c = (folder / path.replace('.gfbcama', '.gfbcam')).read_bytes()
    numbers = [struct.unpack_from('<f', c, i)[0] for i in range(0, len(c) - 3, 4)]
    lens = next(x * DEGREES for x in numbers if .2 < x < 1.6 and abs(x * DEGREES - round(x * DEGREES)) < .01)
    return places, lens


def glides(start, path):
    """a camera animation as camera commands (c50), one glide every 8 ticks until it stands still"""
    places, lens = camera_file(path)
    last = next(i for i, p in enumerate(places)
                if all(max(abs(x - y) for x, y in zip(p, q)) < .02 for q in places[i:]))
    for i in [0, *range(8, last, 8), last]:
        eye = [float('%.2f' % (100 * x)) for x in places[i]]
        yield start + max(0, i - 8), start + i, 50, (0., 15., *eye, 0., 0., 0., float('%g' % lens), 100., 0., 1., 0., 0., 0.,
                                                     1., 1., 1., 1., 1., 1.)


def events(parts, size, choice):
    """[(start, end, command, parameters)] of a key's camera; the parameters as exact as the text form of a script"""
    out = []
    for name, at in parts:
        for r in script.load(name).records:
            if r.idx not in (*COMMANDS, FILE) or not choice.want(r, size, name):
                continue
            if r.idx == FILE:
                path = next(s for s in script.fmt(r.params).split() if s.endswith('.gfbcama"')).strip('"')
                out += glides(r.start + at, path.split('/waza/camera/')[1])
            else:
                out.append((r.start + at, r.end + at, r.idx, tuple(map(float, script.words(r.params)))))
    return sorted(out, key=lambda e: e[0])


def make(keys, choice):
    """(all tracks one behind the other, their index)"""
    blob, index = bytearray(), []
    for k in keys:
        for kind, size in ((2, 63), (3, 62)):
            found = events(k['parts'], size, choice)
            if found:
                data, rows = cameras._track(found)
                index.append(dict(key=k['key'], name='%s@%d' % (k['key'], size), kind=kind, off=len(blob),
                                  size=len(data), rows=rows))
                blob += data
    return bytes(blob), index
