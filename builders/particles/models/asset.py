"""Build ordinary model data from supplied Sword scripts with the local gmm converter."""
from collections import Counter, defaultdict
from pathlib import Path
import hashlib, json, os, re, struct, sys
here=Path(__file__).resolve().parent
S=Path(os.environ['ORRE_RUN'])
D=S/'ordinary/models'
G=here.parent/'max-models'
sys.path.insert(0,str(G))
import gmm
M=gmm.M
ROM=Path(gmm.ROM)
CHAIN=D.parent/'sword'
selection=json.loads((here.parents[1]/'motion/selectors.json').read_text())
groups={'champions':[888,860,907],'custom':[906,911,851,865,920],'za':[],'pbr':[]}
groups['scarlet']=[n for n in selection['scarlet'] if n<10000 and n not in (860,907,906,851,865)]
PLAN={src:[dict(national=n) for n in nums] for src,nums in groups.items()}
keys=selection['sword']
ENTRIES=[dict(key=f'move-{n}',national=n,script=f'ew{n%10000}'+('_attack' if n+10000 in keys else '')) for n in keys]
assert len(ENTRIES)==341 and len(groups['scarlet'])==71
BASE=S/'max-8.bin'
BASE_SHA='af1404981be48132ffd3f206171e95ad9b402ac8406a86ae22943b44bbf247ba'
def sha(x):
    return hashlib.sha256(x).hexdigest()
def write(path,data):
    temp=path.with_suffix(path.suffix+'.part')
    temp.write_bytes(data)
    temp.replace(path)
def save(path,data):
    write(path,(json.dumps(data,indent=1,ensure_ascii=False)+'\n').encode())
def select(rows):
    switches=defaultdict(set)
    for r in rows:
        for k,v in r['cond'].items(): switches[k].add(v)
    def pick(name,*priority):
        v=switches[name]
        return next((p for p in priority if p in v),None)
    c0=pick('c0',1,7,6,4,2)
    c23=pick('c23',173,170,172)
    return {'side':1,'target_size':(62,63),'c6':66,'c5':64,'c8':(100,102),'c12':61,'c0':c0,'c23':c23}
def active(row,choice):
    for k,v in row['cond'].items():
        if k in ('land','variant'): continue
        if k in ('c8','target_size') and v in choice[k]:continue
        if v!=choice.get(k):return False
    return True
def records(entry):
    n,r=M.load(entry['script'])
    sel=select(r)
    rows=[t.copy() for t in r if active(t,sel)]
    return n,sel,rows
def model_name(r):
    return Path(M.text(r)).stem
def attached(rows,g):
    return sorted({M.text(r) for r in rows if r['c']==110 and M.s(r,0)==g and M.text(r)})
def mapped(rows):
    out={}; group=24000
    for r in rows:
        if r['c']!=120:continue
        names=attached(rows,r['g'])
        if len(names)<=1:continue
        for n in names:
            assert not any(s['g']==group for s in rows)
            out.setdefault(str(r['g']),{})[n]=group
            group+=1
    return out
