"""Read ordinary move timing from a generated MVFX table and render the Sword tracks."""
from pathlib import Path
import argparse
import struct
import sys
from tempfile import TemporaryDirectory
import numpy as np

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from build import setup, wwise, mix, require
from bseq import Bseq


def keys(table):
    raw=table.read_bytes()
    header=struct.unpack_from('>4sIII',raw)
    require(header==(b'MVFX',2,514,0),'Expected the complete generated 11g playback table')
    rows={}
    for i in range(header[2]):
        num,flags,key,frames,hit,start,kind,sid,*_=struct.unpack_from('>HH16shhhBBhBB',raw,16+32*i)
        require(key.rstrip(b'\0')==f'move-{num}'.encode() and 0<frames<4096,'Invalid MVFX key')
        if sid==1:rows[num]=frames
    require(len(rows)==352,'Incorrect Sword selection')
    return rows


def render(name,mixer):
    b=Bseq((mix.sequence/(name+'.bseq')).read_bytes(),name)
    variant=next((v for v in (1,7,6,4,2) if any(r.opts[0]==v for r in b.records)),1)
    chosen={0:variant,4:63,5:64,6:66,8:100,12:61,23:173}
    channels=[]
    for side in (1,2):
        for opts in ({**chosen,1:side},{**chosen,1:side,8:102},{1:side+2}):
            samples=mix.render(name,opts,mixer)[1]
            if np.any(samples):break
        channels.append(samples)
    mixer.cache.clear()
    peak=max(float(np.abs(x).max(initial=0)) for x in channels)
    require(np.isfinite(peak) and peak>0,'Missing Sword sound for '+name)
    gain=min(1.,.882/peak)
    for idx,samples in enumerate(channels):
        if not np.any(samples):samples=channels[1-idx]
        require(samples.shape[1]==2,'Expected stereo data')
        yield np.clip(np.round(samples*gain*32767.),-32768,32767).astype('<i2').tobytes()


def build(sword,work,table,dest):
    selection=keys(table)
    setup(sword,work,dest)
    with TemporaryDirectory(dir=work) as tmp:
        wwise.WORK=tmp
        wwise.XMLDIR=str(Path(tmp)/'banks')
        mixer=mix.Mixer()
        dest.parent.mkdir(parents=True,exist_ok=True)
        staged=Path(tmp)/'regular.bin'
        with staged.open('xb') as output:
            output.write(bytes(32))
            rows=[]
            for num,frames in selection.items():
                name='ew%03d'%(num%10000)+('_attack' if num+10000 in selection else '')
                for side,pcm in enumerate(render(name,mixer)):
                    rows.append(struct.pack('>24sBBHIIIHHI',f'move-{num}'.encode(),side,2,frames,32000,
                                            output.tell(),len(pcm)//4,65535,0,0))
                    output.write(pcm)
                    output.write(bytes(-output.tell()%32))
                print('Rendered',num,name,flush=True)
            pos=output.tell()
            output.write(b''.join(rows))
            output.seek(0)
            output.write(struct.pack('>4sIIII',b'DMFX',1,len(rows),pos,32))
        import shutil
        with staged.open('rb') as src, dest.open('xb') as dst:shutil.copyfileobj(src,dst)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('sword','work','table','out'):parser.add_argument('--'+arg,type=Path,required=True)
    args=parser.parse_args()
    build(args.sword.resolve(),args.work.resolve(),args.table,args.out.absolute())
