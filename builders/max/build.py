"""Compile the G-Max forms and sample both player throws, the ball and particles."""
import json
import sys
import struct
import tempfile
import shutil
import runpy
import os
from pathlib import Path

here=Path(__file__).resolve().parent
models=here.parent/'gmax-models'
sys.path[:0]=[str(here),str(here.parents[1]),str(here.parent/'z-body'),str(here.parent/'z'),str(models)]
from tools.common import require,verify
from tools.gcdisc import Disc


def build(ctx,dest):
    src=Path(ctx['mods'])/'max-forms'
    verify(src)
    assets=dest/'max-assets'
    assets.mkdir(parents=True)
    for name in ('wideuse-2.bin','gigantamax-3.bin'):
        shutil.copyfile(src/name,dest/name)
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        sys.path.append(str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
        runpy.run_path(str(models/'build.py'))['compile_tools'](ctx,Path(tmp))
        os.environ.update(SWORD_BIN=str(Path(ctx['sword'])/'bin'),MAX_WORK=tmp)
        from scene import max_scene,max_ball,max_particles,motion
        import zsource
        scene=Path(tmp)/'max_scene.zip'
        max_scene.export(scene)
        print('Read Max activation scripts',flush=True)
        (assets/'camera.bin').write_bytes(motion.framed_camera(scene))
        zsource.disc=Disc(ctx['xd'])
        try:
            poses=[motion.bake('michael',.087,'p2'),motion.bake('wes',.108,'p1')]
        finally:
            zsource.disc.f.close()
        (assets/'throw.bin').write_bytes(b'XDMO'+struct.pack('<III',1,2,450)+b''.join(poses))
        actor=assets/'max-ball.ract'
        max_ball.write(actor,scene)
        print('Sampled trainer and ball poses',flush=True)
        max_particles.build(scene,assets/'eg_ball01.mptf',actor_path=actor)
        for name,size in [('camera.bin',239648),('throw.bin',3197440),('max-ball.ract',39759224),
                          ('eg_ball01.mptf',93461108)]:
            require((assets/name).stat().st_size==size,'Unexpected activation file '+name)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'max')
