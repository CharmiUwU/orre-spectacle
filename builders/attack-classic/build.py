"""What Sword's battle scripts hold for the older moves (1 to 354): keys, timing, effects, cameras and models."""
import json
import os
from pathlib import Path
import struct
import sys
import tempfile

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here.parent / 'attack-models'), str(here.parents[1])]
from tools.common import require, sha  # noqa: E402

# what this edition was made with
KNOWN = {
    'keys.json': '4b3e506760b0e8c473548d1859ee1d6c1401b9cff104d59bf0152129e0f4f15c',
    'work/moves.json': 'dfe775fcbbd333767d3539883794a0f675d7b94c7a01cb846333108bf28c9709',
    'effects/deliver/placements-8.json': '3f496b04404a698f55a573c42241b0a2c664f1cad7536f0e2fe881e399eb4283',
    'cameras/tracks.bin': '13dd34480bc4001649e00ccc4f8a4f51f2e7fcc0b67b03df7d0937b6d0149179',
    'cameras/tracks.json': '0bddca048d45d608b262df16c6ad6555f4aaabceef4789345daa66cc423700d6',
    'models/classic.dmmd': '1ea197dde061069f655c5adb1c80aeb7b8cc0e710d66971ab3734b2f224e200c',
    'models/attachments.json': 'edcbe9f6ff83abab46935bb2e10535c7ee96e5048762185f999fc3e9cd4facef',
    'models/materials.json': '0a745d6ba02c395dcc3f4659a293f852ae6eb8d3e2a06cc8869aebc493b7c389',
    'work/motions-of-models.json': 'e8dec2b900b894e821ac03d4fd53bc0756ec08dc245db2a53bd43d1cd95d1461',
}
KEYS, MOVES, SETS, TRACKS, MODELS = 327, 301, 1097, 482, 87
GAME = ('bin/battle/waza/sequence', 'bin/battle/waza/camera', 'bin/archive/battle/effect', 'bin/pml/waza',
        'bin/message/English/common/wazaname.dat')


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else data.encode())


def tables(dest):
    """everything but the models; returns the rows of keys.json"""
    import archives
    import camera_tracks
    import choice
    import dex
    import keys
    import moves
    import places
    names = dex.load()
    rows = keys.make(names)
    found = len(rows), len({k['national'] for k in rows})
    require(found == (KEYS, MOVES), 'Sword has scripts for %d animations of %d older moves, not for %d of %d.' %
            (*found, KEYS, MOVES))
    write(dest / 'keys.json', json.dumps(rows, indent=1))
    write(dest / 'work/moves.json', json.dumps(moves.make(rows, names, choice), indent=1))
    print('Older moves: %d animations of %d moves' % found, flush=True)
    placed = places.make(rows, choice)
    sets = [(k, s) for k in rows for s in placed[k['key']]['sets']]
    require(len(sets) == SETS, 'The scripts of the older moves start %d effects, not %d.' % (len(sets), SETS))
    for k, s in sets:
        require((archives.folder() / (s['pack'] + '.gfpak')).is_file(), 'Sword has no effect archive ' + s['pack'])
        require(0 <= s['start'] <= s['end'] <= k['frames'], '%s: the effect %s lies outside the move.' % (k['key'], s['pack']))
    write(dest / 'effects/deliver/placements-8.json', json.dumps(dict(step='classic', keys=placed), indent=1))
    print('Older moves: %d effects placed' % len(sets), flush=True)
    blob, index = camera_tracks.make(rows, choice)
    require(len(index) == TRACKS and len(blob) == sum(t['size'] for t in index),
            'The older moves have %d camera tracks, not %d.' % (len(index), TRACKS))
    write(dest / 'cameras/tracks.bin', blob)
    write(dest / 'cameras/tracks.json', json.dumps(index, indent=0))
    print('Older moves: %d camera tracks' % len(index), flush=True)
    return rows


def models(ctx, dest, rows):
    """the models that the older moves bring along, by the tools of attack-models"""
    import choice
    import movemodels
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        movemodels.prepare(ctx, tmp)
        import scripted
        scripted.build(ctx, dest, rows, choice)
    head = struct.unpack('>4s7I', (dest / 'models/classic.dmmd').read_bytes()[:32])
    require(head[0] == b'DMMD' and (head[2], head[4]) == (MODELS, KEYS), 'There are %d models for %d keys, not %d for %d.' %
            (head[2], head[4], MODELS, KEYS))


def compare(dest):
    lost = [name for name in KNOWN if not (dest / name).is_file()]
    require(not lost, 'The older moves lack ' + ', '.join(lost))
    other = [name for name, want in KNOWN.items() if sha(dest / name) != want]
    print('Older moves: same as in this edition' if not other else
          'Older moves: not the same as in this edition: ' + ', '.join(other), flush=True)


def build(ctx, dest):
    for name in GAME:
        require((Path(ctx['sword']) / name).exists(), 'Sword lacks ' + name)
    os.environ.update(ORRE_SWORD=ctx['sword'], ORRE_SEQ=str(dest))
    dest.mkdir(parents=True, exist_ok=True)
    models(ctx, dest, tables(dest))
    compare(dest)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
