"""The keys of the older moves (1 to 354) and the script or scripts that each plays.

move-N is the move's own animation; for the nine moves of two parts it is the strike (their `_attack` script).
move-(10000+N) plays when the game's animation turn is 0: the turn of preparation, Curse of a Ghost, Brick Break without a wall.
The other numbers are told apart by `when`; they never meet i*10000+N, the later hits of a move that hits more than once.
A key can join two scripts, one after the other: `parts` [[script, first frame], ...] (Explosion and Self-Destruct: the
blast, then the targets hit)."""
import re

import script

TWO = (19, 76, 91, 130, 143, 248, 291, 340, 353)
BLAST = (120, 153)
WEATHER = {2: ('_1_sun', 'sun'), 3: ('_2_ice', 'hail'), 4: ('_3_sand', 'sandstorm'), 5: ('_4_rain', 'rain')}
# scripts nobody plays: a part of the story, one without a picture, one for Max Guard's wall
UNUSED = ('_fog_on', '_back', '_barrierbreak_g')


def older():
    """the scripts of the moves 1 to 354"""
    return [s for s in script.names() if (m := re.fullmatch(r'ew(\d{3})(_[A-Za-z0-9_]+)?', s)) and int(m[1]) <= 354]


def make(moves):
    """the rows of keys.json; moves: dex.load()"""
    have, rows = set(older()), []

    def add(number, name, n, role, when, parts=None):
        parts = parts or [[name, 0]]
        missing = [s for s, _ in parts if s not in have]
        if missing:
            raise ValueError('The game has no script ' + missing[0])
        rows.append(dict(key='move-%d' % number, script=name, what=moves[n]['name'], national=n, id=n, row=number, role=role,
                         when=when, parts=parts, frames=max(a + script.load(s).frames for s, a in parts)))
    for n in range(1, 355):
        b = 'ew%03d' % n
        if b not in have:
            continue
        if n in TWO:
            add(n, b + '_attack', n, 'strike',
                'the turn of the strike (for 248 and 353: when the attack lands two turns later)')
            add(10000 + n, b, n, 'charge',
                'the turn of preparation (for 248 and 353: the turn the move is used); animation turn 0')
        elif n in BLAST:
            add(n, b, n, 'whole', 'always', [[b, 0], [b + '_bomb', script.load(b).frames]])
        elif n == 174:
            add(n, b, n, 'whole', 'the user is not a Ghost (stat changes); animation turn 1')
            add(10000 + n, b + '_only_1', n, 'ghost', 'the user is a Ghost; animation turn 0')
        elif n == 280:
            add(n, b + '_barrierbreak', n, 'wall', 'it breaks Reflect or Light Screen; animation turn 1')
            add(10000 + n, b, n, 'whole', 'no wall there; animation turn 0')
        else:
            add(n, b, n, 'whole', 'always' if n != 311 else 'no weather')
        if n == 311:
            for i, (suffix, name) in WEATHER.items():
                add(10000 * i + n, b + suffix, n, 'weather', 'weather: ' + name)
        if b + '_turn' in have:
            add(50000 + n, b + '_turn', n, 'turn', "the damage (or healing) at a turn's end")
        if n == 174:
            add(50000 + n, b + '_only_turn', n, 'turn', "the curse's damage at a turn's end")
        if n == 264:
            add(60000 + n, b + '_charge', n, 'focus', 'start of the turn: the user tightens its focus')
        if n == 343:
            add(60000 + n, b + '_only', n, 'item',
                'the version with the box (an item is taken): not known when the move starts, so spare')
        if n == 177:
            add(60000 + n, b + '_only', n, 'own',
                "the version for the move's own Pokemon (camera farther away, own sound): spare")
    left = [s for s in sorted(have - {s for r in rows for s, _ in r['parts']}) if not s.endswith(UNUSED)]
    if left or len({r['key'] for r in rows}) != len(rows):
        raise ValueError('Scripts of older moves that no key plays: ' + ' '.join(left))
    return rows
