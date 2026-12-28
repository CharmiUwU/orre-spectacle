"""The way of one set of particles or one model through a script: its commands worked out one after the other.

A place is kept for every axis on its own, because some commands set only one of them. What an axis counts from:
    ('world',)                      the middle of the field
    ('point', who, point)           a point of one of the two Pokemon
    ('joint', who, joint)           a joint of one of the two
    ('trainer', who, joint)         a joint of a trainer
    ('model', group, joint)         a joint of a model of the script
    ('ball', group, joint)          a joint of the entrance's two balls
    ('camera',)                     the lens: right, up, away from it"""
from entries import ease
from maxscript import EFFECT, OBJECT, plays, rows, size
from maxstage import TARGET, USER, Stage, own
from maxturns import matrix, turned
from script import cond, cstr, floats, ints, stem

WORLD, CAMERA = ('world',), ('camera',)
BODY_MIDDLE = 15
FIELD = 2                                       # `who` of the middle of the field
FACING = {USER: [0., 180., 0.], TARGET: [0., 0., 0.]}
STAND = 'cmn_locator'                           # a model of nothing, which sets hang on
AIMED, ONCE, OWN_TURN, TURN = 'aimed', 'once', 'own', 'turn'

# Joints of a Gigantamax body that our models do not have, in cm from the user's place in its own axes, measured on the script's
# own motion: [(from tick, x, y, z)]. The barrels of Cannonade; the first, the great one, moves
BARRELS = {'EffWideUse01': [(0, -76, 1826, 1546), (206, -76, 1826, 1546), (226, -78, 1979, 1353), (242, -206, 2129, 1191)],
           'EffWideUse02': [(0, 96, 2112, 1350)], 'EffWideUse03': [(0, -265, 1791, 1549)], 'EffWideUse04': [(0, 517, 1872, 1257)],
           'EffWideUse05': [(0, -204, 1295, 1646)], 'EffWideUse06': [(0, 561, 1381, 1419)], 'EffWideUse07': [(0, 233, 1089, 1665)]}
CANNONADE = ('gmax-cannonade', 'gmax-cannonade-shock')


def measured(key, joint):
    """the measured way of a joint, None for one that our models have"""
    return BARRELS.get(joint) if key in CANNONADE else None


def along(way, tick):
    last = way[0]
    for mark in way[1:]:
        if mark[0] <= tick:
            last = mark
        else:
            k = (tick - last[0]) / (mark[0] - last[0])
            return [x + (y - x) * k for x, y in zip(last[1:], mark[1:])]
    return list(last[1:])


class Place:
    """base and offset for every axis; along: it goes along with its base; sized: it takes the size of the ball it hangs on"""
    __slots__ = ('base', 'offset', 'along', 'sized')

    def __init__(self, base=WORLD, offset=(0., 0., 0.), along=0, sized=0):
        self.base, self.offset, self.along, self.sized = [base] * 3, list(offset), along, sized

    def copy(self):
        new = Place(offset=self.offset, along=self.along, sized=self.sized)
        new.base = list(self.base)
        return new

    def moved(self, step):
        """the same place, a step in the axes of what its z counts from further on"""
        new, base = self.copy(), self.base[2]
        if any(step):
            new.offset = [x + y for x, y in zip(new.offset, own(TARGET if base == WORLD else base[1], step))]
        return new


class Step:
    """from tick first to last to a place (None: it stays where it is). taken: the tick on which that place was looked up"""
    __slots__ = ('first', 'last', 'place', 'glide', 'ease', 'percent', 'taken')

    def __init__(self, first, last, place, glide=0, ease=0, percent=100., taken=None):
        self.first, self.last, self.place, self.glide, self.ease, self.percent = first, last, place, glide, ease, percent
        self.taken = first if taken is None else taken

    def moved(self, first, step):
        """the same from another tick on, a step aside"""
        return Step(first, self.last, self.place.moved(step), self.glide, self.ease, self.percent, self.taken)


class Way:
    """steps, turns (first, last, kind, angles, relative, ease), aims, arcs (first, last, numbers, from its stand?) and sizes"""
    def __init__(self):
        self.steps, self.turns, self.aims, self.arcs, self.sizes = [], [], [], [], []


def in_order(turns):
    """The turns in the order of time, on one tick those that come with a place first. A turn in absolute angles fixes a set: from
    then on no place turns it; a turn that is under way goes on when a place comes."""
    out, fixed = [], False
    for _, (first, last, kind, v, relative, glide) in sorted(enumerate(turns), key=lambda x: (x[1][0], x[1][2] != ONCE, x[0])):
        if kind == ONCE:
            if fixed or any(k == TURN and a < first < b for a, b, k, *_ in out):
                continue
            kind = TURN
        elif kind == TURN and not relative:
            fixed = True
        out.append((first, last, kind, v, relative, glide))
    return out


def facing(turns, tick):
    """how a set stands in the world at a tick, without its turn in its own axes"""
    now = [0., 0., 0.]
    for first, last, kind, v, relative, glide in in_order(turns):
        if first > tick:
            break
        if kind == TURN:
            k = 1. if tick >= last else ease(glide, (tick - first) / (last - first))
            goal = [x + y for x, y in zip(now, v)] if relative else list(v)
            now = [x + (y - x) * k for x, y in zip(now, goal)]
        elif kind == AIMED:
            now = [0., 180., 0.] if v[0] == TARGET else [0., 0., 0.]
    return now


class Script:
    """the rows of a key that play for one size of the target, and the ways of its sets and models"""
    def __init__(self, key, target):
        self.key, self.target, self.stage = key, target, Stage(key, target)
        self.rows = [r for r in rows(key) if plays(r, key) and size(r) in (0, target)]
        self.objects = [r for r in self.rows if r.idx == OBJECT]
        self.effects = [r for r in self.rows if r.idx == EFFECT]
        self.drawn = {r.group for r in self.objects if stem(r) != STAND}
        self.balls = key.startswith('entrance')     # its models are the two balls
        self.ways = {}

    def last_tick(self):
        return max(r.end for r in self.rows)

    # ---------------------------------------------------------------- the commands of one thing
    def commands(self, row, lowest, highest):
        """the commands for the set or model that begins with a row: those of its group in its time"""
        out = []
        for r in self.rows:
            if not lowest <= r.idx <= highest or r.group != row.group or not row.start <= r.start <= row.end:
                continue
            here = [x for x in (self.effects if row.idx == EFFECT else self.objects)
                    if x.group == row.group and x.start <= r.start <= x.end]
            if here and here[-1] is not row and max(x.start for x in here) > row.start:
                continue                        # a later one has taken the group over
            if any(k != 'target_size' and cond(row).get(k, v) != v for k, v in cond(r).items()):
                continue
            out.append(r)
        return out

    def early(self, row):
        """commands for a set that come one tick before it"""
        return [r for r in self.rows if 96 <= r.idx <= 119 and r.group == row.group and r.start == row.start - 1 and
                not any(x.group == row.group and x.start <= r.start <= x.end for x in self.effects if x is not row)]

    def effect_way(self, row):
        if id(row) not in self.ways:
            self.ways[id(row)] = Walk(self, row).run(self.early(row) + self.commands(row, 96, 119))
        return self.ways[id(row)]

    def object_way(self, row):
        if id(row) not in self.ways:
            self.ways[id(row)] = Walk(self, row).run(self.commands(row, 121, 155))
        return self.ways[id(row)]

    def neighbour(self, row):
        """the way of another set, to hang one on it"""
        if id(row) not in self.ways:
            self.ways[id(row)] = None           # (two sets that hang on each other)
            self.ways[id(row)] = Walk(self, row).run(self.commands(row, 96, 119))
        return self.ways[id(row)]

    @staticmethod
    def alive(things, group, tick):
        """the last one of these sets or models that has this group at a tick"""
        found = [x for x in things if x.group == group and x.start <= tick <= x.end]
        return found[-1] if found else None

    # ---------------------------------------------------------------- where a place is
    def world(self, place, tick, taken=None):
        """a place in the script's world, roughly: only for shares of a way"""
        now = tick if place.along or taken is None else taken
        out = []
        for k, base in enumerate(place.base):
            if base[0] == 'joint':
                way = measured(self.key, base[2])
                if way:
                    v = own(base[1], [x + y for x, y in zip(place.offset, along(way, now))])[k] + self.stage.at(base[1], now)[k]
                else:
                    v = own(base[1], place.offset)[k] + self.stage.point(base[1], BODY_MIDDLE, now)[k]
            else:
                v = place.offset[k] + (self.stage.point(base[1], base[2], now)[k] if base[0] == 'point' else 0.)
            out.append(v)
        return out

    def place_at(self, steps, tick):
        """(place at a tick, the tick it was taken at)"""
        now = taken = None
        for s in steps:
            if s.first > tick:
                break
            if s.glide and now is not None:
                k = (1. if tick >= s.last else ease(s.ease, (tick - s.first) / (s.last - s.first))) * s.percent / 100.
                if k >= .9999:
                    now, taken = s.place.copy(), s.taken
                elif now.base == s.place.base:
                    goal = s.place.copy()
                    goal.offset = [x + (y - x) * k for x, y in zip(now.offset, s.place.offset)]
                    now, taken = goal, s.taken
                else:                           # between two bases: worked out with a body of common size
                    a, b = self.world(now, tick, taken), self.world(s.place, tick, s.taken)
                    goal = s.place.copy()
                    goal.offset = [u + (x + (y - x) * k - z) for u, x, y, z in zip(s.place.offset, a, b, b)]
                    now, taken = goal, s.taken
            else:
                now, taken = s.place.copy(), s.taken
        return now, taken


class Walk:
    """one set or model on its way through its commands"""

    def __init__(self, script, row):
        self.script, self.row, self.model = script, row, row.idx == OBJECT
        self.out, self.place, self.hung = Way(), Place(), False

    def run(self, commands):
        for r in commands:
            if r.idx in MEANING:
                MEANING[r.idx](self, r)
        self.out.turns = in_order(self.out.turns)
        return self.out

    def go(self, r, place, glides=False, **more):
        """to a place, at once or as a glide; the first place of all has nothing to glide from"""
        glide = int(glides and r.end > r.start and bool(self.out.steps))
        self.out.steps.append(Step(r.start, r.end if glides else r.start, place, glide, **more))
        self.place = place

    def turn_once(self, tick, angles):
        """a turn that comes with a place"""
        self.out.turns.append((tick, tick, ONCE, angles, 0, 0))

    def let_go(self, tick):
        """no longer on its stand: what the stand does after this tick is not the set's any more"""
        if not self.hung:
            return
        self.hung, out = False, self.out
        now, _ = self.script.place_at(out.steps, tick)
        if now.along or any(s.first > tick or s.last > tick and s.glide for s in out.steps):
            out.steps = [s for s in out.steps if s.first <= tick and not (s.glide and s.last > tick)]
            now.along = 0
            out.steps.append(Step(tick, tick, now))
        self.place = now.copy()
        out.arcs = [(first, min(last, tick) if stand else last, v, stand) for first, last, v, stand in out.arcs]

    # ---------------------------------------------------------------- places
    def at_point(self, r):
        """at a point of one of the two, or a share of the way there"""
        fresh, percent, axes = not self.out.steps, float(ints(r, 5, 1)[0]), ints(r, 12, 3)
        who, point = ints(r, 0, 2)
        turns, along_, code = ints(r, 8, 1)[0], *ints(r, 10, 2)
        self.let_go(r.start)
        goal = self.place.copy()
        goal.along = along_ if any(axes) else goal.along
        v = own(who, floats(r, 2, 3)) if who in (USER, TARGET) else floats(r, 2, 3)
        for k in range(3):
            if axes[k]:
                goal.base[k], goal.offset[k] = WORLD if who == FIELD else ('point', who, point), v[k]
        part = abs(percent - 100) > .01
        if fresh and part:                      # no way before it: the share counts from the middle of the field, where a set is born
            whole = self.script.world(goal, r.start)
            for k in range(3):
                if axes[k]:
                    goal.offset[k] += (percent / 100. - 1) * whole[k]
            percent, part = 100., False
        if turns:
            self.turn_once(r.start, FACING.get(who, FACING[TARGET]))
        self.out.steps.append(Step(r.start, r.end, goal, int((r.end > r.start or part) and not fresh), code, percent))
        self.place = self.script.place_at(self.out.steps, r.end)[0] if part else goal

    def in_world(self, r):
        """in the world, before the camera, or a step from where it is"""
        fresh, v, relative = not self.out.steps, floats(r, 0, 3), ints(r, 3, 1)[0]
        own_axes, code, axes = (0, ints(r, 4, 1)[0], ints(r, 5, 3)) if self.model else (*ints(r, 4, 2), ints(r, 6, 3))
        self.let_go(r.start)
        goal, lens = self.place.copy(), self.place.base[0] == CAMERA
        if relative:
            if own_axes:
                v = turned(matrix(facing(self.out.turns, r.start)), v)
            if self.model and lens:             # away from the user's side: the script's camera stands behind him
                v[2] = -v[2]
            goal.offset = [x + y if on else x for x, y, on in zip(goal.offset, v, axes)]
        elif fresh and not self.model and ints(self.row, 66, 1)[0] == 1:
            goal.base, goal.offset = [CAMERA] * 3, v
        else:
            goal.offset = [y if on else x for x, y, on in zip(goal.offset, v, axes)]
            if not lens:
                goal.base = [WORLD if on else base for base, on in zip(goal.base, axes)]
        self.go(r, goal, True, ease=code)

    def on_model(self, r):
        """on another model: a ball of the entrance, one that is drawn, or a stand"""
        group, base = ints(r, 0, 1)[0], cstr(r.params[4:36])
        if self.script.balls and r.idx != 135:
            if group == -1:
                self.out.steps.append(Step(r.start, r.start, None))
            elif r.idx == 110:
                self.go(r, Place(('ball', group, base), floats(r, 12, 3), 1, ints(r, 11, 1)[0]), True)
                if ints(r, 10, 1)[0]:
                    self.turn_once(r.start, FACING[USER])
            else:
                self.go(r, Place(('ball', group, base), along=1), True, ease=ints(r, 9, 1)[0])
        elif group == -1:
            self.let_go(r.start)
        elif group in self.script.drawn:
            self.go(r, Place(('model', group, base)))
        else:
            stand = self.script.alive(self.script.objects, group, r.start)
            if stand is not None:
                self.on_stand(r, self.script.object_way(stand))

    def on_stand(self, r, way):
        """the way of a stand is its own from here on, a step aside"""
        out, step = self.out, floats(r, 12, 3) if r.idx == 110 else (0, 0, 0)
        if not out.steps and not any(step):
            out.steps = [s.moved(s.first, step) for s in way.steps]
        else:
            now, taken = self.script.place_at(way.steps, r.start)
            out.steps.append(Step(r.start, r.start, now.moved(step), taken=taken))
            if r.idx != 101:
                out.steps += [s.moved(max(r.start, s.first), step) for s in way.steps if s.last > r.start]
        self.place = out.steps[-1].place.copy()
        if r.idx == 135 or r.idx == 110 and ints(r, 10, 1)[0]:
            out.turns += way.turns
        elif r.idx == 110 and any(floats(r, 15, 3)):
            self.turn_once(r.start, floats(r, 15, 3))
        out.arcs += [(first, last, v, True) for first, last, v, _ in way.arcs]
        self.hung = True
        if r.idx == 101:                        # (only the place of this moment)
            self.let_go(r.start)

    def with_point(self, r):
        """along with a point of one of the two, or no longer"""
        on, who, point = ints(r, 0, 3)
        self.let_go(r.start)
        if on:
            self.go(r, Place(('point', who, point), own(who, floats(r, 3, 3)), 1, self.place.sized))
        else:
            self.stay(r, self.script.place_at(self.out.steps, r.start)[0] or self.place)

    def with_joint(self, r):
        """along with a joint of one of the two, or no longer"""
        on, who = ints(r, 0, 2)
        self.let_go(r.start)
        self.follow(r, on, ('joint', who, cstr(r.params[8:40])), floats(r, 10, 3))

    def with_trainer(self, r):
        """along with a joint of a trainer, or no longer"""
        on, who = ints(r, 0, 2)
        if on and ints(r, 11, 1)[0]:
            self.turn_once(r.start, FACING[USER])
        self.follow(r, on, ('trainer', who, cstr(r.params[8:40])), floats(r, 13, 3))

    def follow(self, r, on, base, offset):
        if on:
            self.go(r, Place(base, offset, 1, self.place.sized))
        else:
            self.stay(r, self.place)

    def stay(self, r, place):
        place = place.copy()
        place.along = 0
        self.go(r, place)

    def at_trainer(self, r):
        """where a joint of a trainer is now"""
        self.go(r, Place(('trainer', ints(r, 0, 1)[0], cstr(r.params[4:36])), floats(r, 9, 3), 0, self.place.sized), True)
        if ints(r, 12, 1)[0]:
            self.turn_once(r.start, FACING[USER])

    def at_set(self, r):
        """where another set is now"""
        other = self.script.alive(self.script.effects, ints(r, 0, 1)[0], r.start)
        way = other and self.script.neighbour(other)
        self.let_go(r.start)
        if way and way.steps:
            now, taken = self.script.place_at(way.steps, r.start)
            stands = facing(way.turns, r.start)
            now.offset = [x + y for x, y in zip(now.offset, turned(matrix(stands), floats(r, 1, 3)))]
            now.along = 0
            self.go(r, now, taken=taken)
            self.turn_once(r.start, stands)

    def at_lens(self, r):
        """before the lens: how far, and a step"""
        away, x, y, z = floats(r, 0, 4)
        self.go(r, Place(CAMERA, (x, y, away - z)))

    def model_at_lens(self, r):
        """before the lens: how far, to the right, up"""
        away, x, y = floats(r, 0, 3)
        self.let_go(r.start)
        self.go(r, Place(CAMERA, (x, y, away)))

    # ---------------------------------------------------------------- turns, aims, swings and sizes
    def turn(self, r):
        self.out.turns.append((r.start, r.end, TURN, floats(r, 0, 3), *ints(r, 3, 2)))

    def own_turn(self, r):
        self.out.turns.append((r.start, r.end, OWN_TURN, floats(r, 0, 3), *ints(r, 3, 2)))

    def aim(self, r):
        who, point, turn = ints(r, 0, 3)        # (the third one is a switch or a number of degrees)
        self.out.aims.append((r.start, who, point, float(turn) if turn in (0, 1) else floats(r, 2, 1)[0], *ints(r, 3, 2)))
        self.out.turns.append((r.start, r.start, AIMED, (who, point), 0, 0))

    def swing(self, r):
        self.out.arcs.append((r.start, r.end, (*floats(r, 0, 4), ints(r, 4, 1)[0]), False))

    def grow(self, r):
        self.out.sizes.append((r.start, r.end, floats(r, 0, 3), *ints(r, 3, 2)))


# the commands of a set and those of a model that say the same
MEANING = {98: Walk.in_world, 124: Walk.in_world, 99: Walk.at_point, 125: Walk.at_point, 101: Walk.on_model, 110: Walk.on_model,
           135: Walk.on_model, 102: Walk.at_trainer, 139: Walk.at_trainer, 103: Walk.at_set, 104: Walk.grow, 128: Walk.grow,
           105: Walk.turn, 129: Walk.turn, 106: Walk.aim, 130: Walk.aim, 108: Walk.own_turn, 132: Walk.own_turn, 111: Walk.with_point,
           136: Walk.with_point, 112: Walk.with_joint, 137: Walk.with_joint, 113: Walk.with_trainer, 115: Walk.at_lens,
           141: Walk.model_at_lens, 118: Walk.swing, 155: Walk.swing}
