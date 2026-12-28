"""A shot of a Z-Move ends with its cut.

The scripts play thirty pictures a second and the bank sixty, and the last picture of a range counts: what a script ends in the
picture of a cut stood in the next shot for some ticks (a sky behind the trainer, a cloth across his face), and what goes elsewhere
with a cut stood half way in the tick before it.  Ordinary moves stay as they are: there the egg or the ball still flies in after
the cut.
"""
import re
import struct
from types import SimpleNamespace

import numpy as np

import zbank
from zbank import u16, u32

ORDINARY = 10000                       # rows from here on are the openings of the signature Z-Moves and the ordinary moves
CUT = 1                                # flag of a camera's tick
SET, PLACE, SIZE, TURN = 12, 13, 14, 15                                 # kinds of events: a set of particles, and what moves it
SHOWN = 1                              # kind of action: a Pokemon is shown or hidden
HOLD = {(702, 'ez_2_eie_beam01')}      # its follower is not in the picture: it ends with its shot
SURROUNDINGS = re.compile('BG|bg|mount|sea|LocAll')
OPENING = 'ez_cmn_eff_BG', 0, 579, 582                                  # the common opening's stage: first and last tick, ticks in all
TRENCH = 638, 'ez_0_09_c03_bg15_st'    # it lies in the plane of the ground it is cut into


def trim(bank):
    rows = [r for r in zbank.rows(bank) if r[0] < ORDINARY]
    for r in rows:
        if r[9] >= 8:
            for who in (0, 1):
                half_pictures(*body(bank, r, who), set(cuts_of(bank, r)))
    seen = set()
    for r in rows:
        if r[4] in seen:
            continue
        seen.add(r[4])
        models, events = shown(bank, r[4])
        if not r[0]:
            keep_stage(bank, r[2], models, events)
            continue
        cuts = cuts_of(bank, r)
        end_models(bank, r, cuts, models)
        begin_models(bank, cuts, models)
        end_sets(bank, r[2], cuts, events)
        for m in models:
            if (r[0], m.name) == TRENCH:
                struct.pack_into('>f', bank, m.at + 16, .5)
        bodies = [body(bank, w, who) for w in rows if w[4] == r[4] for who in (0, 1)]
        for c in cuts:
            for way, form in bodies:
                for values, limit in ((way, [4] * 4), (form, [.03] * 3 + [4] * 2)):
                    if 4 <= c < len(values) and half_way(values[c - 3:c + 1].astype(float), np.array(limit)):
                        values[c - 1] = values[c - 2]
            for way, form in bodies:
                if 8 <= c < len(way) - 8:
                    go_with_cut(way, form, c, cuts)
            for w in rows:
                if w[4] == r[4]:
                    show_with_cut(bank, w, c, cuts)
            hold_sets(bank, c, events)


def cuts_of(bank, r):
    return [k for k in range(1, r[7]) if u16(bank, r[6] + 32 * k + 2) & CUT]


def body(bank, r, who):
    """Views of the bank: (x y z and turn, three sizes and two tilts) at every tick, of the user (0) or the target (1)."""
    return (np.ndarray((r[9], 4), '>f4', bank, r[8] + 16 * who, (32, 4)),
            np.ndarray((r[13], 5), '>f4', bank, r[12] + 20 * who, (64, 4)))


def shown(bank, at):
    """(the models of an effect with their part's name, first and last tick; the offsets of its events)"""
    t = at + u32(bank, at + u32(bank, at + 0x1C) + 12)
    models = []
    for k in range(u16(bank, t)):
        o = at + u32(bank, t + 4) + 32 * k
        part, first, last = struct.unpack_from('>3H', bank, o)
        p = at + u32(bank, at + u32(bank, at + 12) + 4 * part)
        name = bytes(bank[p:p + 32]).split(b'\0')[0].decode('latin1')
        models.append(SimpleNamespace(at=o, name=name, first=first, last=last,
                                      surrounds=bank[o + 10] in (8, 13) or bool(SURROUNDINGS.search(name))))
    return models, [at + u32(bank, t + 8) + 48 * k for k in range(u16(bank, t + 2))]


def keep_stage(bank, ticks, models, events):
    """The common opening's stage stays to its last tick, as that of all the others does.  The script takes it away one picture
    before its end, and here the game's own view follows, not the move."""
    stage = models[0]
    if (stage.name, stage.first, stage.last, ticks) != OPENING:
        raise ValueError('The common opening is not as expected')
    struct.pack_into('>H', bank, stage.at + 4, ticks - 1)
    for e in events:
        first, last, kind = struct.unpack_from('>2HB', bank, e)
        if kind in (2, 241) and first == 580:
            struct.pack_into('>2H', bank, e, ticks, ticks)
        elif kind == SET and last == 580:
            struct.pack_into('>H', bank, e + 2, ticks - 1)


def covered(models, model, tick, before):
    """whether another surrounding is there at this tick, one that begins before this one (or ends after it)"""
    return any(w is not model and w.surrounds and w.first <= tick <= w.last
               and (w.first < model.first if before else w.last > model.last) for w in models)


def end_models(bank, r, cuts, models):
    """A model whose last tick lies up to 6 ticks past a cut ends in the tick before the cut.  What began less than 8 ticks before
    it belongs to the new shot; and where a model of the same name (its numbers aside) takes over in the first ticks of the new
    shot, the old one stays up to that tick, as the script has it.  There is never a tick without a surrounding."""
    def stem(name):
        return re.sub(r'\d', '', name)

    begins = [(stem(m.name), m.first) for m in models]
    for m in models:
        last = m.last
        for c in cuts:
            if not c <= last <= c + 5 or m.first > c - 8 or last >= r[2] - 1:
                continue
            follows = [first for name, first in begins if name == stem(m.name) and c < first <= last + 1]
            new = (max(follows) if follows and (r[0], m.name) not in HOLD else c) - 1
            while m.surrounds and new < last and not covered(models, m, new + 1, False):
                new += 1
            if new < last:
                m.last = new
                struct.pack_into('>H', bank, m.at + 4, new)


def begin_models(bank, cuts, models):
    """A model that begins one or two ticks before a cut and goes on after it begins with the cut; its motion keeps its own clock."""
    for m in models:
        first = m.first
        for c in cuts:
            if (c >= 8 and c - 2 <= first < c and m.last >= c + 8
                    and (not m.surrounds or all(covered(models, m, t, True) for t in range(first, c)))):
                m.first = c
                struct.pack_into('>H', bank, m.at + 2, c)


def end_sets(bank, ticks, cuts, events):
    """Sets of particles end with their shot as models do; their last word counts one tick more."""
    for e in events:
        first, last, kind = struct.unpack_from('>2HB', bank, e)
        c = next((c for c in cuts if c <= last <= c + 4 and first <= c - 8), None)
        if kind == SET and c is not None and last < ticks - 2:
            struct.pack_into('>H', bank, e + 2, c - 2)


def half_way(v, limit):
    """whether the third of four values stands between the second and the fourth, and the first two are close together"""
    far = np.abs(v[3] - v[1])
    return bool(((far > limit) & (np.abs(v[2] - (v[1] + v[3]) / 2) < .15 * far)
                 & (np.abs(v[1] - v[0]) * 2.5 < np.abs(v[2] - v[1]))).any())


def go_with_cut(way, form, c, cuts):
    """A body that goes to its next place one picture of the script before a cut, or one after it, goes with the cut."""
    span = slice(c - 8, c + 9)
    x = np.hstack([way[span], form[span] if len(form) else np.tile([1., 1, 1, 0, 0], (17, 1))]).astype(float)
    steps = np.linalg.norm(np.diff(x[:, :3], axis=0), axis=1)           # step k leads from tick c - 8 + k to the next

    def goes(k):
        return steps[k - 1] > max(30., 6 * np.median([steps[j - 1] for j in range(k - 3, k + 4) if j != k and 0 <= j - 1 < 16]))

    def even(step):
        return step if np.linalg.norm(step[:3]) < 60 and np.abs(step[3:]).max() < 20 else 0 * step

    def put(k, v):
        way[c - 8 + k] = v[:4]
        if len(form):
            form[c - 8 + k] = v[4:]

    early = next((k for k in (5, 6, 7) if c - 8 + k not in cuts and goes(k)), None)
    if early:
        step = even(x[early - 1] - x[early - 2])
        for k in range(early, 8):
            put(k, x[early - 1] + step * (k - early + 1))
    late = next((k for k in (11, 10, 9) if c - 8 + k not in cuts and goes(k)), None)
    if late:
        step = even(x[late + 1] - x[late])
        for k in range(8, late):
            put(k, x[late] - step * (late - k))


def show_with_cut(bank, r, c, cuts):
    """Who is shown or hidden one picture of the script beside a cut is so with the cut; one shown late only where he stands in the
    same place from the cut on."""
    way = np.ndarray((r[9], 2, 4), '>f4', bank, r[8])
    for k in range(r[11]):
        o = r[10] + 16 * k
        tick, kind, who, on = struct.unpack_from('>H2x3I', bank, o)
        if kind != SHOWN or who > 1 or tick in cuts or not tick or abs(tick - c) > 2:
            continue
        stands = c + 2 < len(way) and np.abs(way[c, who].astype(float) - way[tick, who].astype(float)).max() < 2
        if tick < c or not on or stands:
            struct.pack_into('>H', bank, o, c)


def hold_sets(bank, c, events):
    """The sets that go with a body do not stand half way before a cut either."""
    moved = {}
    for e in events:
        first, last, kind, number = struct.unpack_from('>2H2B', bank, e)
        if kind == SET:
            moved.update({(number, k): (last > c, []) for k in (PLACE, SIZE, TURN)})
        elif (number, kind) in moved:
            moved[number, kind][1].append((first, last, e))
    for (_, kind), (goes, keys) in moved.items():
        if not goes:
            continue
        v = [value(bank, keys, kind, t) for t in range(c - 3, c + 1)]
        if half_way(v, .05 if kind == SIZE else 4.):
            for first, last, e in keys:
                if last == c - 1 and first >= c - 2:
                    struct.pack_into('>3f', bank, e + 12, *v[1])


def value(bank, keys, kind, tick):
    v = np.full(3, 1. if kind == SIZE else 0.)
    for first, last, e in keys:
        if first <= tick:
            part = 1. if tick >= last or last <= first else (tick - first) / (last - first)
            v = v + (np.array(struct.unpack_from('>3f', bank, e + 12)) - v) * part
    return v


def turned(x, y, z):
    x, y, z = np.radians([x, y, z])
    cx, sx, cy, sy, cz, sz = np.cos(x), np.sin(x), np.cos(y), np.sin(y), np.cos(z), np.sin(z)
    return (np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]) @ np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
            @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]))


def apart(a, b):
    """degrees between two turns"""
    return float(np.degrees(np.arccos(np.clip((np.trace(a.T @ b) - 1) / 2, -1, 1))))


def half_pictures(way, form, cuts):
    """The odd ticks, which the source does not have, were laid on a curve through the two pictures before and the two after, also
    where the body goes somewhere else at once: beside such a jump it stood up to 3 m off for one tick, or was turned the wrong way
    round.  There they are the middle of their two neighbours."""
    n = len(way)
    places = way.astype(float)
    sizes = form[:n].astype(float) if len(form) else np.tile([1., 1, 1, 0, 0], (n, 1))
    sizes = np.concatenate([sizes, np.repeat(sizes[-1:], n - len(sizes), 0)])
    between(places[:, :3], way, 25., cuts)
    between(sizes[:, :3], form, .15, cuts)
    turns = np.stack([sizes[:, 3], places[:, 3], sizes[:, 4]], 1)
    matrices = [turned(*t) for t in turns]
    for t in range(1, n - 1, 2):
        before, now, after = matrices[t - 1:t + 2]
        whole, parts = apart(before, after), (apart(before, now), apart(now, after))
        if whole > 60 or max(parts) <= .8 * whole + 3. or min(parts) < .1 * whole:       # (one that waits for the cut is right)
            continue
        a, b = turns[t - 1], turns[t + 1]
        ways = [a + (q - a + 180.) % 360. - 180. for q in (b, np.array([b[0] + 180, 180 - b[1], b[2] + 180]))]
        middle = (a + min(ways, key=lambda q: np.abs(q - a).max())) / 2
        if max(apart(turned(*middle), before), apart(turned(*middle), after)) > whole + 1.:
            middle = a
        if apart(turned(*middle), now) > .35 * whole + 3.:
            way[t, 3] = middle[1]
            if t < len(form):
                form[t, 3:] = middle[[0, 2]]


def between(v, out, least, cuts):
    even = v[::2]
    s = np.linalg.norm(np.diff(even, axis=0), axis=1)
    last = len(s) - 1
    jump = [1 < k < last - 1 and s[k] > max(least, 5 * sorted([s[k - 2], s[k - 1], s[k + 1], s[k + 2]])[2]) for k in range(len(s))]
    for k in range(1, last):
        t = 2 * k + 1
        if t + 1 >= len(v) or jump[k] or t + 1 in cuts:
            continue
        p0, p1, p2, p3 = even[k - 1:k + 3]
        beside = jump[k - 1] or jump[k + 1]
        if jump[k - 1] and jump[k + 1]:
            new = (p1 + p2) / 2
        elif jump[k - 1]:
            new = (6 * p2 + 3 * p1 - p3) / 8
        elif jump[k + 1]:
            new = (6 * p1 + 3 * p2 - p0) / 8
        else:
            new = (9 * (p1 + p2) - p0 - p3) / 16
        held = min(np.linalg.norm(v[t] - p1), np.linalg.norm(v[t] - p2)) < .1 * s[k] + .04 * least      # (so a movement begins)
        off = np.linalg.norm(v[t] - new)
        if not held and off > (.04 * least if beside else .25 * s[k] + .06 * least) and t < len(out):
            out[t, :3] = new
