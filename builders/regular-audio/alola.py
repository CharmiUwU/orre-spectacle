"""Rebuild the 43 regular Ultra Sun sound pairs from the local cartridge."""
from pathlib import Path
import argparse
import sys
import os
import runpy
import struct
import tempfile

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here.parent/'effects'),str(here.parents[1])]
from tools.common import require,source
from zaudio import bake,load_audio,mix


def build(rom,work,dest):
    require(not dest.exists() and not dest.is_symlink(),'Choose a fresh output')
    path=source('launcher',work)/'scripts/3ds2pkx'
    os.environ.update(ORRE_CARTRIDGE=str(rom),ORRE_SCRIPTS=str(path))
    project=here.parent/'z-effects/extra'
    cwd=Path.cwd()
    dest.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        os.chdir(tmp)
        try:
            runpy.run_path(str(project/'source.py'),run_name='__main__')
            import common,rom3ds
            with rom3ds.Rom3DS(str(rom)) as image:
                load_audio(image,str(rom))
                tracks=[]
                staged=Path(tmp)/'audio.bin'
                with staged.open('xb') as output:
                    output.write(bytes(32))
                    for key,i in sorted(common.MAPPING.items()):
                        total,recs=common.selected(i)
                        events=[dict(off=r.at,start=r.first,end=r.last,group=r.group&65535,
                                     cmd='%02x'%r.command,args=mix._fmt_params(r.params))
                                for r in recs if r.command==0x22 or 0x60<=r.command<=0x6f]
                        frames,n,pcm=bake((total,events))
                        num=key-20000
                        for side in (0,1):
                            tracks.append(struct.pack('>24sBBHIIIHHI',f'move-{num}'.encode(),side,2,frames,
                                                      32000,output.tell(),n,65535,0,0))
                        output.write(pcm)
                        output.write(bytes(-output.tell()%32))
                        print('Rendered',num,flush=True)
                    require(len(tracks)==86,'Incomplete Ultra Sun sound list')
                    table=output.tell()
                    output.write(b''.join(tracks))
                    output.seek(0)
                    output.write(struct.pack('>4sIIII',b'DMFX',1,len(tracks),table,32))
                import shutil
                with staged.open('rb') as src,dest.open('xb') as out:shutil.copyfileobj(src,out)
        finally:os.chdir(cwd)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('usum','work','out'):parser.add_argument('--'+arg,type=Path,required=True)
    args=parser.parse_args()
    build(args.usum.resolve(),args.work.resolve(),args.out.absolute())
