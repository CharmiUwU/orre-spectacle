"""Bake ordinary Scarlet timelines, camera rows, effects and props."""
import sys, os, subprocess, json,runpy
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import locate, shots
out=Path(os.environ['ORRE_RUN'])/'ordinary'
sv=out/'scarlet'
sv.mkdir(parents=True,exist_ok=True)
seq=out/'scarletseq/deliver'
def step(name):
    subprocess.run([sys.executable,'-I','-B',here/(name+'.py')],cwd=sv,check=True)
step('extract')
from scarlet import read
fs=locate.arc('scarlet-upd')
suffix=runpy.run_path(str(locate.builders/'ordinary/build.py'))['suffix']
for n in [row['national'] for row in locate.plan]+[10905,20873,30873,40873,20904,30904,40904,50904]:
    stem='ew%04d'%(n%10000)+('_'+suffix[n] if n in suffix else '')
    data=read(fs,n,stem)
    data['script']=stem+'.trtml'
    folder=seq/('charge' if n==10905 else 'variants' if n>=10000 else 'events')
    folder.mkdir(parents=True,exist_ok=True)
    (folder/('%s.json'%(905 if n==10905 else n))).write_text(json.dumps(data))
    shots.save(data,seq/f'keys/move-{n}')
step('propmesh')
step('place')
step('all')
