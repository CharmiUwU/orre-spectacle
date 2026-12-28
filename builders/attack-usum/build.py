"""The last old moves, as Ultra Sun and Scarlet show them: 48 of Ultra Sun and three that only Scarlet has.

    zfx-classic.bin      Ultra Sun's scenes, 55 rows: turns of preparation, further hits and hurts at the end of a turn have their own
    table-classic.bin    a row for every one of them and of Scarlet's three
    fx-classic.bin       the sounds
    ptcl-classic.bin     the effects of Scarlet's three

attack-join puts them behind the moves of the other stages (merge_usum.py). All of it takes some seconds, so nothing is kept between runs."""
from concurrent.futures import ProcessPoolExecutor
import json
from multiprocessing import get_context
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
from tools.common import require, sha

BANK, TABLE, SOUNDS, PACK = 'zfx-classic.bin', 'table-classic.bin', 'fx-classic.bin', 'ptcl-classic.bin'
OWN = 20000                                         # the bank's number of a row is its number in the table and this
SETS = {'move-166': 2, 'move-294': 1, 'move-354': 3}
# The files of 11n. Builds of vgmstream-cli round differently: with another one than the one used then, a few samples of Scarlet's
# three sounds are one step of 65,536 higher or lower.
KNOWN = {
    BANK: '1105ecbd16a3cf5ed342185adc1e26469d6278a5a9b0ac83a1ab8e4ee2fa35d0',
    TABLE: '1d34e2e6cd8351a7b8788c3d1b75d97254c6845692ef9cf1301a0f36aa1fd0b0',
    SOUNDS: '9709a93c18f162c71a3d1f39bbae84d87e787edc5982c39c8a3c0a39efcf6a95',
    PACK: 'af8d118da3a652c23bfc9cb7184ff3820de5f434017d186bf609a496c2667adc',
}


# Each step has a process of its own: the folders they use have modules of the same names.

def scenes(ctx, tmp, dest):
    """the bank -> what the table says of its rows"""
    import usum_paths
    usum_paths.prepare(ctx)
    import cues
    import effects_bank
    import usum_scripts
    choices = usum_scripts.CHOICES
    cartridge = usum_scripts.Cartridge(ctx['usum'])
    given = usum_scripts.scenes(cartridge)
    data, notes = effects_bank.bank(cartridge, given, tmp)
    (dest / BANK).write_bytes(data)
    print('\n'.join(notes), flush=True)
    rows = []
    for number, scene in given.items():
        when = cues.cues(scene)
        rows.append(dict(number=number, kind=scene.kind, ticks=when.ticks, hit=when.hit, user=when.user, target=when.target, alone=scene.alone,
                         spread=number in choices['spread'], all_hits=number in choices['all_hits']))
    return rows


def sounds(ctx, tmp, dest):
    """{number: samples of the two sides}: Ultra Sun's are the same for both"""
    import usum_paths
    usum_paths.prepare(ctx)
    import usum_scripts
    import usum_sound
    cartridge = usum_scripts.Cartridge(ctx['usum'])
    usum_sound.load(cartridge)
    given = usum_scripts.scenes(cartridge)
    made = {scene: usum_sound.samples(scene) for scene in dict.fromkeys(given.values())}
    print(f"{len(made)} of Ultra Sun's sounds", flush=True)
    return {number: [made[scene]] * 2 for number, scene in given.items()}


def scarlet(ctx, tmp, dest):
    import scarlet_moves
    made = scarlet_moves.build(ctx, tmp, dest / PACK)
    print("Scarlet's Sketch, Tail Glow and Psycho Boost", flush=True)
    return made


def check(dest):
    """the finished files, read back: they are whole and belong together"""
    sys.path[:0] = [str(HERE.parent / name) for name in ('attack-bake', 'attack-sound')]
    import dmpl
    import dmxk
    import hostcheck
    from movefiles import read_sounds, read_table, text
    import zbank
    rows, _ = read_table(dest / TABLE)
    heard = {(text(s[0]), s[1]): s for s in read_sounds(dest / SOUNDS)}
    bank = {r[0] - OWN: r for r in zbank.rows((dest / BANK).read_bytes())}
    pack = dmxk.load(dest / PACK)
    require((len(rows), len(heard), len(bank)) == (58, 116, 55), f'{len(rows)} moves, {len(heard)} sounds and {len(bank)} scenes: not all is there')
    require(hostcheck.faults(dest / BANK) == 0, 'The player would refuse some of the scenes')
    samples = (dest / SOUNDS).read_bytes()
    for r in rows:
        name = text(r[2])
        require(r[7] != 3 or (bank[r[0]][2], bank[r[0]][3]) == (r[3], r[4]), f'{name}: table and bank have other times')
        for side in (0, 1):
            sound = heard[name, side]
            start, end = sound[5], sound[5] + 4 * sound[6]
            require(sound[3] == r[3] and abs(sound[6] - r[3] * sound[4] / 60) < 1, f'{name}: a sound of another length')
            require(end <= len(samples) and any(samples[start:end]), f'{name}: a sound is silent or cut short')
    require({k: len(p['sets']) for k, p in dmpl.read(pack['place']).items()} == SETS and [k['name'] for k in pack['keys']] == list(SETS),
            'The effects of a move of Scarlet are missing')


def build(ctx, dest):
    dest.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp, \
            ProcessPoolExecutor(min(3, int(ctx['jobs'])), mp_context=get_context('spawn'), max_tasks_per_child=1) as pool:
        folders = [Path(tmp) / step.__name__ for step in (scenes, sounds, scarlet)]
        for folder in folders:
            folder.mkdir()
        rows, heard, (more, others) = [f.result() for f in [pool.submit(step, ctx, folder, dest)
                                                            for step, folder in zip((scenes, sounds, scarlet), folders)]]
    import usum_tables
    usum_tables.table(dest / TABLE, [usum_tables.row('usum', **r) for r in rows] + [usum_tables.row('scarlet', **r) for r in more])
    usum_tables.sounds(dest / SOUNDS, {r['number']: r['ticks'] for r in rows + more}, {**heard, **others})
    check(dest)
    for name, known in KNOWN.items():
        print(name, 'has the bytes of 11n' if sha(dest / name) == known else 'has other bytes than in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text())
    build(context, Path(context['dest']))
