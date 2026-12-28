"""What all trainers have in common, made once: hands.bin, and a folder with everything node reads besides the trainer's own model. In it lie the
launcher's scripts with launcher.patch in them, the hands of Sword's trainer and three of XD's heroes."""
from contextlib import closing
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BUILDERS = HERE.parent
FOLDERS = 'z-newest', 'z', 'z-body', 'max', 'gmax-models'
# A battle's motions are those of Red (boy) or Leaf (girl); the dances and the Dynamax throw are made for the joints of Wes.
HEROES = dict(boy='pkx_akami_m_a1.fsys', girl='pkx_akami_f_a1.fsys', wes='pkx_ken_a1.fsys')


def launcher(ctx, folder):
    shutil.copytree(Path(ctx['launcher']) / 'src', folder, ignore=shutil.ignore_patterns('assets'))
    # (git is not to look for a repository around the work folder: it would skip all that is not in there)
    alone = dict(os.environ, GIT_CEILING_DIRECTORIES=str(folder.parent))
    subprocess.run(['git', 'apply', HERE / 'launcher.patch'], cwd=folder, env=alone, check=True)


def make(ctx, kit, hands):
    """kit: the folder, hands: where hands.bin goes. This runs in a process of its own: the folders it uses have modules named like others here."""
    sys.path[:0] = [str(BUILDERS / name) for name in FOLDERS]
    sys.path.append(str(Path(ctx['launcher']) / 'scripts/3ds2pkx'))
    from tools.gcdisc import Disc, Fsys
    kit.mkdir()
    launcher(ctx, kit / 'src')
    with tempfile.TemporaryDirectory(dir=ctx['parts'], prefix='hands-') as temp:
        runpy.run_path(str(BUILDERS / 'gmax-models/build.py'))['compile_tools'](ctx, Path(temp))
        os.environ.update(SWORD_BIN=str(Path(ctx['sword']) / 'bin'), MAX_WORK=temp)
        import dance_hands
        import hands_file
        import sword_hands
        import throw
        import zsource
        (kit / 'hand-shapes.json').write_text(json.dumps(sword_hands.shapes()))
        with zsource.rom3ds.Rom3DS(ctx['usum']) as zsource.cartridge:
            clips = [*dance_hands.clips(), sword_hands.throw()]
        disc = Disc(ctx['xd'])
        with closing(disc.f):
            for name, file in HEROES.items():
                archive = Fsys(disc.read(file))
                (kit / f'{name}.pkx').write_bytes(archive.extract(archive.entries[0]))
            hands_file.write(hands, clips, *throw.balls_of(disc, temp))
