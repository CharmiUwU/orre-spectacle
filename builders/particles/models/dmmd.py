"""DMMD 1 extension. All offsets are relative to the beginning of the section.

The original 8v rows and payload are preserved in their original order, including
the previously tuned screen/return events. Append ordinary rows to each directory,
relocate their pointers, and leave all existing model-relative data alone.
"""
import argparse, json, math, os, struct, sys
from collections import Counter
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import numpy as np
from asset import D, S, ROM, BASE, BASE_SHA, M, gmm, CHAIN, PLAN, ENTRIES, mapped, active, save, write, sha
from conversion import preprocess, raw_model
from extras import valid_keys, fill_optional

H=struct.Struct('>4s7I')
MODEL=struct.Struct('>32s12I')
KEY=struct.Struct('>32s8I')
OBJ=struct.Struct('>hhhhBBHIfhh')
EVENT=struct.Struct('>hhH6B5f')
CAM=struct.Struct('>hhHBB7f4B')
def put32(b,p,v):
    struct.pack_into('>I',b,p,v)
def get32(b,p):
    return struct.unpack_from('>I',b,p)[0]
def pad(b,n=32):
    b+=bytes(-len(b)%n)
def slug(name):
    encoded=name.encode('ascii')
    if len(encoded)>31:
        encoded=encoded[:22]+b'~'+sha(encoded)[:8].encode()
    return encoded
def put_event(e):
    return EVENT.pack(e['a'],e['b'],e['c'],e['size'],e['ease'],e['mode'],e['mask'],e['i0'],e['i1'],*e['v'])
def put_cam(s):
    return CAM.pack(*s[:5],*s[5],*s[6:])
def old_section():
    p=BASE.read_bytes()
    assert sha(p)==BASE_SHA and p[:4]==b'DMXK'
    off,size=struct.unpack_from('>II',p,0x2c)
    old=p[off:off+size]
    assert len(old)==size and H.unpack_from(old)==(b'DMMD',1,19,32,111,1552,2627584,0)
    return old

def write_draft(old,models,keys):
    _,_,nm,mo,nk,ko,low,_=H.unpack_from(old)
    mobase=mo+nm*MODEL.size
    table_end=ko+nk*KEY.size
    assert mobase==ko
    sec=bytearray(old[:mobase])+bytes(MODEL.size*len(models))
    new_ko=len(sec)
    sec+=old[ko:table_end]+bytes(KEY.size*len(keys))
    sec+=bytes(-(len(sec)-table_end)%32)
    shift=len(sec)-table_end
    sec+=old[table_end:low]
    for i in range(nk):
        ke=new_ko+i*KEY.size
        nobj=get32(sec,ke+32)
        for q in [36,44,52]:
            p=get32(sec,ke+q)
            assert table_end<=p<low
            put32(sec,ke+q,p+shift)
        for j in range(nobj):
            ev=get32(sec,ke+36)+j*OBJ.size+12
            put32(sec,ev,get32(sec,ev)+shift)
    for i,(name,k) in enumerate(keys.items(),nk):
        oo=len(sec)
        sec+=bytes(OBJ.size*len(k['objects']))
        for j,o in enumerate(k['objects']):
            OBJ.pack_into(sec,oo+j*OBJ.size,o['group'],o['mi'],o['a'],o['b'],o['size'],0,len(o['events']),
                          len(sec),o['speed'],o['mstart'],0)
            for ev in o['events']:sec+=put_event(ev)
        so=len(sec)
        for e in k['screen']:sec+=put_event(e)
        co=len(sec)
        for c in k['cameras']:sec+=put_cam(c)
        KEY.pack_into(sec,new_ko+i*KEY.size,slug(name),len(k['objects']),oo,len(k['screen']),so,len(k['cameras']),co,0,0)
    for m in models:
        pad(sec,16)
        m['loff']=len(sec)
        sec+=m['low']
    pad(sec)
    new_low=len(sec)
    sec+=old[low:]
    for i in range(nm):
        md=mo+i*MODEL.size
        put32(sec,md+48,get32(sec,md+48)+shift)
        put32(sec,md+52,get32(sec,md+52)+new_low-low)
    for i,m in enumerate(models,nm):
        pad(sec)
        MODEL.pack_into(sec,mo+i*MODEL.size,slug(m['label']),m['nv'],m['nb'],m['nf'],m['nsub'],m['loff'],len(sec),
                        len(m['gx']),m['flags'],m['attach'],m['dyn'],0,0)
        sec+=m['gx']
    pad(sec)
    H.pack_into(sec,0,b'DMMD',1,nm+len(models),mo,nk+len(keys),new_ko,new_low,0)
    return bytes(sec)

def cameras(k,ch):
    _,recs=M.load(k['script'])
    out=[];raw=[]
    for r in recs:
        c=r['c']
        if c not in (47,50):continue
        ok=active(r,ch)
        raw.append(dict(start=r['a'],end=r['b'],group=r['g'],command=c,options=r['cond'],active=ok,
                        words=[M.num(r,i) for i in range(len(r['raw'])//4)],params_hex=r['raw'].hex()))
        if not ok:continue
        size=r['cond'].get('target_size',0)
        if c==47:
            vals=[gmm.word_float(r,i) for i in range(7)]
            out.append((r['a'],r['b'],c,size,M.u(r,7),vals,M.u(r,8),0,0,0))
        else:
            vals=[gmm.word_float(r,i) for i in range(2,9)]
            flags=sum((M.u(r,10+i)&1)<<i for i in range(4))
            out.append((r['a'],r['b'],c,size,M.u(r,14),vals,0,M.u(r,0),M.u(r,1),flags))
    return sorted(out,key=lambda t:t[:2]),raw

def retime(c,o):
    """The target player reads a constant rate. Bake authored speed changes into the matrices."""
    evs=[(e['a'],e['v'][0]) for e in o['events'] if e['c']==150]
    if not any(f>o['a'] for f,s in evs):return
    n=o['b']-o['mstart']+1
    t=0.;sp=1.;times=[]
    for f in range(o['mstart'],o['b']+1):
        for a,v in evs:
            if f==a:sp=v
        times.append(min(max(t,0.),c['nf']-1))
        t+=sp
    x=np.array(times)
    lo=x.astype(int);hi=np.minimum(lo+1,c['nf']-1)
    def interp(a):
        q=(x-lo).reshape(-1,1)
        return (a[lo]*(1-q)+a[hi]*q).astype(np.float32)
    m=c['low']
    a0,a1,a2,a3,a4,a5,a6,a7=struct.unpack_from('>8I',m)
    mat=np.frombuffer(m[a3:a4],'>f4').reshape(c['nf'],-1)
    att=np.frombuffer(m[a4:a5],'>f4').reshape(c['nf'],12)
    b=bytearray(m[:a3])
    b+=interp(mat).astype('>f4').tobytes()
    put32(b,16,len(b))
    b+=interp(att).astype('>f4').tobytes()
    for j,p in enumerate([a5,a6,a7],5):put32(b,j*4,p+len(b)-a5)
    b+=m[a5:]
    c['nodes']={node:interp(a) for node,a in c['nodes'].items()}
    c['info'].update(baked_rates=evs,source_frames=c['nf'],frames=n,low=len(b))
    c.update(low=bytes(b),nf=n)
    o['speed']=1.

def proxy(label,c,node):
    # Host skips GX/dynamic allocations for model flags bit 0. Only the named attachment is read.
    n=c['nf']
    end=48+n*48
    b=struct.pack('>12I',48,48,48,48,48,end,end,end,0,0,0,0)
    b+=c['nodes'][node].astype('>f4').tobytes()+bytes(64)
    return dict(label=label,low=b,gx=bytes(32),nv=0,nb=0,nf=n,nsub=0,flags=1,attach=0,dyn=0,
               info=dict(proxy_for=c['label'],node=node,frames=n,low=len(b),gx=32))

def sword():
    models=[];ids={};keys={};addresses={};raw={}
    for k in ENTRIES:
        key=k['key']
        frames,ch,rows,oo,notes,screen=preprocess(k)
        cam,raw[key]=cameras(k,ch)
        amap=mapped(rows)
        if amap:addresses[key]=amap
        proxies=[]
        for o in oo:
            name=o['model']
            if name=='cmn_locator':
                o['mi']=-1
                continue
            m=o['motion']; nodes=tuple(o['nodes'])
            rates=tuple((e['a'],e['v'][0]) for e in o['events'] if e['c']==150)
            mk=(name,m,nodes,rates)
            if mk not in ids:
                c=raw_model(name,m,nodes)
                c['label']=name+('@'+m if m else '')
                if name in ('ew687_zimen_loc','ew480_loc','ew616_light_roc'):
                    c['flags']|=1
                    notes.append(f'{name} only supplies attachment paths. Its helper plane is hidden.')
                if rates:
                    retime(c,o)
                    c['label']+=f'#g{o["group"]}'
                ids[mk]=19+len(models)
                models.append(c)
            o['mi']=ids[mk]
            c=models[o['mi']-19]
            if 'baked_rates' in c['info']:o['speed']=1.
            for node,group in amap.get(str(o['group']),{}).items():
                label=name+'/'+node
                proxies.append(dict(o,mi=19+len(models),group=group,proxy=node))
                models.append(proxy(label,c,node))
        oo.extend(proxies)
        assert len(oo)<=16
        script=ROM.parent/'sequence'/(k['script']+'.bseq')
        keys[key]=dict(script=k['script'],frames=frames,source='sword',conditions=ch,sha256=sha(script.read_bytes()),
                      objects=oo,cameras=cam,screen=screen,notes=notes)
    return models,keys,addresses,raw

def import_shots(keys,root,src,valid):
    """Optional shots.json adapter. Leave camrows.bin and every DMXK row to the root pack writer."""
    for path in sorted(root.glob('move-*/shots.json'),key=lambda v:int(v.parent.name[5:])):
        key=path.parent.name
        if key not in valid:continue
        assert key not in keys,key
        f=path.read_bytes()
        item=json.loads(f)
        assert not item.get('objects'),f'object extension requires DMMD model records for {key}'
        cam=[];screen=[]
        for v in item.get('cameras',[]):
            c=int(v['command']);assert c in (47,50)
            vals=list(v['eye'])+list(v['target'])+[v.get('fov',0.)]
            assert len(vals)==7
            cam.append((v['from'],v['to'],c,v.get('size',0),v.get('ease',0),vals,v.get('rel',0),0,0,0))
        for v in item.get('screen',[]):
            c=int(v['command']);assert c in (*gmm.SCREEN_CMDS,29)
            vals=list(v.get('v',[]));assert len(vals)<=5
            screen.append(dict(a=v['from'],b=v.get('to',v['from']),c=c,size=v.get('size',0),ease=v.get('ease',0),
                               mode=v.get('mode',0),mask=v.get('mask',7),i0=v.get('i0',0),i1=v.get('i1',0),
                               v=vals+[0.]*(5-len(vals))))
        cam.sort(key=lambda t:t[:2])
        screen.sort(key=lambda t:(t['a'],t['b'],t['c']!=29))
        keys[key]=dict(source=src,script=str(path.relative_to(root)),sha256=sha(f),objects=[],cameras=cam,screen=screen)

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--out',type=Path,default=D/'deliver')
    ap.add_argument('--add-shots',action='store_true',help='Read published Scarlet, Champions and original shots under ordinary')
    ap.add_argument('--extra',nargs=2,action='append',metavar=('SOURCE','KEYS_ROOT'),default=[])
    args=ap.parse_args(); out=args.out
    out.mkdir(parents=True,exist_ok=True)
    old=old_section()
    models,keys,amap,raw=sword()
    if args.add_shots:
        args.extra.extend([('scarlet',D.parent/'scarletseq/deliver/keys'),('champions',D.parent/'other/deliver/keys'),
                           ('custom',D.parent/'other/deliver/keys')])
    for src,path in args.extra:
        import_shots(keys,Path(path),src,valid_keys(src))
    if args.add_shots:
        fill_optional(models,keys)
    sec=write_draft(old,models,keys)
    h=H.unpack_from(sec)
    counts={'bytes':len(sec),'kept_low':h[6],'pack8v_sha256':BASE_SHA,'base_dmmd_sha256':sha(old),'sha256':sha(sec),
            'nmodels':h[2],'mesh_only_or_reserved':[name for name,k in keys.items() if k.get('script') is None],'nkeys':h[4],'added_per_source':dict(Counter(v['source'] for v in keys.values())),
            'added_objects':sum(len(v['objects']) for v in keys.values()),'peak_objects':max(len(v['objects']) for v in keys.values()),
            'attachments':sum(len(z) for t in amap.values() for z in t.values()),
            'added_screen':dict(Counter(e['c'] for k in keys.values() for e in k['screen'])),
            'added_camera':dict(Counter(c[2] for k in keys.values() for c in k['cameras']))}
    model_table=[dict(c['info'],idx=j,flags=c['flags'],label=slug(c['label']).decode()) for j,c in enumerate(models,19)]
    assert len(set(m['label'] for m in model_table))==len(model_table)
    print(json.dumps(counts,indent=1))
    save(out/'raw-cameras.json',raw)
    save(out/'attachments.json',amap)
    save(out/'dmmd.json',dict(counts=counts,models=model_table,keys=keys))
    save(out/'summary.json',counts)
    write(out/'dmmd.bin',sec)
if __name__=='__main__':main()
