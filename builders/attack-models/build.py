"""The three-dimensional things that Sword's and Scarlet's moves bring along (hands, jaws, shells, clubs, gears, anchors): the section of the move models.

The first edition's pack of effects gives the section with geometry, skins and motions. Made anew from the games: the joints' motions (reanim.py), the materials
(matspec.py, scarletlooks.py), the places (placing.py), how far a model reaches (reach.py) and what a move does to the whole picture (screens.py)."""
import json
from pathlib import Path
import struct
import sys

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here.parents[1])]
from tools.common import require, sha  # noqa: E402

NAME = 'models.dmmd'
KNOWN = '2cfeeeab9f259af18ae389527899e769620c7e52b1f5a96e404ad55af5cd3d69'      # what this edition was made with
MODELS, KEYS = 108, 582
PAINTED = 46        # of these the materials are made anew
GIANTS = 19         # the first models are the Max Moves': attack-max makes them


def looks(sec):
    """the materials"""
    import gmm
    import matspec
    import reanim
    import remat
    import scarletlooks
    known = {}
    for i in range(GIANTS, sec.nm):
        whole = sec.name(i).split('@')[0]
        name = whole.split('/')[-1]
        if sec.models[i][8] & 1:
            continue
        if whole in matspec.SWORD:
            known[name] = known.get(name) or matspec.SWORD[name]()
            meshes = gmm.sword.read_model(reanim.model(name))['meshes']
        elif name in scarletlooks.MODELS:      # (called by their move: move-912/ew0912_press)
            known[name] = scarletlooks.spec(name)
            meshes = remat.meshes(sec.models[i], sec.lowpart[i], sec.gxpart[i])
        else:
            continue
        sec.models[i], sec.lowpart[i], sec.gxpart[i] = remat.rebuild(name, sec.models[i], sec.lowpart[i], known[name], meshes)


def places(sec):
    """where they stand, and which of them reach from one Pokemon to the other"""
    import placing
    import reach
    asset, names = placing.ordinary(), [sec.name(i) for i in range(sec.nm)]
    for key in sec.keys:
        if key['name'].startswith('move-') and key['objs']:
            placing.of_size(asset, key['name'], key['objs'], names)
            rows = placing.rows_of(asset, key['name'])
            if rows is not None:
                placing.events(key['name'], key['objs'], names, rows)
    reach.mark(sec, GIANTS)


def build(ctx, dest):
    import movemodels
    movemodels.prepare(ctx, Path(ctx['parts']) / 'tools')
    import reanim
    import screens
    from section import Sec, load_section, write_section
    sec = Sec(load_section(Path(ctx['stages']['11g-effects']) / 'moves-ptcl-13.bin'))
    require((sec.nm, len(sec.keys)) == (MODELS, KEYS),
            "The first edition's pack has %d move models for %d keys, not %d for %d." % (sec.nm, len(sec.keys), MODELS, KEYS))
    reanim.every(sec, GIANTS)
    looks(sec)
    places(sec)
    print('Move models: materials and places', flush=True)
    source = screens.Source()
    print('Move models: %d moves with the fades and plates of their script' % screens.renew(sec, source), flush=True)
    screens.stage(sec, source)
    dest.mkdir(parents=True, exist_ok=True)
    (dest / NAME).write_bytes(write_section(sec))
    check(dest / NAME)


def check(path):
    """read the result back"""
    from section import Sec
    sec = Sec(path.read_bytes())
    require((sec.nm, len(sec.keys)) == (MODELS, KEYS), 'Move models are missing.')
    painted = 0
    for i in range(sec.nm):
        low = sec.lowpart[i]
        at, = struct.unpack_from('>I', low, 0x28)      # (the block of remat.py)
        require(len(sec.gxpart[i]) == sec.models[i][7] and (not at or low[at:at + 4] == b'MX01'), 'The move model %s is not whole.' % sec.name(i))
        painted += at > 0
    require(painted == PAINTED, '%d move models have materials of their own, not %d.' % (painted, PAINTED))
    print('Move models: %s' % ('same as in this edition' if sha(path) == KNOWN else 'not the same as in this edition'), flush=True)


if __name__ == '__main__':
    job = json.loads(Path(sys.argv[1]).read_text())
    build(job, Path(job['dest']))
