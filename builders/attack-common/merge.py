"""Puts a group of keys behind everything in the table, the sounds and the effects of the moves.

A group is a folder with three files in the same forms that hold nothing but its own keys:

    moves-table.bin   a row for every key that the battle looks up as a move
    moves-fx.bin      the sounds
    moves-ptcl.bin    effects, pictures, places, camera tracks and models

What is there keeps its content and its order. A picture that is there already is not stored again."""
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), *(str(HERE.parent / name) for name in ('attack-bake', 'attack-models', 'attack-sound'))]
import dmxk
from movefiles import SOUND, append_sounds, read_list, read_table, text, write_table
from section import Sec, write_section
from tools.common import require

HEAD, ENTRY, SET = 16, 0x30, 0x50               # sizes in the section of places


def join_tables(source, own, out):
    rows, hides = read_table(source)
    more, steps = read_table(own)
    require(not {r[0] for r in rows} & {r[0] for r in more}, 'A move of this group is in the table already')
    write_table(out, rows + more, hides + steps)


def group_sounds(path):
    """(key, ticks, samples of the two sides); sides with the same samples share them"""
    with open(path, 'rb') as stream:
        rows = [SOUND.unpack(row) for row in read_list(stream)[0]]
        for one, two in zip(rows[::2], rows[1::2]):
            require((one[0], one[1], one[3]) == (two[0], 0, two[3]) and two[1] == 1, 'The sounds of a group are not in pairs')
            sides = []
            for row in (one, two):
                if sides and row[5] == one[5]:
                    sides.append(sides[0])
                    continue
                stream.seek(row[5])
                sides.append(stream.read(4 * row[6]))
            yield text(one[0]), one[3], sides


def moved_places(section, first_key, shift, empty):
    """(entries, bodies) of a section of places, for a file in which its keys come later and its bodies lie `shift` bytes further on

    empty: whether a key without places has its (meaningless) offset moved, too"""
    count, start = struct.unpack_from('>II', section, 8)
    require(section[:4] == b'DMPL' and start == HEAD, 'Unknown section of places')
    end = HEAD + ENTRY * count
    data = bytearray(section)

    def move(at):
        value = struct.unpack_from('>I', data, at)[0]
        if value:
            struct.pack_into('>I', data, at, value + shift)
    for entry in range(HEAD, end, ENTRY):
        sets, body, blob, turns = struct.unpack_from('>4I', data, entry + 32)
        for i in range(sets):
            move(body + SET * i + 0x3C)         # its places
            move(body + SET * i + 0x40)         # its sizes
            if turns:
                move(turns + 4 * i)             # its turns, arcs and aims
        struct.pack_into('>4I', data, entry + 32, sets, body + shift if sets or empty else body, blob + first_key, turns + shift if turns else 0)
    return bytes(data[HEAD:end]), bytes(data[end:])


def join_places(old, new, keys):
    """keys: how many keys the pack has without the new ones"""
    have, more = (struct.unpack_from('>I', s, 8)[0] for s in (old, new))
    entries, bodies = moved_places(old, 0, ENTRY * more, False)
    added, last = moved_places(new, keys, ENTRY * have + len(bodies), True)
    return old[:8] + struct.pack('>II', have + more, HEAD) + entries + added + bodies + last


def join_models(old, new):
    whole, more = Sec(old), Sec(new)
    for key in more.keys:
        for thing in key['objs']:
            if thing[1] >= 0:                   # (-1: joints of something that is there anyway)
                thing[1] += whole.nm
    whole.models += more.models
    whole.lowpart += more.lowpart
    whole.gxpart += more.gxpart
    whole.keys += more.keys
    whole.nm, whole.nk = len(whole.models), len(whole.keys)
    return write_section(whole)


def join_packs(source, own, out):
    pack, group = dmxk.load(str(source)), dmxk.load(str(own))
    names = [k['name'] for k in pack['keys'] + group['keys']]
    require(len(set(names)) == len(names), 'A key of this group is in the pack already')
    same = lambda p: (p['w'], p['h'], p['fmt'], p['full'])
    place = {}
    for i, picture in enumerate(pack['pics']):
        place.setdefault(same(picture), i)
    numbers = []
    for picture in group['pics']:
        if same(picture) not in place:
            place[same(picture)] = len(pack['pics'])
            pack['pics'].append(picture)
        numbers.append(place[same(picture)])
    tracks = len(pack['cams'])
    keys = len(pack['keys'])
    for key in group['keys']:
        key['tlist'] = [numbers[i] for i in key['tlist']]
        key['sched'] = [(tick, track & 255, kind & 3 | track >> 8 << 2, *rest) for tick, low, kind, *rest in key['sched']
                        for track in [(low | kind >> 2 << 8) + tracks]]
    pack['cams'] += group['cams']
    pack['keys'] += group['keys']
    pack['place'] = join_places(pack['place'], group['place'], keys)
    pack['dmmd'] = join_models(pack['dmmd'], group['dmmd'])
    dmxk.store(str(out), pack)
    return [k['name'] for k in group['keys']]


def merge(group, table, sounds, pack, out_table, out_sounds, out_pack):
    """group: the folder; the six others are files, the last three new ones"""
    group = Path(group)
    join_tables(table, group / 'moves-table.bin', out_table)
    append_sounds(sounds, out_sounds, group_sounds(group / 'moves-fx.bin'))
    keys = join_packs(pack, group / 'moves-ptcl.bin', out_pack)
    print(f'{group.name}: {len(keys)} keys joined', flush=True)
