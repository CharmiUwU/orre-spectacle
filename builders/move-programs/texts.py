"""The text of a special pixel program as the engine takes it.

Most texts come out of the program itself (translate.py). Where it is the ordinary combiner with one more step, or a picture on the floor,
combiner.py writes it from the emitter's switches instead."""
import collections

import combiner
import naming
from translate import Translation

STEPS = {'cap': combiner.capped, 'tint': combiner.tinted, 'near': combiner.near, 'floor': combiner.floor}
LIGHTS = 'lit(', 'back(', 'dlit('
CAMERA = {'camRight': 't30', 'camUp': 't31'}
# lines; out: which part of the picture goes out; clamped: no colour below 0; tail: fade, soft, fresnel; dome: the card's normal bulges;
# corners: its light is worked out at the corners
Text = collections.namedtuple('Text', 'lines out clamped tail dome corners')


def pictures(emitter):
    return len(combiner.slots(emitter.e))


def chosen(rows):
    """the emitter a program is read from, and up to six with other vertex programs to compare with"""
    rows = [r for r in rows if not r.ribbon] or rows
    first, others, seen = rows[0], [], {rows[0].vertex_id}
    for r in sorted(rows[1:], key=pictures, reverse=True):
        if r.vertex_id not in seen and len(others) < 6:
            seen.add(r.vertex_id)
            others.append(r)
    return first, others


def translated(rows, zeros):
    """zeros: the emitter's free numbers that count as 0: a term that is always 0 in the file, and in two programs a fade near the camera
    that this edition leaves out"""
    first, others = chosen(rows)
    names = naming.names(first, others)
    t = Translation(first, names, zeros)
    lines = t.lines()
    if t.rim:
        lines = lines[:-1] + [*combiner.RIM, '%s*%s;' % (lines[-1][:-1], combiner.RIMMED)]
    s = '\n'.join(lines)
    corners = any(name in s for name in names.values() if name.startswith(LIGHTS))
    dome = 'dome' in s or 'dlit(' in s or t.rim
    s = s.replace('dlit(', 'lit(').replace('normalize(dome)', 'N')
    if any(name in s for name in CAMERA):
        for name, own in CAMERA.items():
            s = s.replace(name, own)
        s = 'vec3 t30 = u_m[29].xyz;\nvec3 t31 = u_m[30].xyz;\n' + s
    return Text(s.split('\n'), t.out, t.clamped, set(t.tail), dome, corners)


def stepped(rows, step):
    """a text from the switches; every emitter of the program has to give the same one"""
    found = {(tuple(lines), tuple(tail)) for lines, tail in (STEPS[step](r) for r in rows)}
    if len(found) != 1:
        raise ValueError('The emitters of the program %s do not agree.' % rows[0].pixel_id)
    lines, tail = found.pop()
    return Text(list(lines), combiner.output(rows[0].e), step != 'cap', set(tail), combiner.RIM[0] in lines, False)


def make(rows, steps, zeros):
    """[(program, its text)]; rows: {program: its emitters}; steps: {step: programs}; zeros: {program: free numbers that count as 0}"""
    step = {name: key for key, names in steps.items() for name in names}
    return [(name, stepped(found, step[name]) if name in step else translated(found, zeros.get(name, ()))) for name, found in rows.items()]
