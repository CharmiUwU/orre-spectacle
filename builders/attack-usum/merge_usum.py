"""Puts these moves behind those of another bank, table, sound file and effect pack.

Of what is there only the place in the file changes. Every function takes the old file, the one of this folder's stage and the new file to write; it
stops when a move is there already or when there are more than the player reads."""
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), *(str(HERE.parent / name) for name in ('attack-bake', 'attack-models', 'attack-sound'))]
import dmpl
import dmxk
from movefiles import HEADER, SOUND, read_list, read_table, write_table
from section import Sec, write_section
from tools.common import clone, require
import zbank

ROWS, MOVES, SOUNDS, CAMERAS = 256, 2000, 4096, 16384            # as many as the player reads
ENTRY, SET = 0x30, 0x50                                          # sizes in the section of places


def once(old, new, what):
    require(not set(old) & set(new), 'Already in the %s: %s' % (what, sorted(set(old) & set(new))[:9]))


def align(stream):
    stream.write(bytes(-stream.tell() % 32))


def bank(old, new, out):
    """the index grows by 64 bytes a row: by so much all that the old rows name lies further on"""
    data, own = Path(old).read_bytes(), Path(new).read_bytes()
    rows, more = zbank.rows(data), zbank.rows(own)
    once([r[0] for r in rows], [r[0] for r in more], 'bank')
    require(len(rows) + len(more) <= ROWS, 'More rows than the player reads')
    start, shift, places = 32 + 64 * len(rows), 64 * len(more), {}
    with open(out, 'wb') as stream:
        stream.write(bytes(start + shift) + memoryview(data)[start:])
        align(stream)
        for row in rows:
            for offset, _, _ in zbank.PIECES:
                row[offset] += shift if row[offset] else 0
        for row in more:
            for offset, count, size in zbank.PIECES:
                at = row[offset]
                if at and at not in places:
                    places[at] = stream.tell()
                    stream.write(own[at:at + row[count] * size])
                    align(stream)
                row[offset] = places[at] if at else 0
        size = stream.tell()
        stream.seek(0)
        stream.write(data[:8] + struct.pack('>3I', len(rows) + len(more), 32, size) + data[20:32])
        stream.write(b''.join(zbank.ROW.pack(*row) for row in rows + more))
    print('bank: %d and %d rows' % (len(rows), len(more)), flush=True)


def table(old, new, out):
    rows, hides = read_table(old)
    more, steps = read_table(new)
    once([r[0] for r in rows], [r[0] for r in more], 'table')
    require(len(rows) + len(more) <= MOVES, 'More moves than the player reads')
    write_table(out, rows + more, hides + steps)
    print('table: %d and %d moves' % (len(rows), len(more)), flush=True)


def sounds(old, new, out):
    """the old file stays as it is, with its list; the new sounds and a list of all lie behind it"""
    clone(Path(old), Path(out))
    with open(new, 'rb') as source, open(out, 'r+b') as stream:
        rows, more, places = read_list(stream)[0], [list(SOUND.unpack(row)) for row in read_list(source)[0]], {}
        once([row[:25] for row in rows], [SOUND.pack(*row)[:25] for row in more], 'sounds')
        require(len(rows) + len(more) <= SOUNDS, 'More sounds than the player reads')
        stream.seek(0, 2)
        align(stream)
        for row in more:
            at, samples = row[5:7]
            if at not in places:
                places[at] = stream.tell()
                source.seek(at)
                stream.write(source.read(4 * samples))
                align(stream)
            row[5] = places[at]
        start = stream.tell()
        stream.write(b''.join(rows) + b''.join(SOUND.pack(*row) for row in more))
        stream.seek(0)
        stream.write(HEADER.pack(b'DMFX', 1, len(rows) + len(more), start, 0))
    print('sounds: %d and %d' % (len(rows), len(more)), flush=True)


def moved(section, more):
    """(entries, bodies) of a section of places that gets `more` keys: its bodies lie further on by their entries"""
    count, start = struct.unpack_from('>II', section, 8)
    require(section[:8] == b'DMPL\0\0\0\2' and start == 16, 'Not the places of an effect pack')
    data, end, shift = bytearray(section), 16 + ENTRY * count, ENTRY * more

    def move(at):
        value = struct.unpack_from('>I', data, at)[0]
        struct.pack_into('>I', data, at, value + shift if value else 0)
    for entry in range(16, end, ENTRY):
        sets, body, _, lists = struct.unpack_from('>4I', data, entry + 32)
        for i in range(sets):
            move(body + SET * i + 0x3C)
            move(body + SET * i + 0x40)
            if lists:
                move(lists + 4 * i)
        if sets:
            move(entry + 36)
        move(entry + 44)
    return data[16:end], data[end:]


def places(section, keys):
    """a section of places with more keys behind its own: keys: {name: (number of its effects, its sets as dmpl.read gives them)}"""
    entries, bodies = moved(section, len(keys))
    first = 16 + len(entries) + ENTRY * len(keys)
    for name, (number, sets) in keys.items():
        start = first + len(bodies)
        heads, rest, lists = b'', b'', []
        for s in sets:
            at = start + SET * len(sets) + len(rest)
            heads += s['head'][:0x3C] + struct.pack('>II', at, at + len(s['tracks'])) + s['head'][0x44:]
            rest += s['tracks'] + s['scales']
            lists.append(start + SET * len(sets) + len(rest) if s['list'] else 0)
            rest += s['list']
        table_at = start + len(heads) + len(rest) if any(lists) else 0
        if table_at:
            rest += struct.pack('>%dI' % len(lists), *lists)
        entries += struct.pack('>32s4I', name.encode(), len(sets), start, number, table_at)
        bodies += heads + rest
    return section[:8] + struct.pack('>II', len(entries) // ENTRY, 16) + bytes(entries + bodies)


def particles(old, new, out):
    pack, own = dmxk.load(old), dmxk.load(new)
    count = len(pack['keys'])
    once([k['name'] for k in pack['keys']], [k['name'] for k in own['keys']], 'effects')
    require(len(pack['cams']) + len(own['cams']) <= CAMERAS, 'More camera tracks than the player reads')
    stored, numbers = dmxk.Pics(pack).stored, []
    for p in own['pics']:                       # (a picture that is there already is not stored again)
        digest = dmxk.Pics.digest(p['w'], p['h'], p['fmt'], p['full'])
        if digest not in stored:
            stored[digest] = len(pack['pics'])
            pack['pics'].append(p)
        numbers.append(stored[digest])
    sets, new_places = dmpl.read(own['place']), {}
    for k in own['keys']:
        new_places[k['name']] = len(pack['keys']), sets[k['name']]['sets']
        k['tlist'] = [numbers[t] for t in k['tlist']]
        k['sched'] = [(tick, track & 255, kind & 3 | track >> 8 << 2, *rest) for tick, low, kind, *rest in k['sched']
                      for track in [(low | kind >> 2 << 8) + len(pack['cams'])]]
        pack['keys'].append(k)
    pack['cams'] += own['cams']
    pack['place'] = places(pack['place'], new_places)
    models, more = Sec(pack['dmmd']), Sec(own['dmmd'])
    require(not more.models, 'These moves should bring no models')
    models.keys += more.keys
    models.nk = len(models.keys)
    pack['dmmd'] = write_section(models)
    dmxk.store(out, pack)
    print('effects: %d and %d keys' % (count, len(own['keys'])), flush=True)
