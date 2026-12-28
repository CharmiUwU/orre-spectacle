"""The table of shut eyes: one row for each different model of the finished packs.

SLPE, little-endian: "SLPE", u32 version 2, u32 rows, u32 lids, u32 parts, u32 bytes.
row, sorted by key: u64 key (see packs.key), u16 joints, u16 lids, u32 first lid, u16 parts, u16 0, u32 first part
lid: u16 joint, u16 0, f32 size[3], turn[3] (about x, y, z), place[3]
part: u16 joint, u16 which of its display objects | which of its pictures << 12 | what << 14, f32 value
what: 0 how much of the part is seen (0 or 1), 1 and 2 the place of its picture, sideways and up"""
from concurrent.futures import ProcessPoolExecutor
import functools
import hashlib
import json
from pathlib import Path
import struct
import sys

import numpy as np

import blink
import packs
import shut_eyes
from tools.common import require, sha, write_json

HEAD, ROW, LID, PART = (struct.Struct(x) for x in ('<4s5I', '<QHHIHHI', '<HH9f', '<HHf'))
MOST_LIDS, MOST_PARTS = 192, 96         # what the game has room for in one model


def row_of(data, shiny, origin, hand):
    """a look's row: {'keys', 'joints', 'lids', 'parts'}. origin: its game and model, if it comes from one of the three newest games;
    hand: its entry in by_hand.json"""
    look, rare = shut_eyes.Look(data), packs.reader(shiny)
    require(len(rare.joint_off) == len(look.names), 'the shiny one has other joints')
    lids, parts, pictures = shut_eyes.of(look, blink.Source(*origin) if origin else None)
    if hand and 'sword' in hand:
        lids = lids or shut_eyes.of_sword(look, hand)
    elif hand and not (lids or parts or pictures):
        lids, parts, pictures = shut_eyes.by_hand(look, hand)
    return {'keys': [packs.key(look.reader), packs.key(rare)], 'joints': len(look.names),
            'lids': [[joint, *(float(np.float32(x)) for x in pose)] for joint, pose in sorted(lids.items())],
            'parts': sorted([(joint, part, float(seen)) for (joint, part), seen in parts.items()] + pictures)}


def make(task):
    """a look's row in a file of its own, named after what it is made from; one that is there already stays"""
    name, pack, places, origin, hand, made_from, folder = task
    data, shiny = (packs.blob(pack, place) for place in places)
    token = hashlib.sha256(json.dumps([made_from, origin, hand], sort_keys=True).encode())
    for part in (data, shiny):
        token.update(hashlib.sha256(part).digest())
    ready = Path(folder) / f'{name}-{token.hexdigest()[:24]}.json'
    if not ready.exists():
        try:
            write_json(ready, row_of(data, shiny, origin, hand))
        except Exception as error:
            where = ' '.join(origin) if origin else 'its own motions'
            raise ValueError(f'The shut eyes of {name} ({where}) could not be made: {type(error).__name__}: {error}') from error
    return str(ready)


def code():
    """the sums of this repository's modules that are loaded here"""
    builders = Path(__file__).resolve().parents[1]
    loaded = {Path(m.__file__).resolve() for m in list(sys.modules.values()) if getattr(m, '__file__', None)}
    return [sha(path) for path in sorted(loaded) if builders in path.parents and path.name != 'build.py']


def finish(rows):
    """the file from the looks' rows in the packs' order: of two looks with the same joints the first one stays"""
    table = {}
    for row in rows:
        if row['lids'] or row['parts']:
            for key in row['keys']:
                table.setdefault(key, row)
    head, lids, parts = b'', [], []
    for key, row in sorted(table.items()):
        head += ROW.pack(key, row['joints'], len(row['lids']), len(lids), len(row['parts']), 0, len(parts))
        lids += row['lids']
        parts += row['parts']
    body = head + b''.join(LID.pack(joint, 0, *pose) for joint, *pose in lids) + b''.join(PART.pack(*part) for part in parts)
    return HEAD.pack(b'SLPE', 2, len(table), len(lids), len(parts), HEAD.size + len(body)) + body


def check(data):
    """everything that the game looks at when it opens the file"""
    magic, version, rows, lids, parts, size = HEAD.unpack_from(data)
    at_lids = HEAD.size + rows * ROW.size
    at_parts = at_lids + lids * LID.size
    require(magic == b'SLPE' and version == 2 and size == len(data) == at_parts + parts * PART.size, 'The table of shut eyes is not whole')
    last = -1
    for i in range(rows):
        key, joints, some_lids, first_lid, some_parts, _, first_part = ROW.unpack_from(data, HEAD.size + i * ROW.size)
        require(key > last and some_lids <= MOST_LIDS and some_parts <= MOST_PARTS and first_lid + some_lids <= lids
                and first_part + some_parts <= parts, f'Row {i} of the table of shut eyes is wrong')
        last = key
        mine = [LID.unpack_from(data, at_lids + (first_lid + k) * LID.size) for k in range(some_lids)]
        require(all(a[0] < b[0] for a, b in zip(mine, mine[1:])) and all(x[0] < joints and all(abs(v) < 1e5 for v in x[2:]) for x in mine),
                f'A lid in row {i} of the table of shut eyes is wrong')
        for k in range(some_parts):
            joint, place, value = PART.unpack_from(data, at_parts + (first_part + k) * PART.size)
            require(joint < joints and place >> 14 < 3 and (abs(value) < 64 if place >> 14 else 0 <= value <= 1),
                    f'A part in row {i} of the table of shut eyes is wrong')
    return rows, lids, parts


def build(paths, origins, hand, folder, jobs):
    """paths: the finished packs; origins: {look: (game, model)}; hand: {look: its entry in by_hand.json}; a look is 'SPEC-413-0'"""
    @functools.cache
    def stamp(path):
        return sha(path)
    folder.mkdir(parents=True, exist_ok=True)
    modules, tasks = code(), []
    for path in paths:
        for tag, species, form, *places in packs.looks(path):
            name = f'{tag}-{species}-{form}'
            origin, own = origins.get(name), hand.get(name)
            games = [origin] if origin else []
            if own and 'asleep' in own:
                games.append(own['asleep'][:2])
            elif own and 'sword' in own:
                games.append(('sword', own['sword']))
            for game, model in games:
                require(blink.archive(game, model).is_file(), f'{game} has no {model}, which {name} needs')
            tasks.append((name, str(path), places, origin, own, [modules, *(stamp(blink.archive(*g)) for g in games)], str(folder)))
    require(len(tasks) == len({t[0] for t in tasks}), 'Two looks of one name in the packs')
    absent = sorted({*origins, *hand} - {t[0] for t in tasks})
    require(not absent, f'{len(absent)} looks are not in the packs: {", ".join(absent[:8])}')
    rows = []
    with ProcessPoolExecutor(max_workers=jobs) as pool:
        for n, ready in enumerate(pool.map(make, tasks, chunksize=8), 1):
            rows.append(json.loads(Path(ready).read_text(encoding='utf8')))
            if n % 400 == 0 or n == len(tasks):
                print('Shut eyes of', n, 'of', len(tasks), 'looks', flush=True)
    data = finish(rows)
    print('Table of shut eyes: %d models, %d lids, %d parts' % check(data), flush=True)
    return data
