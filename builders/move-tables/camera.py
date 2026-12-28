"""Sword's camera commands of the moves as the table that host/move_camera_play.inc plays (host/move_camera_keys.inc).

Sword's lane is 440 cm long, XD's two or three times that, so a place of the script is not taken as it is: a view that shows both Pokemon is
handed on as the side it is seen from, a view of one as a place beside that one, the rest as places in the field or as what they do to the view
before them. camera.json holds the own choices and corrections, each with its reason."""
import json
import math
import os
from pathlib import Path
import re
import struct
from typing import NamedTuple

import scripts as source
from views import GAP, HEIGHTS, field, pose_at, seen, view

HERE = Path(__file__).resolve().parent
BOTH, BODY, SHIFT, PLACE, TURN = range(5)
KINDS = ('MVK_BOTH', 'MVK_BODY', 'MVK_SHIFT', 'MVK_PLACE', 'MVK_TURN')
STILL, AWAY, LANE, HOME, HEAD, UP, PASS, FOLLOW = 1, 2, 4, 8, 16, 32, 64, 128
CAMERA = (47, 48, 50, 51, 52, 53, 54, 56, 58)
ALL = 63                                    # all six numbers of eye and aim count
WORK = (2, 3, 7, 13, 14, 18, 32, 95, 120)   # commands that show something: steps, sizes, turns, shaking, effects, models


class Key(NamedTuple):
    start: int
    end: int
    kind: int
    who: int
    point: int
    ease: int
    flags: int
    axes: int
    lens: int
    size: int
    eye: tuple
    aim: tuple
    what: str


def plays(opts, rule=1, giant=False):
    """Whether a record plays when the player's Pokemon attacks an ordinary one. rule: 1 a single battle, 2 a double one."""
    if any(v for i, v in enumerate(opts) if i not in (0, 1, 4, 5, 6, 8, 12, 23)):
        raise ValueError('A camera command has a condition without a rule')
    kind, side, size, guard, whole, large = (opts[i] for i in (0, 1, 4, 5, 6, 8))
    return ((not kind or kind in (rule, 7) or kind == 4 and rule != 1) and side in (0, 1, 4) and size in (0, 63) and guard in (0, 65)
            and whole in (0, 66 if giant else 67) and large in (0, 101, 103) and opts[12] in (0, 61) and opts[23] in (0, 170))


def last_blow(hits):
    """the first of the last blows that follow each other within a quarter of a second"""
    if not hits:
        return -1
    first = hits[-1]
    for x in reversed(hits[:-1]):
        if first-x > 16:
            break
        first = x
    return first


def joined(cam):
    """the commands with two halves of one view, on the same ticks, made into one"""
    cam = list(cam)
    for i in range(len(cam)-1, 0, -1):
        p, q = cam[i-1], cam[i]
        if p[2] == q[2] == 50 and p[:2] == q[:2] and p[3][0] == q[3][0] and all(bool(x) != bool(y) for x, y in zip(p[3][15:21], q[3][15:21])):
            v = list(q[3])
            for j in range(6):
                if p[3][15+j]:
                    v[2+j] = p[3][2+j]
            v[15:21] = [1]*6
            cam[i-1:i+1] = [(q[0], q[1], 50, v)]
    return cam


def visible(keys):
    """the keys without those that no picture ever shows, because the next one is there on the same tick"""
    return [k for k, after in zip(keys, [*keys[1:], None])
            if not (after and after.start == after.end == k.start and after.axes == ALL and after.kind != SHIFT)]


def on_its_side(keys):
    """a view straight from behind names no side: it stays on the side of the view before it"""
    side, out = 0, []
    for k in keys:
        if k.kind == BOTH and any(k.eye):
            if k.eye[0] == 0 and side:
                k = k._replace(eye=(side, *k.eye[1:]))
            elif k.eye[0]:
                side = 1 if k.eye[0] > 0 else -1
        out.append(k)
    return out


def plain_lens(keys):
    """a lens of 0 after one of its own is 35 degrees again, not that one still"""
    lens, out = 0, []
    for k in keys:
        if k.kind != TURN:
            if k.lens > 0:
                lens = k.lens
            elif k.kind == BOTH and not k.eye[2]:
                lens = 0
            elif lens not in (0, 35):
                lens = 35
                k = k._replace(lens=35)
        out.append(k)
    return out


class Camera:
    def __init__(self, ctx, scripts):
        """reads the move table of the first edition for the lengths of the moves and who is in sight when"""
        os.environ.setdefault('ORRE_SEQ', ctx['work'])      # the reader of camera files asks for a folder, whichever
        from camera_tracks import glides
        self.scripts, self.glides = scripts, glides
        self.choice = json.loads((HERE/'camera.json').read_text())
        self.moves, self.sight, self.known = {}, {}, {}
        data = (Path(ctx['stages']['11g-ordinary'])/'moves-table-13.bin').read_bytes()
        n = struct.unpack_from('>I', data, 8)[0]
        for i in range(n):
            move, flags, _, frames, _, _, kind, game = struct.unpack_from('>HH16shhhBB', data, 16+32*i)
            self.moves[move] = dict(frames=frames, spread=flags & 1, self=flags & 2, kind=kind, sword=game == 1)
        at = 16+32*n
        for i in range(struct.unpack_from('>I', data, at)[0]):
            move, tick, who, shown = struct.unpack_from('>HhBB', data, at+4+8*i)
            self.sight.setdefault(move, []).append((tick, who, 0 if shown else 1))
        for m in scripts.older.values():
            kind = {'physical': 1, 'special': 2, 'status': 3}.get(m['user_motion']['kind'], 0)
            self.moves[m['national']] = dict(frames=m['frames'], spread=m['spread'], self=m['self'], kind=kind, sword=True)
            self.sight[m['national']] = [(tick, who, 0 if shown else 1) for tick, (who, shown) in m['hide']]

    def chosen(self, name, move):
        """the entries of a move in a part of camera.json, by the first and the last tick of the key"""
        return {(row[0], row[1]): row[2:] for row in self.choice[name].get(str(move), [])}

    def lines(self, name):
        """(first tick, last tick, command, conditions, numbers) of a script"""
        if name not in self.known:
            self.known[name] = rows = []
            for r in self.scripts.records(name, (0, 1, 4), 67):
                if r.idx == 59:             # a camera that Sword keeps as a file: a glide every eight ticks
                    path, = re.findall(rb'/waza/camera/([ -~]+\.gfbcama)\0', r.params)
                    rows += [(a, b, c, r.opts, list(v)) for a, b, c, v in self.glides(r.start, path.decode())]
                else:
                    rows.append((r.start, r.end, r.idx, r.opts, source.numbers(r) if r.idx in (*CAMERA, 2, 3, 18) else None))
        return self.known[name]

    def keys(self, name, rule=1, giant=False):
        """the camera commands that play, in the order they take hold: at one tick the battle's own view comes first"""
        found = [(a, b, c, v if c != 53 else [v[0] if v else 0., 0.])
                 for a, b, c, opts, v in self.lines(name) if c in CAMERA and plays(opts, rule, giant)]
        found.sort(key=lambda k: (k[0], k[2] == 53))
        found.sort(key=lambda k: (k[0], k[2] != 52))
        return [k for k in found if k[2] != 53 or k[0]]

    def out_of_sight(self, move, tick):
        """[user, target]: 1 for one that the script hides at this tick"""
        state = [0, 0]
        for t, who, hidden in sorted(self.sight.get(move, [])):
            if t <= tick and who < 2:
                state[who] = hidden
        return state

    def gone(self, move, a, b, who):
        return all(self.out_of_sight(move, f)[who] for f in range(a, max(a+1, b), 3))

    def table_of(self, move, rule=1, plain=False):
        """The keys of a move, its rolls, and when a view of both closes in on the target (tick, share of the height). plain: as the double
        battles' own table takes the script: a lens of 0 stays the one before it, and no view waits for one of the two (UP)."""
        row, name = self.moves[move], self.scripts.of(move)
        chosen = {k: self.chosen(k, move) for k, v in self.choice.items() if 'moves' not in v and k not in ('near', 'moved')}
        listed = {k: move in v['moves'] for k, v in self.choice.items() if 'moves' in v}
        # A lens of 0 is 35 degrees. The older moves keep the lens before it: their pictures were judged with that.
        newer = move % 10000 >= 355 and not plain
        played = self.keys(name, rule)
        found = [k for k in played if not ((k[0], k[1]) in chosen['drop'] and k[2] in (47, 50, 52)) and k[0] < row['frames'] and k[2] != 48]
        # c51 of side 2 is a place counted from the field's middle, as c47 names it
        cam = joined((a, b, 47, [*v[1:8], v[10], 0, *[1]*6]) if c == 51 and v[0] == 2 else (a, b, c, v) for a, b, c, v in found if c != 58)
        keys = on_its_side(visible(self.convert(move, cam, rule, 35. if newer and not listed['lens'] else 0, chosen, listed)))
        if not plain:
            keys = self.waiting(move, keys, chosen)
        keys = self.ending(move, keys)
        if newer:
            keys = plain_lens(keys)
        rolls, near = self.rolls(move, found, played, keys), self.near(move, keys)
        numbers = {(a, b): v for a, b, c, v in found if c in (50, 51)}
        return [q for k in keys for q in self.corrected(k, chosen, numbers.get(k[:2]), rule)], rolls, near

    def convert(self, move, cam, rule, zero, chosen, listed):
        """The camera commands of a move as keys, one after the other. zero: what a lens of 0 means (0: the one before it)"""
        row, moved = self.moves[move], self.choice['moved'].get(str(move))
        last = row['frames']
        out = []

        def put(kind, who, point, flags, lens, eye=(0, 0, 0), aim=(0, 0, 0), what='', size=100, axes=ALL):
            out.append(Key(a, b, kind, who, point, ease, flags, axes, lens, size, tuple(eye), tuple(aim), what))
        for i, (a, b, c, v) in enumerate(cam):
            until = cam[i+1][0] if i+1 < len(cam) else last
            at = {50: 14, 47: 7, 51: 10, 54: 4, 56: 1}.get(c, 0)
            ease = int(v[at]) if len(v) > at else 0
            eye, aim, fov = pose_at(cam[:i+1], max(a, b), rule != 1, zero)
            far = moved[1] if moved and c == 47 and not v[8] and a >= moved[0] else 0
            place = view(eye, aim, fov)
            user, target = seen(place, (0, 0, 0)), seen(place, (0, 0, GAP+far))
            no_user, no_target = self.gone(move, b, until, 0), self.gone(move, b, until, 1)
            both = user[0] >= .5 and target[0] >= .5 and user[1] < 1.6 and target[1] < 1.6 and not no_user and not no_target
            wide = v[{50: 8, 47: 6, 51: 7}[c]] if c in (47, 50, 51) else 0
            lens = int(wide) if wide > 1 else 0
            if c in (52, 53):
                put(BOTH, 0, 0, 0, 0, what='the battle view', size=72)
                continue
            if c == 54:
                if not out or out[-1].kind != BOTH:         # (a view of both is fitted to the two, from its own side)
                    put(TURN, 0, 0, 0, 0, (v[0], 0, 0), what='c54')
                continue
            if c == 56:
                who = int(v[0])
                if not (no_target if who else no_user):     # (else nobody is there to turn to)
                    q = pose_at(cam[:i], a, rule != 1, zero)[0]
                    put(BODY, who, 15, HOME, 0, (-q[0], q[1]-75, GAP-q[2]) if who else (q[0], q[1]-75, q[2]), what='c56')
                continue
            shown = 0 if no_user else user[0], 0 if no_target else target[0]        # whoever is out of sight does not count
            if c == 47 and not v[8] and not both:
                # an absolute place, and not for the two of them: of one, or of something in the field
                who = 1 if shown[1] >= .9 and shown[0] < .2 else 0 if shown[0] >= .9 and shown[1] < .2 else -1
                if who >= 0:
                    from_ = lambda q: (q[0], q[1], q[2]+GAP/2+far) if who else field(q)
                    put(BODY, who, 0, HOME, lens, from_(v[:3]), from_(v[3:6]), 'c47 of one')
                else:
                    if listed['wide']:
                        lens = round(math.degrees(2*math.atan(4/3*math.tan(math.radians(lens or zero or 30)/2))))
                    put(PLACE, 0, 0, 0, lens, (-v[0], v[1], -v[2]), (-v[3], v[4], -v[5]), 'c47 place')
                continue
            goes_round = c == 50 and i+1 < len(cam) and cam[i+1][2] == 54           # the camera goes round this one next
            if c == 47 and not v[8] or both and not (row['self'] and c == 50) and not goes_round:
                d = [eye[j]-aim[j] for j in range(3)]
                n = math.sqrt(sum(x*x for x in d)) or 1
                put(BOTH, 0, 0, 0, lens, [round(1000*x/n) for x in d], what='c%d both' % c,
                    size=max(42, min(80, round(100*max(user[1], target[1])))))
                continue
            if c == 47:
                if any(v[:6]):
                    put(SHIFT, 0, 0, 0, lens, (-v[0], v[1], -v[2]), (-v[3], v[4], -v[5]), 'c47 shift')
                else:
                    put(SHIFT, 0, 0, 0, lens, what='c47 lens')
                continue
            if c == 51:
                put(BODY, int(v[0] == 1), 0, HOME, lens, v[1:4], v[4:7], 'c51')
                continue
            if (a, b) in chosen['both']:
                b, ease = a, 0
                put(BOTH, 0, 0, 0, 0, what='both for the flight', size=72)
                continue
            who, point = int(v[0]), int(v[1])
            mine, other = (target[0], shown[0]) if who and not row['self'] else (user[0], shown[1])
            if mine < .2 and other >= .9 and not row['self'] and (a, b) not in chosen['look'] and all(v[15:21]) and \
                    not any(self.out_of_sight(move, q)[1-who] for q in range(a, b+1)):
                from_ = (lambda q: q) if who else (lambda q: (-q[0], q[1], GAP-q[2]))
                put(BODY, 1-who, 0, HOME, lens, from_(eye), from_(aim), 'c50 of the other')
                continue
            if (a, b) in chosen['look']:
                own = chosen['look'][a, b]
                v = [*v[:2], *own[0], *own[1], *v[8:]]
            flags = STILL if v[11] != 1 else 0          # 1: goes with the body; 0: stays where the body was as it began
            if (a, b) in chosen['ground']:
                flags = HOME
            flags |= PASS*((a, b) in chosen['pass']) | FOLLOW*((a, b) in chosen['follow']) | AWAY*((a, b) in chosen['leave'])
            axes = sum(int(v[15+j] != 0) << j for j in range(6))
            size = int(v[9]) if v[9] > 0 else 100
            if listed['head'] and (point in (4, 6, 7) or listed['body']):
                put(BODY, who, point, flags | HEAD, lens, v[2:5], v[5:8], 'c50 of the head', size, axes)
                continue
            y = HEIGHTS.get(point, 75)+v[6]
            g = [GAP-eye[2] if who else eye[2], eye[0], eye[1]-75]                  # from the body to the lens; the look
            h = [(aim[2]-eye[2])*(-1 if who else 1), aim[0]-eye[0], aim[1]-eye[1]]
            straight = (target if who else user)[0] >= .5 and \
                -sum(x*y for x, y in zip(g, h)) > .979*math.sqrt(sum(x*x for x in g)*sum(x*x for x in h) or 1) and \
                sum(x*x for x in h) < .09*sum(x*x for x in g)
            if straight and abs(v[7]) < 700 and not self.gone(move, a, until, who):
                pass
            elif abs(v[7]) >= 700 or (a, b) in chosen['along']:
                flags |= LANE | AWAY
            elif abs(v[5]) > 130 or abs(v[7]) > 130 or y > 235 or y < -60:
                flags |= AWAY
            elif self.gone(move, a, until, who):
                flags |= AWAY           # nobody there: the view is of what plays in its stead, in the source's own measure
            if axes:
                if (a, b) in chosen['arrive']:
                    a = b = chosen['arrive'][a, b][0]
                    ease = 0
                put(BODY, who, point, flags, lens, v[2:5], v[5:8], 'c50', size, axes)
        return out

    def waiting(self, move, keys, chosen):
        """marks the views past the body which wait for one of the two up there (UP): the script lifts it on these ticks"""
        lifts = [(a, b) for a, b, c, opts, v in self.lines(self.scripts.of(move)) if c in (2, 3) and plays(opts)
                 and len(v) > (4 if c == 3 else 2) and (v[4 if c == 3 else 2] >= 100 or c == 2 and v[2] <= -100)]
        ends = [k.start for k in keys[1:]]+[self.moves[move]['frames']]
        return [k._replace(flags=k.flags | UP) if k.kind == BODY and k.flags & AWAY and k[:2] not in chosen['leave'] and
                any(a <= max(until, k.end)+12 and b >= k.start-2 for a, b in lifts) else k for k, until in zip(keys, ends)]

    def ending(self, move, keys):
        """the keys with the end that XD's battle needs"""
        row, keep = self.moves[move], list(keys)
        last = row['frames']

        # the return to the battle's view at the end, with nothing more to come: one cut too many before the battle's own camera
        def quiet(tick):
            for s, e, c, opts, _ in self.lines(self.scripts.of(move)):
                if plays(opts) and (tick-3 <= s < last-6 and c in WORK or e > tick+4 and s < tick-3 and c in (3, 32, 13)):
                    return False
            return True
        if len(keep) > 1 and keep[-1].what == 'the battle view' and (quiet(keep[-1].start) or last-keep[-1].start < 24) and keep[-2].kind != PLACE:
            keep.pop()
            if len(keep) > 1 and keep[-1].kind == BOTH and keep[-2].kind == BODY and keep[-2].who == 1 and quiet(keep[-1].start):
                keep.pop()
        # whom the last view shows is gone for good, long before the end: both places again
        if keep and keep[-1].kind == BODY and not row['spread']:
            who = keep[-1].who
            gone = next((f for f in range(keep[-1].start, last) if all(self.out_of_sight(move, g)[who] for g in range(f, last))), last)
            if last-gone >= 25 and gone > keep[-1].end and not self.out_of_sight(move, gone)[1-who]:
                keep.append(Key(gone, gone, BOTH, 0, 0, 0, 0, ALL, 0, 72, (0, 0, 0), (0, 0, 0), 'its subject is gone'))
        return keep

    def corrected(self, k, chosen, v, rule):
        """a finished key with its own corrections (camera.json); v: the numbers of its command"""
        at = k[:2]
        if at in chosen['target'] and chosen['target'][at][1] >= rule:
            k = k._replace(kind=BODY, who=1, flags=HOME | AWAY*chosen['target'][at][0], size=100, eye=tuple(v[1:4]), aim=tuple(v[4:7]))
        if at in chosen['alone']:
            k = k._replace(kind=BODY, flags=STILL | AWAY, size=100, eye=tuple(v[2:5]), aim=tuple(v[5:8]))
        if at in chosen['raised']:
            up, = chosen['raised'][at]
            k = k._replace(flags=k.flags | AWAY, eye=(k.eye[0], k.eye[1]+up, k.eye[2]), aim=(k.aim[0], k.aim[1]+up, k.aim[2]))
        if at in chosen['place']:
            eye, aim, lens, ease = chosen['place'][at]
            k = k._replace(kind=PLACE, size=100, eye=tuple(eye), aim=tuple(aim), lens=lens, ease=ease)
        if at in chosen['walled']:
            k = k._replace(flags=HOME)
        if at in chosen['still']:
            k = k._replace(flags=STILL)
        if at in chosen['start']:
            k = k._replace(start=chosen['start'][at][0])
        yield k
        if at in chosen['closer'] and k.kind == BODY:
            start, end = chosen['closer'][at]
            yield k._replace(start=start, end=end, ease=3, what='closer')

    def rolls(self, move, found, played, keys):
        """(first tick, last tick, degrees, ease) of the camera's rolls (c58)"""
        rolls = [(a, b, int(round(v[0])), int(v[4]) if len(v) > 4 else 0) for a, b, c, v in found if c == 58]
        # The battle's view stands upright: a roll that is still on goes with it, or with the next key where it was taken out.
        for a, _, c, v in played:
            if c not in (52, 53) or a >= self.moves[move]['frames']-2:
                continue
            on = next((r[2] for r in reversed(rolls) if r[0] <= a), 0)
            if not on or any(r[0] == a or r[0] <= a <= r[1] and r[2] == 0 for r in rolls):
                continue
            following = [k for k in keys if k.start >= a]
            if self.played(move) and not following:
                continue                                                            # that return is not played
            start, end = following[0][:2] if following else (a, a)
            if not any(start >= r[0] > a for r in rolls):                           # (else another roll comes first)
                rolls.append((start, max(start, end), 0, int(v[0])))
                rolls.sort(key=lambda r: r[0])
        return [] if all(r[2] == 0 for r in rolls) else rolls

    def near(self, move, keys):
        """when a view of both closes in on the target, and to what part of the picture's height"""
        row = self.moves[move]
        if str(move) in self.choice['near']:
            return tuple(self.choice['near'][str(move)])
        tick = -1
        if row['kind'] in (1, 2) and not row['self']:
            tick = last_blow(sorted({a for a, _, c, opts, v in self.lines(self.scripts.of(move)) if c == 18 and plays(opts) and v[:2] == [1, 16]}))
        if tick >= 0:
            on = [k for k in keys if k.start <= tick]
            if on and on[-1].kind != BOTH:
                tick = -1
            elif row['kind'] == 1:
                tick += 10                  # a blow is seen landing from the view of both; a shot is met at the target
        return tick, 46

    def played(self, move):
        """whether a newer move plays by its script's camera at all"""
        return move in self.choice['battle']['moves'] or move in self.choice['script']['moves']

    def write(self, path):
        """(keys, plays, rolls): how many went into the table"""
        keys, moves, rolls, index, owners = [], [], [], {}, {}

        def put(rows, name):
            rows = tuple(rows)
            if rows not in index:
                index[rows] = len(keys)
                keys.extend(rows)
            owners.setdefault(index[rows], []).append(name)
            return index[rows]
        battle = self.choice['battle']['moves']
        for move in sorted(battle+self.choice['script']['moves'])+sorted(self.scripts.keys):
            one, two = self.table_of(move, 1), self.table_of(move, 2)
            moves.append((move, 0, put(one[0], str(move)), len(one[0]), *one[2]))
            if two[0] != one[0]:
                moves.append((move, 1, put(two[0], '%dd' % move), len(two[0]), *two[2]))
        for move in sorted(self.moves):
            if self.moves[move]['sword'] and self.scripts.of(move):
                rolls += [(move, *r) for r in self.table_of(move)[1]]

        def rows_of(table):
            line = '   '
            for row in table:
                text = ' {%s},' % ','.join(map(str, row))
                if len(line)+len(text) > 150:
                    yield line
                    line = '   '
                line += text
            yield line
        out = ["/* From Sword's battle scripts: the camera commands of the moves in mvc_plays, as they play without a giant.",
               ' * from, to, kind, who, point, ease, flags, axes, lens (0: as it was), share or size in hundredths, eye, aim. */',
               'static const MvcKey mvc_keys[] = {']
        for i, k in enumerate(keys):
            if i in owners:
                out.append('    /* '+' '.join(owners[i])+' */')
            eye, aim = ('{%s}' % ','.join(str(int(round(x))) for x in v) for v in (k.eye, k.aim))
            out.append('    {%d,%d,%s,%d,%d,%d,%d,%d,%d,%d,%s,%s},' % (*k[:2], KINDS[k.kind], *k[3:10], eye, aim))
        out += ['};', '/* move, 1 in double battles, first key, keys, the tick at which a view of both closes in on the target (-1 never), '
                'and to what part of the height */', 'static const MvcPlay mvc_plays[] = {', *rows_of(moves), '};',
                "/* the moves that Sword shows from the battle's own view, from the first tick to the last */",
                'static const u16 mvc_battles[] = { '+', '.join(map(str, battle))+' };',
                '/* move, from, to, degrees, ease (c58) */', 'static const MvcTurn mvc_turns[] = {', *rows_of(rolls), '};', '']
        Path(path).write_text('\n'.join(out))
        return len(keys), len(moves), len(rolls)
