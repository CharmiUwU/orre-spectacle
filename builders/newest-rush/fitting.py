"""The rush of a look that was converted once more, fitted into the finished look."""
from pathlib import Path
import struct

import graft
import halfturn
import hits

MODELS = 'model.pkx', 'model-shiny.pkx'
RUSHES = 3, 5                           # the sections of the second blow
USUAL = 14, 20                          # wind-up and hit of the rush, 30 frames a second: when the games' other blows strike


def settings(choices, name):
    """what rushes.json says about a look, for fit()"""
    return dict(moments=choices['moments'].get(name, USUAL), whole=name in choices['whole'], faint=name in choices['faint'],
                held=choices['held'].get(name, 2), bare=name in choices['bare'])


def timed(new, look, moments):
    """the converted look with the moments of the finished one, and those of the rush"""
    out = bytearray(new)
    first, count, _ = hits.layout(look)
    start = hits.layout(new)[0]
    for s in range(count):
        at = s * graft.SECTION + graft.MOMENTS
        two = struct.pack('>2I', *(2 * frame for frame in moments)) if s in RUSHES else look[first + at:first + at + 8]      # (60 a second)
        out[start + at:start + at + 8] = two
    return bytes(out)


def fit(models, folder, how):
    """the two models of a look with the rush; folder: where the converted ones are; how: settings(..)"""
    try:
        return [with_rush(look, (Path(folder) / name).read_bytes(), how) for look, name in zip(models, MODELS)]
    except Exception as error:
        raise ValueError('%s/%s cannot have the rush: %s' % (*Path(folder).parts[-2:], error)) from error


def with_rush(look, new, how):
    """one model; new: the same one, converted once more"""
    new = halfturn.even(timed(new, look, how['moments']))
    if how['whole']:
        return graft.faint(look, new) if how['faint'] else new
    return graft.graft(look, new, RUSHES, how['held'], how['bare'])
