"""Measure each arena to keep the attack camera in front of the stadium walls."""
import hashlib
import sys
import json
import os
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parents[1])]
from tools.gcdisc import Disc, Fsys
from tools.common import require, sha


def archives(ctx):
    rows=json.loads((here/'venues.json').read_text())
    disc=Disc(ctx['xd'])
    try:
        lookup={k.lower():k for k in disc.files}
        for key,name in rows.items():
            fs=Fsys(disc.read(lookup[name.lower()]))
            room,=[e for e in fs.entries if e.type==1]
            yield int(key),room.name+'.1',fs.extract(room)
    finally:
        disc.f.close()
    if 'stadiums' in ctx['packs']:
        with (Path(ctx['mods'])/'stadiums/stadiums-6.bin').open('rb') as stream:
            require(stream.read(12)==struct.pack('>8sI',b'XDSTAGE1',53),'Expected all 53 venues.')
            for i in range(66,119):
                header=stream.read(96)
                a,b=struct.unpack_from('>II',header,56)
                require(0<a<64000000,'Invalid arena size')
                yield i,f'row_{i:03}.rdat',stream.read(a)
                stream.seek((-a)%32+((b+31)&~31),1)
            require(not stream.read(1),'Unexpected final stadium data')


def build(ctx,target):
    import numpy as np
    src=Path(ctx['launcher'])/'scripts/3ds2pkx'
    work=Path(ctx['work'])
    tools=work/'room-tools'
    tools.mkdir(exist_ok=True)
    sys.path.insert(0,str(src))
    import make_models
    pins=json.loads((src/'downloads.json').read_text())
    os.environ['GAMECUBE_ADDON']=str(work/'pbr-tools/addon')
    addon=make_models.addon(pins,str(tools))
    sys.path[:0]=[str(src/'stubs'),str(addon)]
    sys.modules.pop('sitecustomize',None)
    import sitecustomize, room_clear
    cache=tools/hashlib.sha256((sha(here/'room_clear.py')+sha(here/'hsd_survey.py')).encode()).hexdigest()[:16]
    cache.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp, ThreadPoolExecutor(max_workers=1) as pool:
        for row,name,data in archives(ctx):
            require(Path(name).name==name,'Invalid room name')
            path=Path(tmp)/name
            file=cache/(hashlib.sha256(data).hexdigest()+'.npy')
            if not file.exists():
                path.write_bytes(data)
                profile=pool.submit(lambda:room_clear.profile(room_clear.points(str(path)))).result()
                with tempfile.NamedTemporaryFile(dir=cache,delete=False) as f:
                    np.save(f,profile)
                os.replace(f.name,file)
                path.unlink()
            array=np.load(file,allow_pickle=False)
            require(array.shape==(72,6) and np.isfinite(array).all(),'Invalid camera profile')
            np.save(Path(tmp)/f'clear_{row}.npy',array)
            print(f'Arena {row} measured',flush=True)
        target.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run([sys.executable,'-I','-B',here/'rooms_inc.py',tmp,target],check=True)


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'rooms/gmm_rooms.inc')
