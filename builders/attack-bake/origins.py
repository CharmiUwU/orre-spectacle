"""Where the newer moves (355 and up) come from: the game, the script, which of its conditional commands play, and what those say."""
import re

import choice
import entries
import places
import script

PARTNER = range(729, 742)                       # made for this game: they keep what the first edition gave them
CHARGE = (467, 553, 554, 566, 601, 669, 800)    # of two turns: the plain number is the attack, 10000 more the turn before it
LISTS = ('track', 'scale', 'turns', 'arcs', 'aims')
# The rule of the older moves, but with the view of a plain battle (c6 67). Two moves have their hit only in the version for several targets.
SEVERAL = {0: (4,)}
rule = choice.Rule({**choice.ALLOW, 6: (67,)}, {'ew691': SEVERAL, 'ew786': SEVERAL})
WAYS = {'move-756': ('c6', 67), 'move-811': ('c0', 7)}      # their other ways to play are sets of their own: those stay out
JOINTS = 24000                                  # numbers from here on: joints of a model that sets hang on at more than one of them


def number(key):
    """the number of an ordinary move's key, None for any other key"""
    return int(key[5:]) if re.fullmatch(r'move-\d+', key) else None


def is_scarlet(packs):
    """are these effect files Scarlet's or Legends: Z-A's? (theirs have four digits)"""
    return bool(packs) and re.match(r'ew\d{4}_', packs[0]) is not None


def script_name(key):
    n = number(key)
    return 'ew%03d' % (n % 10000) + ('_attack' if n in CHARGE else '')


def one_way(sets, condition, value):
    """only the sets and commands for this value of a condition, which is taken off them"""
    def holds(r):
        return r['conditions'].get(condition, value) == value

    def free(r):
        return dict(r, conditions={k: v for k, v in r['conditions'].items() if k != condition})
    return [dict(free(s), **{k: [free(r) for r in s[k] if holds(r)] for k in LISTS}) for s in sets if holds(s)]


def joints(sets):
    """{group of a model: {joint: number}} for the groups that sets hang on at more than one joint"""
    used = sorted({(int(t['ref']), t['node']) for s in sets for t in s['track'] if t['kind'] == 'model' and str(t['ref']).isdigit()})
    groups = [g for g, _ in used]
    out = {}
    for i, (group, node) in enumerate(x for x in used if groups.count(x[0]) > 1):
        out.setdefault(str(group), {})[node] = JOINTS + i
    return out


def places_of(key, notes):
    """the places of a newer move's sets as the file has them"""
    name = script_name(key)
    sets = [places.place(e, name) for e in script.effects(name)]
    if key in WAYS:
        sets = one_way(sets, *WAYS[key])
    return entries.build(key, name, sets, {key: joints(sets)}, lambda c: rule.ok(c, name), notes)
