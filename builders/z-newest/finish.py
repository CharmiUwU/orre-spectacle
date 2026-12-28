"""The steps on the joined bank of Ultra Sun's scenes: the Z-Moves, the ordinary moves of the first edition and the old moves.

They bring in what Ultra Sun's own program does and the converters of the rows left out.  Every step is over all rows, and a second
run changes nothing.

  from finish import finish
  finish(ctx, joined, dest)          ctx: the dictionary of tools/stages.py; joined, dest: paths
"""
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'attack-usum')]


def finish(ctx, joined, dest):
    """in a process of its own, so that the modules of several folders cannot take each other's names"""
    job = json.dumps(dict(usum=str(ctx['usum']), launcher=str(ctx['launcher']), joined=str(joined), dest=str(dest)))
    subprocess.run([sys.executable, '-I', '-B', __file__, job], check=True)


def steps(ctx):
    import usum_paths
    usum_paths.prepare(ctx)
    import usum_scripts
    import zbank
    import zcloth
    import zcuts
    import zkids
    import zmaterials
    import zparticles

    cartridge = usum_scripts.Cartridge(ctx['usum'])
    bank = bytearray(Path(ctx['joined']).read_bytes())
    count = len(zbank.rows(bank))
    sets, models = zparticles.Sets(cartridge), zmaterials.sources(bank, cartridge)
    zparticles.order(bank, sets)
    zmaterials.uv(bank, models)
    zparticles.births(bank, sets)
    zmaterials.prio(bank, models)
    zparticles.fields(bank, sets)
    bank = bytearray(zkids.add(bank, sets))
    zparticles.alpha(bank, sets)
    zparticles.ways(bank, sets)
    zcloth.shade(bank, cartridge)
    zcuts.trim(bank)
    dest = Path(ctx['dest'])
    part = dest.with_name(dest.name + '.part')
    part.write_bytes(bank)
    part.replace(dest)
    print(f'  {count} scenes finished, {len(bank)} bytes', flush=True)


if __name__ == '__main__':
    steps(json.loads(sys.argv[1]))
