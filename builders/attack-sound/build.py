"""The table and the sounds of all moves, before the common effects and Ultra Sun's older moves join them.

moves-table.bin   the rows of the first edition, then a row and the steps of hiding for each of Sword's older moves
moves-fx.bin      the sounds of the first edition, then two mixes for each of Sword's older moves: for a user on either side
hits.bin          the three sounds of a blow, which the battle plays as the HP bar begins to fall"""
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
from pathlib import Path
import shutil
import struct
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
import hits
from movefiles import SWORD, append_sounds, read_sounds, read_table, text, write_table
import sword_mix
from tools.common import require, sha

# the values of the scripts' conditions: those of the newer moves (max-audio/regular.py), and a user with an ordinary cry (27: 214)
CONDITIONS = {4: 63, 5: 64, 6: 66, 8: 100, 12: 61, 23: 173, 27: 214}
KINDS = {'physical': 1, 'special': 2, 'status': 3}
SILENT = {'move-144', 'move-164', 'move-267'}       # Transform, Substitute, Nature Power: their scripts play nothing
# the files of 11n, as they were before the join; another build of vgmstream-cli rounds single samples the other way
KNOWN = {'moves-table.bin': '685dfdcbdb6652297528638cb33c1c97d03ce55d9562cb78148244b25ac8f5fa',
         'moves-fx.bin': 'ecfc32d2dd3e30c62d98f3bda0b5597eb5764e2d6e927c20ff161140208dc453',
         'hits.bin': 'eef717eb84f71e00926372da5f57cdf2859f13187ea789d4b04ed9302fa75c1a'}


def older_rows(moves):
    """the table's rows and steps of hiding for Sword's older moves"""
    tick = lambda v: -1 if v is None else int(v)
    rows, hides = [], []
    for m in moves:
        require(m['source'] == 'sword' and len(m['key']) < 16, 'Unexpected move ' + m['key'])
        user, target = m['user_motion'], m['target_motion']
        rows.append((m['national'], bool(m['spread']) + 2 * bool(m['self']) + 4 * bool(m['one_timeline']), m['key'].encode('ascii').ljust(16, b'\0'),
                     m['frames'], tick(m['hit']), tick(user['frame']), KINDS.get(user['kind'], 0), SWORD,
                     tick(target['frame']), int(target['kind'] == 'damage'), 0))
        hides += [(m['national'], at, who, int(shown), 0) for at, (who, shown) in m['hide']]
    return rows, hides


def token(key, converter):
    """changes with whatever a move's mixes depend on"""
    digest = hashlib.sha256(json.dumps([converter, key['parts']]).encode())
    for name, _ in key['parts']:
        seq = sword_mix.script(name)
        digest.update(seq.data)
        for bank in sword_mix.banks(seq):
            digest.update(sha(Path(sword_mix.wwise.BANKDIR) / (bank + '.bnk')).encode())
    return digest.hexdigest()[:16]


def render(job):
    """both mixes of a move into one file: two lengths in bytes, then the samples"""
    key, path = job
    sounds = [sword_mix.side_mix(key['parts'], side, CONDITIONS) for side in (1, 2)]
    require({ticks for _, ticks in sounds} == {key['frames']}, f"{key['key']} has another length than its script")
    sides = sword_mix.pcm([samples for samples, _ in sounds])
    fresh = path.with_suffix('.new')
    fresh.write_bytes(struct.pack('<II', *map(len, sides)) + b''.join(sides))
    fresh.rename(path)


def places(ctx, keys, tools):
    """{key: the file for its two mixes}; anything else that an earlier run has left there goes"""
    parts = Path(ctx['parts'])
    converter = [sha(p) for p in [HERE / 'build.py', *sword_mix.SOURCES]]
    converter += [sha(Path(tools['BANKDIR']) / 'Init.bnk'), sha(Path(tools['VGM']).resolve())]
    done = {k['key']: parts / f"{k['key']}-{token(k, converter)}.mix" for k in keys}
    for old in parts.iterdir():
        if old.is_dir():
            shutil.rmtree(old)
        elif old not in done.values():
            old.unlink()
    return done


def read_mixes(path):
    raw = path.read_bytes()
    first, second = struct.unpack_from('<II', raw)
    require(len(raw) == 8 + first + second, f'{path.name} is cut short')
    return raw[8:8 + first], raw[8 + first:]


def check(dest, silent):
    """the finished files, read back: every row has its two sounds, of its own length"""
    rows, hides = read_table(dest / 'moves-table.bin')
    sounds = read_sounds(dest / 'moves-fx.bin')
    size = (dest / 'moves-fx.bin').stat().st_size
    require((len(rows), len(hides), len(sounds)) == (841, 923, 1878), f'{len(rows)} rows, {len(hides)} steps, {len(sounds)} sounds: not what they should be')
    require(len({r[0] for r in rows}) == len({r[2] for r in rows}) == len(rows), 'A move is in the table twice')
    require(silent == SILENT, f'Other moves without a sound: {sorted(silent)}')
    ticks = {(text(s[0]), s[1]): s[3] for s in sounds}
    require(len(ticks) == len(sounds) and all(32 <= s[5] and s[5] + 4 * s[6] <= size for s in sounds), 'Broken list of sounds')
    for r in rows:
        require(0 < r[3] and -1 <= r[4] <= r[3], f'Broken row {text(r[2])}')
        require(text(r[2]) in silent or [ticks.get((text(r[2]), side)) for side in (0, 1)] == [r[3]] * 2, f'{text(r[2])} has no sound of its length')


def build(ctx, dest):
    first = Path(ctx['stages']['11g-ordinary']) / 'moves-table-13.bin', Path(ctx['stages']['11g-effects']) / 'moves-fx-13.bin'
    classic = Path(ctx['stages']['attack-classic'])
    keys = json.loads((classic / 'keys.json').read_text())
    rows, hides = read_table(first[0])
    more_rows, more_hides = older_rows(json.loads((classic / 'work/moves.json').read_text()))
    require([text(r[2]) for r in more_rows] == [k['key'] for k in keys], 'keys.json and moves.json name other moves')
    tools, sequence = sword_mix.prepare(ctx['sword'], ctx['work'])
    done = places(ctx, keys, tools)
    todo = [(k, done[k['key']]) for k in keys if not done[k['key']].exists()]
    print(f'Sounds of {len(keys)} older moves, {len(todo)} to mix', flush=True)
    with tempfile.TemporaryDirectory(dir=ctx['parts']) as tmp, \
            ProcessPoolExecutor(int(ctx['jobs']), initializer=sword_mix.start, initargs=(tools, sequence, tmp)) as pool:
        for n, _ in enumerate(pool.map(render, todo), 1):
            if n % 100 == 0:
                print(f'{n} of {len(todo)} mixed', flush=True)
        blows = pool.submit(hits.render).result()

    dest.mkdir(parents=True)
    write_table(dest / 'moves-table.bin', rows + more_rows, hides + more_hides)
    silent = set()

    def older():
        for k in keys:
            sides = read_mixes(done[k['key']])
            if any(sides[0]):
                yield k['key'], k['frames'], sides
            else:
                silent.add(k['key'])
    append_sounds(first[1], dest / 'moves-fx.bin', older())
    hits.write(dest / 'hits.bin', blows)
    check(dest, silent)
    for name, known in KNOWN.items():
        print(name, 'has the bytes of 11n' if sha(dest / name) == known else 'has other bytes than in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
