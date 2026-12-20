import sys,json,subprocess
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import bake
D=Path.cwd()
paths=json.loads((D/'work/catalog.json').read_text())['keys']
for n in [int(s) for s in sys.argv[1:]] or [888,911,860,920,865,851,907,906]:
 print(n,flush=True)
 out=D/f'work/baked/{n}.bin'
 info=bake.bake(paths[str(n)],str(out))
 Path(str(out)+'.json').write_text(json.dumps(info,indent=1))
 print('wrote',out.name,out.stat().st_size,flush=True)
