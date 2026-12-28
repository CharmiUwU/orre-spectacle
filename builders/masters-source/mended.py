"""A trainer's model as it is drawn: read from the collection, with everything mended that is wrong or in the way in a battle."""
import json
from pathlib import Path

import gowns
import hanging
import layers
from lists import model
import mouths
import normals
from parts import KEPT
from pmx import PMX
from relight import relight
from softlight import lender
import things
from tools.common import require

SPOILED = json.loads((Path(__file__).parent / 'normals.json').read_text())      # (trainer: those with sound normals for the same mesh)


def read(ctx, name):
    p = shaped(ctx, name)
    if lender(name):
        relight(p, name, lambda other: shaped(ctx, other))
    mouths.mend(p, name)
    return p


def shaped(ctx, name):
    """the model with sound normals, and with everything in a place where it can be moved"""
    p = PMX(model(ctx, name))
    require(KEPT <= set(p.names), f'"{p.path.name}" has not the joints of a trainer of Pokemon Masters EX.')
    p.gown, p.slim, p.light = gowns.DEPTH.get(name, 0), {}, {}
    if name in SPOILED:
        normals.mend(p, [PMX(model(ctx, other)) for other in SPOILED[name]])
    things.arrange(p)
    hanging.line_up(p)
    hanging.hang_down(p)
    if p.gown:
        gowns.seat(p)
        p.slim = gowns.slim(p)
        gowns.stumps(p)
        layers.apart(p)
        layers.covered(p)
    return p


def folders(ctx, name):
    """the folders of the collection that a trainer is made from: its own, and those of the trainers that lend it normals"""
    names = [name, lender(name) or name]
    names += [other for each in names for other in SPOILED.get(each, ())]
    return [model(ctx, each).parent for each in dict.fromkeys(names)]
