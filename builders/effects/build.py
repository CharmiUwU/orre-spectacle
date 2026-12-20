"""Create the shared effects needed by the selected move families."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parents[1])]
from tools.common import write_json


def build(ctx):
    target=Path(ctx['mods'])/'effects'
    target.mkdir(parents=True,exist_ok=True)
    def visuals():
        runpy.run_path(str(here.parent/'z-effects/build.py'))['build'](ctx,target/'zfx-ordinary-4.bin')
    if set(ctx['packs']).intersection(('z','max','ordinary'))=={'z'}:
        from zaudio import build as audio
        audio(ctx,target/'z-audio.bin')
        visuals()
        return

    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        job=Path(tmp)/'effects.json'
        write_json(job,{**ctx,'audio_dest':str(target/'moves-fx-13.bin')})
        def stage(folder):
            subprocess.run([sys.executable,'-I','-B',here.parent/folder/'build.py',job],
                           cwd=tmp,check=True)
        with ThreadPoolExecutor(max_workers=1) as pool:
            particles=pool.submit(stage,'particles')
            stage('move-audio')
            visuals()
            particles.result()


if __name__=='__main__':
    build(json.loads(Path(sys.argv[1]).read_text()))
