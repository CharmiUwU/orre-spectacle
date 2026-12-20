"""Render the eleven multi-stage effect keys."""
import sys,subprocess
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import scan
scan.extract()
for f in ['prep','build_ptcl','double','multi','special','nihil']:
    subprocess.run([sys.executable,'-I','-B',here/(f+'.py')],check=True,cwd=scan.D)
import json,polish
for dst in sorted((scan.D/'deliver/keys').glob('move-*')):
    if dst.name=='move-906':continue
    src=dst/'ptcl.bin'
    src.write_bytes(polish.adapt(src.read_bytes())[0])
    place=dst/'placements.json'
    data=json.loads(place.read_text())
    for s in data['sets']: polish.place(s)
    place.write_text(json.dumps(data))
