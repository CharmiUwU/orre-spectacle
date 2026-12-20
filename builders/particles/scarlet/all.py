"""Transcode exact Scarlet VFXBs into isolated MPTC keys. Run after extract.py."""
import sys, json, time, traceback
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import bake, textures
from place import VARIANTS

catalog = json.load(open('work/catalog.json'))
errors = {}
for key in (sys.argv[1:] or [*catalog['keys'],'10905',*VARIANTS]):
    try:
        t = time.monotonic()
        packs = catalog['keys'][key]['packs'] if int(key)<10000 else sorted({s['pack'] for s in json.load(open(f'deliver/keys/move-{key}/placements.json'))['sets']})
        out = Path(f'deliver/keys/move-{key}')
        out.mkdir(exist_ok=True, parents=True)
        print('baking', key, packs, flush=True)
        tmp = out/'ptcl.tmp'
        info = bake.bake(packs, str(tmp))
        tmp.replace(out/'ptcl.bin')
        info['file']=str(out/'ptcl.bin')
        (out/'ptcl.bin.json').write_text(json.dumps(info,indent=1))
        print('done', key, round(time.monotonic()-t,2), flush=True)
    except Exception as ex:
        traceback.print_exc()
        errors[key] = repr(ex)
    finally:
        textures._cache.clear()
print('errors', errors)
if errors:
    sys.exit(1)
