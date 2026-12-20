"""Derive 34 signature body tracks from Ultra Sun, XD and Battle Revolution."""
from pathlib import Path
import sys
import tempfile
import json
import subprocess
from contextlib import closing

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parent/'usum'),str(here.parents[1])]


def build(ctx, target):
    sys.path.insert(2,str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    import battle, native, zbody
    from tools.gcdisc import Disc
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        native.models=Path(ctx['mods'])/'pbr-models'
        if not native.models.is_dir():
            native.models=Path(tmp)/'models'
            job=Path(tmp)/'job.json'
            job.write_text(json.dumps(dict(ctx,numbers=list(native.MODEL),destination=str(native.models))))
            subprocess.run([sys.executable,'-I','-B',here.parent/'pbr-models/build.py',job],check=True)
        native.disc=Disc(ctx['xd'])
        with closing(native.disc.f), battle.rom3ds.Rom3DS(ctx['usum']) as battle.rom:
            rows=[zbody.bake(battle.rom,*pair)[0] for pair in zbody.bindings]
            rows.extend(native.bake_xd(z,flag) for flag in (False,True) for z in native.RIGS)
        target.parent.mkdir(parents=True,exist_ok=True)
        zbody.write(target,rows)
        checked=zbody.read(target)
        if len(checked)!=34 or len({v[0] for v in checked})!=17:
            raise ValueError('Incomplete signature Z-Move rigs.')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'z-body/z-body-4.bin')
