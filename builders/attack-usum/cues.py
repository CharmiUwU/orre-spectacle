"""When the two Pokemon of a move act, are struck and go out of sight, in the player's 60 ticks a second.

The blow is the target's first reaction (command 0e, motion 16), on the tick of its effect. The script's own cue for the health bar (74)
comes five frames before it, the time the 3DS's window takes to open; XD's drains at once. A status move and a turn of preparation end on
their last tick: the battle goes on when all of it has been seen."""
from collections import namedtuple
import struct

Cues = namedtuple('Cues', 'ticks hit user target reactions actions')       # user, target: ticks of their own motions, or None
SEEN, MOTION, HELD = 1, 2, 3       # what an action does: shows or hides a Pokemon, starts its motion, stops or lets go of the user's motion


def cues(scene):
    records, length = scene.records, scene.length
    reactions = [] if scene.alone else sorted({r.first for r in records if r.command == 0x0e and r.i(0) == 1 and r.i(1) == 16 and r.first < length})
    # 12 is an attack motion, 0e with a number from 30 on as well
    attacks = sorted({r.first for r in records if r.command in (0x12, 0x0e) and r.i(0) == 0 and (r.command == 0x12 or r.i(1) >= 30)})
    struck = scene.kind != 'status' and not scene.alone
    if struck and not reactions:
        raise ValueError('Ultra Sun script %d: nobody is struck' % scene.script)
    acts = [(2 * f, MOTION, 0, 1) for f in attacks] + [(2 * f, MOTION, 1, 2) for f in reactions]
    seen, held = [1, 1], False
    for r in records:
        if r.first >= length:
            continue
        if r.command == 0x13 and r.i(0) == 0 and attacks and r.first >= attacks[0]:
            value = bool(r.f(1))
            if held == value:
                acts.append((2 * r.first, HELD, 0, int(value)))
                held = not value
        if r.command == 0x0a and r.i(0) in (0, 1):
            who, shown = 0 if scene.alone else r.i(0), int(bool(r.i(1)))
            if seen[who] != shown:
                seen[who] = shown
                acts.append((2 * (r.first if shown else gone(records, r)), SEEN, who, shown))
    if held:
        acts.append((2 * length - 2, HELD, 0, 1))
    acts.sort(key=lambda a: a[0])
    hit = 2 * reactions[0] if struck else 2 * length - 1
    return Cues(2 * length, hit, 2 * attacks[0] if attacks else None, hit if struck else None, [2 * f for f in reactions],
                b''.join(struct.pack('>HHIII', a[0], *a) for a in acts))


def gone(records, r):
    """the frame a Pokemon goes out of sight. One that shrinks to a fraction (05) right up to that moment goes when the shrinking starts,
    or, when a model at its middle closes over it before that (Teleport's ball), with that model's first frame: XD's bodies are up to
    three times as large as the 3DS's middling one"""
    frame = r.first
    for q in records:
        if q.command == 0x05 and q.i(0) == r.i(0) and max(q.f(1), q.f(2), q.f(3)) < .5 and q.first < r.first <= q.last + 1:
            shut = [m.first for m in records if m.command == 0x45 and m.first < q.first and m.last >= r.first and
                    any(p.command == 0x49 and p.group == m.group and p.first == m.first and p.i(0) == r.i(0) and p.i(1) == 15 for p in records)]
            frame = min(shut + [q.first])
    return frame
