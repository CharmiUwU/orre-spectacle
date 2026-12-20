"""Bake one delivery step into effects/deliver/ and record it in effects/deliver/DONE.json.

  deliver.py STEP KEY [KEY...]

writes deliver/dynamax-ptcl-STEP.bin (+ .json bake info), deliver/placements-STEP.json and updates DONE.json.
Placements are copied from sequence/EFFECTS.json (script frames, 60 fps) into the plain form of SPEC section 4;
every Sword command of the set's group is kept as well ("commands") so nothing is lost in the translation.
"""
import json
import os
import re
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
import scene  # noqa: E402


ROOT = os.environ['ORRE_FX']
OUT = os.path.join(ROOT, 'deliver')


def nums(params):
    return [x for x in scene.parse_params(params) if not isinstance(x, str)]


def strs(params):
    return [x for x in scene.parse_params(params) if isinstance(x, str)]


def anchor_entry(L, script):
    """one placement command of the script -> the anchor form of SPEC 4"""
    nm, n, s = L['cmd'], nums(L['params']), strs(L['params'])
    e = {'from': L['a'], 'to': L['b'], 'cmd': nm, 'conditions': L['cond'], 'offset': [0.0, 0.0, 0.0],
         'node': None, 'side_param': None, 'ref': None}
    if nm == 'c110':
        w = n[0] if n else 0
        if w == -1:
            e.update(kind='release')
        elif w > 1 and int(w) in scene.model_groups(script):
            e.update(kind='model', ref=int(w), node=s[0] if s else None)
        else:
            e.update(kind='pokemon', node=s[0] if s else 'Waist', side_param=w)
    elif nm == 'c113':
        e.update(kind='trainer', node=s[0] if s else 'RHand', side_param=n[0] if n else None)
    elif nm in ('c101', 'c102'):
        e.update(kind='locator', node=s[0] if s else 'loc_ob_ball', side_param=n[0] if n else None)
    elif nm == 'c99':
        e.update(kind='ground', node='point %d' % int(n[1]) if len(n) > 1 else None,
                 offset=[float(x) for x in n[2:5]] if len(n) >= 5 else [0.0, 0.0, 0.0],
                 side_param=n[0] if n else None, move=(L['b'] > L['a']))
    elif nm == 'c98':   # 'offset' on the current anchor; turned into 'camera' when the set has no anchor before it
        e.update(kind='offset', offset=[float(x) for x in n[:3]] if len(n) >= 3 else [0.0, 0.0, 0.0])
    elif nm == 'c103':
        e.update(kind='group', ref=int(n[0]) if n else None)
    e['raw'] = L['params']
    return e


def placement(pr, stopmap, script):
    a, b = pr['frames']
    cmds = [L for L in scene.group_commands(script, pr) if scene.effect_cmd(L)]
    track = [anchor_entry(L, script) for L in cmds if L['cmd'] in scene.PLACE_CMDS]
    for i, e in enumerate(track):
        if e['kind'] == 'offset' and not any(x['kind'] != 'offset' and x['from'] <= e['from'] for x in track[:i]):
            e['kind'] = 'camera'
    first = [e for e in track if e['from'] == min(x['from'] for x in track)] if track else []
    anchor = {k: first[0][k] for k in ('kind', 'node', 'offset', 'side_param', 'ref')} if first else \
        {'kind': 'ground', 'node': None, 'offset': [0.0, 0.0, 0.0], 'side_param': None, 'ref': None}
    scale, rot = [], [0.0, 0.0, 0.0]
    for L in cmds:
        if L['cmd'] == 'c104':
            p = scene.parse_params(L['params'])
            if any(isinstance(x, str) for x in p[:3]):
                scale.append({'from': L['a'], 'to': L['b'], 'xyz': None, 'raw': L['params'],
                              'conditions': L['cond'], 'note': 'scale given by a script variable (not read)'})
            else:
                scale.append({'from': L['a'], 'to': L['b'], 'xyz': [float(x) for x in p[:3]],
                              'conditions': L['cond']})
        elif L['cmd'] == 'c105':
            rot = [float(x) for x in nums(L['params'])[:3]]
    stopf = [x for x in stopmap.get(pr['group'], []) if a < x <= b]
    return {'pack': pr['pack'], 'start': a, 'end': b, 'stop': min(stopf) if stopf else None,
            'group': pr['group'], 'conditions': pr.get('conditions') or {}, 'anchor': anchor, 'track': track,
            'scale': scale, 'rotate_deg': rot,
            'commands': [{'cmd': L['cmd'], 'name': L['name'], 'frames': [L['a'], L['b']], 'conditions': L['cond'],
                          'params': L['params']} for L in cmds]}
