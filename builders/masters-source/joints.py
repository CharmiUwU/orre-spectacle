"""The joints of a trainer by their names, which are the same in the whole collection."""
import re

import numpy as np

BODY = re.compile('[LR](Shoulder|Arm|ForeArm|Hand|Thigh|Leg|Foot|Toe)$|(Hips|Spine0|Spine1|Neck|Head)$')
CLOTH = re.compile('skir[tf]|coat|dress|hem|cloth|apron|robe|hakama|jac?ket|jaket|mant|cloak', re.I)
LEGS = re.compile('Hips|Spine0|Thigh|Leg')          # (what a cloth over the legs hangs on)


def is_cloth(name):
    """a joint of a skirt or a coat"""
    return bool(CLOTH.search(name)) and not re.search('hair', name, re.I) and not BODY.match(name)


def cloth_share(p):
    """how much of each point hangs on skirts and coats"""
    cloth = np.array([is_cloth(name) for name in p.names])
    return (cloth[p.joints] * p.weights).sum(1)
