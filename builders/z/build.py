"""Prepare XD trainer clips, signature body tracks and the camera handoffs."""
from pathlib import Path
import sys
import tempfile
import json
import runpy
from contextlib import closing

here=Path(__file__).resolve().parent
ctx=json.loads(Path(sys.argv[1]).read_text())
target=Path(ctx['mods'])/'z'
sys.path[:0]=[str(here),str(here.parent/'z-body'),str(here.parents[1]),
             str(Path(ctx['launcher'])/'scripts/3ds2pkx')]
import zsource,dance,guest,check
from tools.gcdisc import Disc

target.mkdir(parents=True)
with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
    scratch=Path(tmp)
    zsource.disc=Disc(ctx['xd'])
    with closing(zsource.disc.f), zsource.rom3ds.Rom3DS(ctx['usum']) as zsource.cartridge:
        dance.main(scratch)
        guest.main(scratch)
        check.validate(scratch)
    import shutil
    shutil.copyfile(scratch/'trainer-z3.bin',target/'trainer-z3.bin')

runpy.run_path(str(here.parent/'z-body/build.py'))['build'](ctx,target/'z-body-4.bin')
