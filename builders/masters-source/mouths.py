"""Slips in the files of five trainers that nobody sees while the mouth is shut."""
import re

import numpy as np

TEAL = np.array([.1825, .0112]), np.array([.2289, .0171])       # the lower teeth of 63_marshal in the picture: on the clothes' colour
WHITE = np.array([.2207, .4995]), np.array([.1729, .5054])      # the upper ones, end to end


def mend(p, name):
    if name in ('94_drake', '94_drake_ex'):
        lower_lip(p)
    if name in ('63_marshal', '63_marshal_ex'):
        lower_teeth(p)
    if name == '106_elesa_sygna_suit_ex':           # (its mouth has no picture; in the other outfits it is that of the body)
        next(m for m in p.materials if m.name == 'Mouth').texture = next(m for m in p.materials if m.name == 'Body').texture


def lower_lip(p):
    """The middle point of the lower lip, and the one of the mouth's hollow beside it, hang on the upper lip: a bright bar in the open
    mouth. The upper lip has points in the same place; what tells the two apart is that all around them hangs on the lower lip. They keep
    their shares and go over to its joints."""
    lower = {j: p.names.index(name.replace('Upper', 'Lower')) for j, name in enumerate(p.names) if re.fullmatch('[LR]?UpperLipA?', name)}
    up, down = ((np.isin(p.joints, list(joints)) * p.weights).sum(1) for joints in (lower, lower.values()))
    for m in p.materials:
        triangles = p.triangles(m)
        for i in np.unique(triangles[up[triangles] >= .75]):
            beside = np.setdiff1d(triangles[(triangles == i).any(1)], i)
            if (up[beside] <= down[beside]).all() and (down - up)[beside].sum() > 1:
                p.joints[i] = [lower.get(j, j) for j in p.joints[i]]


def lower_teeth(p):
    """the texture places of the lower teeth onto the white of the upper ones, corner to corner"""
    teeth = np.unique(p.triangles(next(m for m in p.materials if m.name == 'Mouth')))
    (first, last), (to, end), uvs = TEAL, WHITE, p.uvs[teeth]
    wrong = ((uvs > first - .0003) & (uvs < last + .0003)).all(1)
    p.uvs[teeth[wrong]] = to + (uvs[wrong] - first) * (end - to) / (last - first)
