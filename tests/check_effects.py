"""Validate the effect tables directly from a generated Spectacle game source."""
import argparse
import hashlib
import json
import mmap
from pathlib import Path
import struct


def need(test, reason):
    if not test:
        raise ValueError(reason)


def inside(offset, length, limit):
    need(0<=offset<=offset+length<=limit, f'Table exceeds file at {offset} + {length}')


def sound(file):
    result={}
    with file.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        magic,version,n,table=struct.unpack_from('>4sIII',data)
        need(magic==b'DMFX' and version==1 and 0<n<=4096,'Invalid DMFX header')
        inside(table,48*n,len(data))
        for i in range(n):
            name,side,ch,ticks,rate,at,samples,*_=struct.unpack_from('>24sBBHIIIHHI',data,table+i*48)
            key=(name.rstrip(b'\0').decode('ascii'),side)
            need(key not in result and side in (0,1) and ch==2 and rate==32000 and 0<ticks<=7200,
                 f'Invalid sound row {key}')
            need(at>=32 and at%32==0 and samples>0,'Invalid PCM offset or size')
            inside(at,4*samples,len(data))
            need(at+4*samples<=table or at>=table+48*n,'PCM overlaps the index')
            result[key]=(ticks,samples,hashlib.sha256(data[at:at+4*samples]).digest())
    return result


def visual(file):
    result={}
    with file.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        magic,version,n,table,size=struct.unpack_from('>4s4I',data)
        need(magic==b'ZFX1' and version==1 and n==114 and len(data)==size,'Wrong ZFX header')
        inside(table,64*n,size)
        for i in range(n):
            key,script,ticks,impact,at,num,cam,ncam,path,npath,acts,nacts=struct.unpack_from('>12I',data,table+64*i)
            need(key not in result and 2<=ticks<=3600 and impact<=ticks and 64<=num<=64*1024**2,
                 f'Invalid visual row {key}')
            need(ncam<=3601 and npath in (0,ticks) and nacts<=8192,'Invalid camera or body data')
            for pos,length in ((at,num),(cam,ncam*32),(path,npath*32),(acts,nacts*16)):
                inside(pos,length,size)
            result[key]=(script,ticks)
    return result


def particles(file):
    with file.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        magic,v,n,table,images,imtab,places,plen,cams,ctab,size,models,mlen=struct.unpack_from('>4s12I',data)
        need(magic==b'DMXK' and v==1 and size==len(data),'Invalid DMXK header')
        for start,num in ((table,n*64),(imtab,images*32),(places,plen),(ctab,cams*32),(models,mlen)):
            inside(start,num,size)
        dmmd,vmesh,meshes,meshdir,count,keys=struct.unpack_from('>4s5I',data,models)
        dmpl,vplace,layouts,layoutdir=struct.unpack_from('>4s3I',data,places)
        need((dmmd,vmesh,dmpl,vplace)==(b'DMMD',1,b'DMPL',2),'Missing model or placement tables')
        inside(meshdir,meshes*80,mlen)
        inside(keys,count*64,mlen)
        inside(layoutdir,layouts*48,plen)
        need((n,images,layouts,cams,meshes,count)==(583,1021,584,610,108,582),'Incomplete 11g effects')
        for i in range(cams):
            rows,at=struct.unpack_from('>II',data,ctab+i*32+24)
            inside(at,rows*32,size)
        names=set()
        for i in range(n):
            name,at,length,tex,num,_,_,sched,ns=struct.unpack_from('>32s8I',data,table+i*64)
            inside(at,length,size)
            inside(tex,num*2,size)
            inside(sched,ns*8,size)
            need(ns<=1024 and all(t<images for t in struct.unpack_from(f'>{num}H',data,tex)),'Bad texture table')
            for j in range(ns):
                low,flags=struct.unpack_from('BB',data,sched+8*j+2)
                need((low | ((flags>>2)<<8))<cams,'Bad camera index')
            names.add(name.rstrip(b'\0').decode('ascii'))
        need(len(names)==n and sum(k.startswith('move-') for k in names)==471,'Missing particle keys')
        return names


def validate(root,reference=None):
    folder=root/'mods/effects'
    settings=json.loads((folder/'pack.json').read_text())['settings']
    def file(key):
        name=settings[key]
        need(name.startswith('@/') and Path(name[2:]).name==name[2:],'Expected a local file')
        return folder/name[2:]
    audio=sound(file('COLO_DYNAMAX_FX'))
    z={key:row for key,row in audio.items() if key[0].startswith('z-')}
    visuals=visual(file('COLO_ZMOVES_FX'))
    signatures={658,695,696,697,698,699,700,701,702,703,723,724,725,726,727,728}
    attacks=set(range(622,658))|signatures
    dances=set(range(1,19))|signatures
    need(len(z)==88 and len(set(z.values()))==70,'Missing Z sounds')
    for key in attacks:
        need(key in visuals and (f'z-{key}',0) in z,f'Missing attack {key}')
    for key in dances:
        need((10000+key if key in signatures else 0) in visuals and (f'z--{key}',0) in z,
             f'Missing dance {key}')
    if reference:
        old=sound(reference/'mods/effects/moves-fx-13.bin')
        need(z=={k:v for k,v in old.items() if k[0].startswith('z-')},'11g Z cue or PCM mismatch')
    print('Z bank passed for 52 attack variants, 34 dances, 114 visual records and 88 audio keys')
    if 'COLO_DYNAMAX_PTCL' in settings:
        names=particles(file('COLO_DYNAMAX_PTCL'))
        need(len(audio)==1230 and all((k,side) in audio for k in names if k.startswith('move-')
                                     for side in (0,1)),'Incomplete audio')
        print('Full bank passed for 1,230 audio keys, 583 particles, 584 placements, 1,021 images, 610 cameras, 108 meshes and 582 model keys')
    else:
        need(audio==z,'Inconsistent partial effects set')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--reference',type=Path)
    args=parser.parse_args()
    validate(args.root,args.reference)
