"""Append the 39 expansion records from the pinned public move database."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
from tools.common import require

here=Path(__file__).resolve().parent
TYPES = ('Normal Fighting Flying Poison Ground Rock Bug Ghost Steel ??? Fire '
         'Water Grass Electric Psychic Ice Dragon Dark Fairy').split()
FLAGS = dict(zip(('contact protect reflectable snatch mirror kingsRock metronome '
                  'mimic assist sleepTalk sound hm').split(), [*range(6, 17), 18]))
CATEGORIES = {'physical': 1, 'special': 2, 'status': 0}
TARGETS = {
    'normal': (0, 'one target (chosen)', 'SINGLE_TARGET'),
    'adjacentFoe': (0, 'one foe (chosen)', 'SINGLE_TARGET'),
    'allAdjacentFoes': (4, 'both foes', 'ADJACENT_OPPONENTS'),
    'self': (5, 'self', 'USER'),
    'all': (5, 'the field', 'FIELD'),
    'adjacentAlly': (5, 'ally', 'ALLY'),
    'allAdjacent': (6, 'all others', 'ALL_ADJACENT'),
}


def projected_flags(m):
    # Follow scripts/generation-data/gen9.js moveFields / moveEntry including
    # the distinction between the dex's exceptions and XD's positive flags.
    f = m['flags']
    flinch = any(s.get('volatileStatus') == 'flinch' for s in m.get('secondaries') or [])
    return {
        **{k: bool(f.get(k)) for k in ('contact', 'protect', 'reflectable',
                                       'snatch', 'mirror', 'sound', 'metronome')},
        'kingsRock': m['category'] != 'Status' and not flinch,
        'mimic': not f.get('failmimic'),
        'assist': not f.get('noassist'),
        'sleepTalk': not (f.get('nosleeptalk') or f.get('charge')),
        'hm': False,
    }


# The retail function link for each row. These supply XD's stock AI and
# native animation hooks only. The effect word is always its own script.
FUNCTIONS = {
    729:98, 730:330, 731:29, 732:351, 733:202, 734:85, 735:172, 736:94,
    737:242, 738:302, 739:58, 740:345, 741:245, 742:309, 747:334, 748:14,
    750:78, 752:215, 753:212, 756:277, 775:14, 777:270, 810:282, 811:270,
    829:244, 858:207, 862:337, 863:273, 867:272, 868:294, 880:277, 882:14,
    896:172, 897:242, 898:188, 899:223, 900:146, 912:231, 913:270,
}


def parse_moves(buf):
    at = 4
    rows = {}
    for _ in range(struct.unpack_from('>I', buf)[0]):
        num, nn, nd, ai = struct.unpack_from('>4H', buf, at)
        assert num not in rows and nn <= 32 and nd <= 512
        rows[num] = (ai, buf[at+8:at+64])
        at = (at + 64 + 2 * (nn + nd) + 3) & ~3
    assert at == len(buf)
    return rows


def get_templates(existing, mech):
    # Same provenance as launcher generations.js writeMove(). Each MECH
    # replacement is the native row with modernized move fields. If the
    # native row needed no replacement, borrow only its untouched layout
    # from an existing packed MOVE without an independent AI override.
    templates = {}
    for num, (ai, row) in existing.items():
        if ai == 0:
            fn = struct.unpack_from('>H', row, 0x1c)[0]
            templates.setdefault(fn, (row, 'MOVE', num))
    n, count = struct.unpack_from('>HH', mech, 8)
    assert n == 924 and mech[0] == 7 and count == 203
    at = 12 + n
    for _ in range(count):
        num = struct.unpack_from('>H', mech, at)[0]
        row = mech[at+4:at+60]
        assert 1 <= num <= 354 and struct.unpack_from('>H', row, 0x1c)[0] == num
        templates[num] = (row, 'MECH', num)
        at += 60
    return templates


def new_row(move, template):
    row = bytearray(template)
    assert len(row) == 56
    row[:6] = bytes([move['priority'] & 255, move['pp'], move['type_code'],
                     move['target_code'], move['accuracy'], move['chance']])
    for key, index in FLAGS.items():
        row[index] = int(move['flags'][key])
    struct.pack_into('>H', row, 0x16, move['power'])
    struct.pack_into('>H', row, 0x1a, move['stored_effect'])
    name = move['game_name'].encode('utf-16-be')
    doc = move['description'].encode('utf-16-be')
    assert 0 < len(name) <= 64 and 0 < len(doc) <= 240
    record = struct.pack('>4H', move['rules_id'], len(name)//2, len(doc)//2, 0)
    record += row + name + doc
    return record + bytes(-len(record) % 4)


def changed_chunks(moves, mech, metadata):
    existing = parse_moves(moves)
    assert len(existing) == 455 and max(existing) == 923
    assert len(metadata) == len(FUNCTIONS) == 39
    effects = {int.from_bytes(r[0x1a:0x1c], 'big') for _, r in existing.values()}
    assert max(effects) == 554
    templates = get_templates(existing, mech)
    move_out = bytearray(struct.pack('>I', len(existing)+len(metadata)) + moves[4:])
    mech_out = bytearray(mech)
    links = []
    for m in metadata:
        num, i = m['national'], m['rules_id']
        assert i not in existing and 358 <= i < 924 and mech_out[12+i] == 0
        assert m['stored_effect'] not in effects and m['stored_effect'] + 4 == m['effect']
        effects.add(m['stored_effect'])
        fn = FUNCTIONS[num]
        template, source, rules_id = templates[fn]
        assert 1 <= fn <= 354 and fn == int.from_bytes(template[28:30], 'big')
        move_out += new_row(m, template)
        mech_out[12+i] = m['category_byte']
        links.append(dict(national=num, move=m['name'], native_fn=fn,
                           base_chunk=source, base_rules_id=rules_id))
    assert len(parse_moves(move_out)) == 494
    return bytes(move_out), bytes(mech_out), links


def read_chunks(f):
    assert f.read(16) == struct.pack('>4sIII', b'CPKM', 2, 16, 0)
    chunks = {}
    for _ in range(16):
        tag, size = struct.unpack('>4sI', f.read(8))
        assert tag not in chunks and not size % 4
        chunks[tag] = (f.tell(), size)
        f.seek(size, 1)
    assert f.tell() == os.fstat(f.fileno()).st_size < 4095 << 20
    return chunks



def get_metadata(npm):
    js = '''
    const {Dex}=require(process.argv[1]);
    const nums=JSON.parse(process.argv[2]);
    const moves=nums.map(n=>Dex.mod(n<742?'gen7':'gen9').moves.all().find(m=>m.num===n));
    console.log(JSON.stringify(moves));
    '''
    dex=json.loads(subprocess.check_output(['node','-e',js,str(npm/'node_modules/@pkmn/dex'),
                                             json.dumps(sorted(FUNCTIONS))],text=True))
    rows=[]
    for i,(n,m) in enumerate(zip(sorted(FUNCTIONS),dex,strict=True)):
        require(m and m['exists'] and m['num']==n,'Missing move '+str(n))
        category=m['category'].lower()
        power = 1 if category != 'status' and not m['basePower'] else m['basePower']
        accuracy = 0 if m['accuracy'] is True else m['accuracy']
        code, detail, range_key = TARGETS[m['target']]
        # gen7 inherits a gen8 evasion secondary through this dex's generic
        # merge. In Let's Go the move instead crits, as the gen7 text says.
        secondary = None if n == 729 else m.get('secondary')
        if n == 729:
            assert m['willCrit'] and 'crits' in m['shortDesc']
        chance = (secondary or {}).get('chance', 0)
        flags = projected_flags(m)
        assert set(flags) == set(FLAGS)
        row = dict(
            id=n+20, game_name=m['name'].upper(), name=m['name'], national=n,
            type=m['type'], power=power,
            accuracy=accuracy, pp=m['pp'], priority=m['priority'], category=category,
            target_code=code, shadow=False, zmove=False,
            target_detail=detail,
            effect=700+i, stored_effect=696+i, rules_id=n+3, chance=chance,
            type_code=TYPES.index(m['type']), category_byte=CATEGORIES[category],
            dex_target=m['target'], flags=flags, dex_flags=m['flags'],
            secondary=secondary, will_crit=bool(m.get('willCrit')),
            drain=m.get('drain'), multihit=m.get('multihit'),
            description=m['shortDesc'].replace('×', 'x'),
            generation=7 if n < 742 else 9)
        rows.append(row)
    return rows



def extend(src,dest):
    with tempfile.TemporaryDirectory(dir=dest.parent) as folder:
        root=Path(folder)
        for name in ('package.json','package-lock.json'):
            shutil.copyfile(here.parent/'later-tables'/name,root/name)
        subprocess.run(['npm','ci','--ignore-scripts','--no-audit','--no-fund','--no-progress',
                        '--registry=https://registry.npmjs.org'],cwd=root,check=True)
        metadata=get_metadata(root)
    with src.open('rb') as f:
        sections=read_chunks(f)
        def read(key):
            offset,size=sections[key]
            f.seek(offset)
            return f.read(size)
        moves,mech,links=changed_chunks(read(b'MOVE'),read(b'MECH'),metadata)
        changed={b'MOVE':moves,b'MECH':mech}
        f.seek(0)
        with dest.open('xb') as out:
            out.write(f.read(16))
            for key,(offset,size) in sections.items():
                f.seek(offset)
                out.write(struct.pack('>4sI',key,len(changed[key]) if key in changed else size))
                if key in changed:out.write(changed[key])
                else:
                    while size:
                        data=f.read(min(8<<20,size))
                        require(data,'Incomplete roster data')
                        out.write(data)
                        size-=len(data)
    print('Compiled 494 moves with 39 custom effect routes',flush=True)
