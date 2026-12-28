"""Where a script has the two Pokemon at every tick.

The world of the scripts: centimetres from the middle of the field, +y up, +z to the user's side. A Pokemon's own axes have +z
toward the other one, so the user's are the world's turned half round."""
from entries import ease
from maxscript import GIANT, NORMAL, plays, rows, size
from script import floats, ints

USER, TARGET = 0, 1
HOME = {(USER, GIANT): 1660., (USER, NORMAL): 1660., (TARGET, GIANT): -1660., (TARGET, NORMAL): -220.}
# Sword's points of a body of common size, from its home in its own axes. Only for shares of a way, no place is written with them
BODY = {GIANT: {15: (0, 1000, 0), 5: (0, 1000, 700), 31: (0, 1000, 700), 30: (0, 1000, 700), 2: (0, 1500, 700), 6: (0, 1900, 200),
                8: (0, 1500, 900)},
        NORMAL: {15: (0, 60, 0), 5: (0, 60, 40), 31: (0, 60, 40), 30: (0, 60, 40), 2: (0, 90, 40), 6: (0, 100, 0), 8: (0, 90, 45)}}


def own(who, v):
    """a Pokemon's own axes to the world's, and back"""
    return [v[0], v[1], v[2]] if who == TARGET else [-v[0], v[1], -v[2]]


class Stage:
    def __init__(self, key, target):
        self.target = target
        self.moves = {USER: [], TARGET: []}
        for r in rows(key):
            if r.idx not in (2, 3, 5) or not plays(r, key) or size(r) not in (0, target):
                continue
            who = ints(r, 0, 1)[0]
            if who not in self.moves:
                continue
            if r.idx == 2:                      # to a place: from its home, in its own axes, or in the world
                home, turned, _, glide = ints(r, 4, 4)
                move = ('to', floats(r, 1, 3), (home, turned), glide, ints(r, 8, 3))
            elif r.idx == 3:                    # a share of the way to a place beside one of the two
                move = ('step', floats(r, 3, 3), (ints(r, 1, 1)[0], float(ints(r, 6, 1)[0])), ints(r, 11, 1)[0], ints(r, 12, 3))
            else:
                move = ('home', None, None, ints(r, 1, 1)[0], (1, 1, 1))
            self.moves[who].append((r.start, r.end, *move))

    def home(self, who):
        return [0., 0., HOME[who, self.target]]

    def at(self, who, tick):
        place = self.home(who)
        for first, last, what, v, how, glide, axes in self.moves[who]:
            if first > tick:
                break
            if what == 'home':
                goal = self.home(who)
            elif what == 'to':
                home, turned = how
                goal = own(who, v) if home or turned else list(v)
                if home:
                    goal = [x + y for x, y in zip(self.home(who), goal)]
            else:
                other, percent = how
                base = place if other == who else self.at(other, first)
                step = own(other if other in (USER, TARGET) else who, v)
                goal = [x + (y + z - x) * percent / 100. for x, y, z in zip(place, base, step)]
            done = 1. if tick >= last else ease(glide, (tick - first) / (last - first))
            place = [x + (y - x) * done if on else x for x, y, on in zip(place, goal, axes)]
        return place

    def point(self, who, point, tick):
        """a point of one of the two, roughly"""
        big = GIANT if who == USER or self.target == GIANT else NORMAL
        return [x + y for x, y in zip(self.at(who, tick), own(who, BODY[big].get(point, (0, 0, 0))))]
