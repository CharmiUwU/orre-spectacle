"""The Z-Moves of the new edition: the files of the first one, as Ultra Sun itself plays them.

    zfx-ordinary.bin      the scenes of the Z-Moves and of the ordinary moves out of Ultra Sun, 114 rows
    z-body.bin            the bodies' own motions in the signature Z-Moves for the newest looks, and the Z-Power on a Pokemon
    trainer-z.bin         the trainers' dances and throws
    mega-evolution.bin    Mega Evolution and Primal Reversion

attack-join puts the first with the scenes of other moves and goes over all of them with finish.py of this folder.
The looks of the users are kept between runs, the rest takes one or two minutes."""
from concurrent.futures import ProcessPoolExecutor
import json
from multiprocessing import get_context
import os
from pathlib import Path
import struct
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
sys.path[:0] = [str(HERE), str(HERE.parents[1])]
from tools.common import require, sha

EFFECTS, BODIES, TRAINERS, MEGA = 'zfx-ordinary.bin', 'z-body.bin', 'trainer-z.bin', 'mega-evolution.bin'
FIRST = {EFFECTS: ('11g-effects', 'zfx-ordinary-4.bin'), BODIES: ('11g-z', 'z-body-4.bin'), MEGA: ('11g-mega', 'mega-evolution-4.bin')}
KNOWN = {                                           # the files of 11n
    EFFECTS: '24e60fe4fe6f27f513fd491c8f065a4504260fefdb35b07352ec93a62cc68190',
    BODIES: '8b0a53763f061bf5c08dc17990cb065bbd5e9ed9e2d4181c65827da17c1a9ba6',
    TRAINERS: 'dfe55232e67ca6259c8da9354d15e01046d409e7f1a1923d33700a96180dd195',
    MEGA: 'd0ecd1b8aad1fbcd22d9b4e696aee8b3a4838596014c5dbc2489495c24e51e95',
}


def first(ctx, name):
    """a file of the first edition"""
    stage, file = FIRST[name]
    return Path(ctx['stages'][stage]) / file


# Each step has a process of its own: the folders they use have modules of the same names.

def paths(ctx, *folders):
    sys.path[:0] = [str(BUILDERS / name) for name in ('attack-usum', *folders)]
    import usum_paths
    usum_paths.prepare(ctx)
    import usum_scripts
    return usum_scripts.Cartridge(ctx['usum'])


def looks(ctx, tmp, dest):
    """the looks of the users without what the newest tree's plug-ins do: the player finds a row by the joints that all of them have"""
    sys.path.insert(0, str(BUILDERS / 'newest-tree'))
    from looks import convert_looks
    users = {user['look'] for user in json.loads((HERE / 'users.json').read_text())}
    rows = [row for row in json.loads((BUILDERS / 'newest-tree/looks.json').read_text()) if row['sub'] in users]
    convert_looks(ctx, rows, tmp / 'looks', plugins=())


def effects(ctx, tmp, dest):
    os.environ.update(ORRE_CARTRIDGE=str(ctx['usum']), ORRE_SCRIPTS=str(Path(ctx['launcher']) / 'scripts/3ds2pkx'))      # (for exposure.py)
    cartridge = paths(ctx, 'z', 'z-body', 'z-effects/signature')
    import zexact
    import zlight
    import zmarks
    import zparticles
    import zscenes
    bank, models, own = zscenes.converted(cartridge, first(ctx, EFFECTS).read_bytes())
    print('The scenes are as the scripts have them', flush=True)
    bank, notes = zlight.lit(cartridge, bytes(bank), models)
    print('\n'.join(notes), flush=True)
    bank = bytearray(bank)
    zmarks.marked(cartridge, bank, own)
    zexact.stages(cartridge, bank, own)
    zparticles.order(bank, zparticles.Sets(cartridge))
    (dest / EFFECTS).write_bytes(bank)
    print('The models have their light, their joints and their stages', flush=True)


def bodies(ctx, tmp, dest):
    cartridge = paths(ctx, 'z-body', 'newest-corrections')
    import battle
    battle.rom = cartridge.rom
    import zbodies
    import zglow
    clips = zbodies.file(zbodies.rows(first(ctx, BODIES), tmp / 'looks'))
    (dest / BODIES).write_bytes(zglow.glowing(cartridge.rom, clips, first(ctx, EFFECTS).read_bytes()))
    print('The bodies move the newest looks', flush=True)


def trainers(ctx, tmp, dest):
    paths(ctx, 'z', 'z-body')
    import ztrainer
    ztrainer.build(ctx, dest / TRAINERS, tmp)
    print('The trainers dance', flush=True)


def mega(ctx, tmp, dest):
    cartridge = paths(ctx)
    import zparticles
    scene = bytearray(first(ctx, MEGA).read_bytes())
    zparticles.fields(scene, zparticles.Sets(cartridge))
    (dest / MEGA).write_bytes(scene)
    print('The particles of Mega Evolution move as they should', flush=True)


def check(ctx, tmp, dest):
    """the finished files, read back"""
    paths(ctx)
    import hostcheck
    from zbank import rows
    scenes = rows((dest / EFFECTS).read_bytes())
    require(len(scenes) == 114 and all(r[2] and r[5] for r in scenes), f'{len(scenes)} of 114 scenes are there')
    require(hostcheck.faults(dest / EFFECTS) == 0, 'The player would refuse some of the scenes')
    data = (dest / BODIES).read_bytes()
    magic, version, count, table, size, glow = struct.unpack_from('<4s5I', data)
    require((magic, version, count, size) == (b'ZBP1', 1, 29, len(data)), 'The motions of the bodies are not all there')
    for i in range(count):
        _, joints, ticks, parents, poses = struct.unpack_from('<5I', data, table + 32*i)
        require(joints and ticks and max(parents + 4*joints, poses + 48*joints*ticks) <= glow, f'Motion {i} of the bodies is cut short')
    magic, moves, creatures = struct.unpack_from('<4s2I', data, glow)
    require((magic, moves, creatures) == (b'ZPG1', 71, 864), 'The Z-Power on the Pokemon is not all there')
    require(struct.unpack('<4s2I', (dest / TRAINERS).read_bytes()[:12]) == (b'ZDNC', 3, 51), 'Dances or throws of the trainers are missing')
    require((dest / MEGA).stat().st_size == first(ctx, MEGA).stat().st_size, 'The scene of Mega Evolution has another size')


def build(ctx, dest):
    dest.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=ctx['work'], prefix='z-newest-') as tmp:
        os.environ['TMPDIR'] = tempfile.tempdir = tmp               # (for the short-lived files of the readers, too)
        with ProcessPoolExecutor(min(3, int(ctx['jobs'])), mp_context=get_context('spawn'), max_tasks_per_child=1) as pool:
            for together in ([looks], [effects, bodies, trainers, mega], [check]):
                for step in [pool.submit(step, ctx, Path(tmp), dest) for step in together]:
                    step.result()
    for name, known in KNOWN.items():
        print(name, 'has the bytes of 11n' if sha(dest / name) == known else 'has other bytes than in 11n', flush=True)


if __name__ == '__main__':
    context = json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))
    build(context, Path(context['dest']))
