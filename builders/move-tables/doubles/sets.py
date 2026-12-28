"""The effect sets of the moves whose script starts others in a double battle, or places them elsewhere, in the form of the pack of effects.

A set is its head (attack-bake/dmpl.py, 0x50 bytes) and where its list of turns begins; behind the sets of a move come their places, sizes
and lists. All offsets count from the start of the block, and everything begins at a multiple of four."""
import struct

import choice
import entries
import places
import script

from .sword import DOUBLE, names

SKIPPED, SIZES, PLACES, LIST = 0x37, 0x39, 0x3C, 0x50        # in a head: it does not play, number of sizes, the three offsets
FIELD, MIDDLE = 0x19, 4                                     # in a place: what it counts from; 4 is the middle of a side
rule = choice.Rule({k: v for k, v in DOUBLE.items() if k != 4})


def grown(rows):
    """[(from, to, x, y, z, ease)] of the commands for the size, all of them absolute; one that begins together with another ends that one"""
    out, now = [], [1.0] * 3
    for r in rows:
        if out and out[-1][0] < r['from'] < out[-1][1]:
            raise ValueError('A size changes while another one still grows')
        if out:
            out[-1][1] = min(out[-1][1], r['from'])
        now = [p * q if r['rel'] else float(q) for p, q in zip(now, r['xyz'])]
        out.append([r['from'], r['to'], *now, r['ease'] if r['to'] > r['from'] else 0])
    return out


def of_move(scripts, move):
    """[(head, places, sizes, list)] of the sets that play in a double battle"""
    (name, _, _), = names(scripts, move)
    ok = lambda conditions: rule.ok(conditions, name)
    sets = [places.place(effect, name) for effect in script.effects(name)]
    out = []
    for s, e in zip(sets, entries.build('move-%d' % move, name, sets, {}, ok, [])):
        if e['head'][SKIPPED]:
            continue
        head, tracks = bytearray(e['head']), bytearray(e['tracks'])
        sizes = entries.variants(s, lambda size: grown(entries.of_size(s['scale'], ok, size)))
        head[SIZES] = len(sizes)
        middle = {(r['from'], r['to'], r['side_param']) for r in s['track'] if r['cmd'] == 'c100' and ok(r['conditions'])}
        for k in range(0, len(tracks), 0x1C):
            a, b, kind, _, who, point = struct.unpack_from('>hhBBBB', tracks, k)
            if kind == 5 and point == 0 and (a, b, who) in middle and not tracks[k + FIELD]:
                tracks[k + FIELD] = MIDDLE
        out.append((head, bytes(tracks), b''.join(struct.pack('>hhfffBB2x', *r[:5], size, r[5]) for r, size in sizes), e['list']))
    return out


def block(scripts, moves):
    """([(move, number of sets, where they are)], the bytes)"""
    index, out = [], bytearray()
    for move in moves:
        sets, at = of_move(scripts, move), len(out)
        index.append((move, len(sets), at))
        out += bytes((LIST + 4) * len(sets))
        for i, (head, *parts) in enumerate(sets):
            where = []
            for part in parts:
                where.append(len(out) if part else 0)
                out += part + bytes(-len(part) % 4)
            struct.pack_into('>II', head, PLACES, *where[:2])
            out[at + (LIST + 4) * i:at + (LIST + 4) * (i + 1)] = head + struct.pack('>I', where[2])
    return index, bytes(out)
