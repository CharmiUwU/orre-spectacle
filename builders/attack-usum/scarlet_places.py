"""Where, when, how large and how turned the particles of a Scarlet timeline play: the commands for each of its objects become an entry of the pack's
places (builders/attack-bake/dmpl.py and entries.py say what these hold).

The two Pokemon stand on points of the player's; Scarlet's metres are its centimetres. A point in front of the body (eff_front01) is the middle of the
body, 32 cm further on. Scarlet turns an object only with a command: it keeps its turn on a way from one Pokemon to the other. The player gives a set
the axes of the one it belongs to, so the turn goes on by half a circle from the change on."""
import re
import struct

SIDE = {'ATK': 0, 'DEF': 1}
POINT = {'eff_center01': 31, 'eff_front01': 31, 'eff_headcenter01': 8}
AHEAD = {'eff_front01': 32}
EMIT, STOP = 'Particle/Emit', 'Particle/Stop'
PLACING = 'GameObject/'                                # (all other commands have nothing to do with where it is)
PLACE, SCALE, TURN = PLACING + 'SetTranslation', PLACING + 'SetScale', PLACING + 'SetRotation'
TOWARDS, LIKE = TURN + 'toTarget', TURN + 'ByTarget'
SINGLE, ON_FIELD = 63, 5                               # any size of the target but a giant; an entry at a point of a Pokemon


def objects(scene):
    """{object: path of its effects} of a scene's file: the name stands before the word trinity_SceneObject that follows the path"""
    words = [w.decode() for w in re.findall(rb'[ -~]{2,}', scene)]
    return {words[words.index('trinity_SceneObject', i + 1) - 1]: w for i, w in enumerate(words) if w.endswith('.ptcl')}


def cm(metres):
    return [round(100 * v, 5) for v in metres]


def last(event):
    return max(event['start'], event['end'] - 1)


def set_of(events, begin, frames):
    """the entry of one start of an object's particles"""
    mine = [e for e in events if e['target'] == begin['target']]
    following = min([e['start'] for e in mine if e['command'] == EMIT and e['start'] > begin['start']] + [frames])
    stop = next((e for e in mine if e['command'] == STOP and begin['start'] <= e['start'] < following), None)
    end = stop['start'] if stop and stop['args']['Kill'] else following - 1
    ways, sizes, turn, turned = [], [(0, 0, [100.] * 3)], [0.] * 3, None
    for e in mine:
        command, a = e['command'], e['args']
        if e['start'] > end or not command.startswith(PLACING):
            continue
        if command == PLACE:
            if a['RayCast']:
                raise ValueError('a place on the ground under a point is not known here')
            offset = cm(a['Translation'])
            offset[2] += AHEAD.get(a['Node'], 0)
            ways.append((e['start'], last(e), SIDE[a['Target']], POINT[a['Node']], offset))
            continue
        if command == SCALE:
            sizes.append((e['start'], last(e), cm(a['Scale'])))
            continue
        side = ways[-1][2]
        if command == TURN:
            turn = list(a['Rotation'])
        elif command == LIKE:
            turn = list(a['Offset'])
            turn[1] += 180 * (SIDE[a['Target']] != side)
        elif command == TOWARDS:
            turn = [a['OffsetRotateX'], a['OffsetRotateY'] + 180 * (SIDE[a['Target']] == side), 0.]
        else:
            raise ValueError('%s is not known here' % command)
        turned = e['start'], side
    return dict(start=begin['start'], end=end, stop=stop['start'] if stop else -1, group=begin['group'], object=begin['target'], ways=ways,
                sizes=sizes, turn=turn, turns=turns(begin['start'], ways, turn, turned))


def turns(start, ways, turn, turned):
    """[(tick, turn)] of a set that goes over to the other Pokemon after its last command for a turn, else []"""
    if len({way[2] for way in ways}) < 2 or not turned:
        return []
    tick, first = turned
    out, side = [(min(start, tick), tuple(turn))], first
    for a, _, who, _, _ in ways:
        if a >= tick and who != side:
            y = turn[1] + 180. * (who != first)
            out.append((a, (turn[0], y - 360. if y > 180. else y, turn[2])))
            side = who
    return out if len(out) > 1 else []


def sets(timeline):
    events = sorted((e for e in timeline['events'] if e['selected']), key=lambda e: e['start'])
    return [set_of(events, e, timeline['frames']) for e in events if e['command'] == EMIT]


def section(keys):
    """keys: {name: its sets, each with the name of its effects as 'pack'} -> the pack's section of places"""
    table, body, at, lists = bytearray(), bytearray(), 16 + 0x30 * len(keys), []
    for number, (name, own) in enumerate(keys.items()):
        first = at + len(body)
        heads, rest = bytearray(), bytearray()
        for s in own:
            ways = b''.join(struct.pack('>hhBBBBfffhBBB3x', a, b, ON_FIELD, 0, who, point, *offset, -1, 0, b > a, 0)
                            for a, b, who, point, offset in s['ways'])
            sizes = b''.join(struct.pack('>hhfffB3x', a, b, *size, 0) for a, b, size in s['sizes'])
            place = first + 0x50 * len(own) + len(rest)
            heads += struct.pack('>48shhhBBBBHIIfff', s['pack'].encode(), s['start'], s['end'], s['stop'], SINGLE, 0, len(s['ways']), len(s['sizes']),
                                 s['group'], place, place + len(ways), *s['turn'])
            rest += ways + sizes
        table += struct.pack('>32s4I', name.encode(), len(own), first, number, 0)
        body += heads + rest
        lists.append([b''.join(struct.pack('>hhfffBB2x', a, a, *turn, 0, 0) for a, turn in s['turns']) for s in own])
    out = bytearray(struct.pack('>4s3I', b'DMPL', 2, len(keys), 16) + table + body)
    for number, own in enumerate(lists):
        if any(own):
            place = len(out) + 15 & ~15
            struct.pack_into('>I', out, 16 + 0x30 * number + 0x2C, place)
            out += bytes(place - len(out)) + bytes(4 * len(own) + 15 & ~15)
            for i, turned in enumerate(own):
                if turned:
                    struct.pack_into('>I', out, place + 4 * i, len(out))
                    out += struct.pack('>4H', len(turned) // 0x14, 0, 0, 0) + turned
    return bytes(out + bytes(-len(out) % 16))
