"""Prepare the three MGFX timelines, effects, form cries and enhanced jewel masks."""
import json
import subprocess
import sys
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parent/'usum'))
from effects import setup, sound

ctx=json.loads(Path(sys.argv[1]).read_text())
work, dest=setup(ctx,'mega')
path=ctx['usum']
import megafx, bake, rom3ds

sound(path,work,{1168:'mega-evolution',908:'primal-kyogre',909:'primal-groudon'})
(work/'levels.json').write_text(json.dumps({'mega-evolution':.1978,'primal-kyogre':.3263,'primal-groudon':.2557}))
bake.HERE=str(work.parent/'tools')
with rom3ds.Rom3DS(path) as rom:
    archive=rom.garc('/a/0/8/7')
    (work/'spbd').mkdir()
    for entry in bake.RESOURCES:
        (work/'spbd'/f'{entry:04d}.bin').write_bytes(archive.get_entry(entry))
particles=work/'particles.bin'
bake.bake(str(particles))
data,warnings=megafx.make(path,str(work),str(particles))
for warning in warnings:
    print(warning)
base=work/'unscaled.bin'
base.write_bytes(data)
exe=work/'emblems'
subprocess.run(['clang++','-std=c++17','-O2','-framework','CoreGraphics',here/'emblems.cc','-o',exe],check=True)
subprocess.run([exe,base,dest/'mega-evolution-4.bin'],check=True)
