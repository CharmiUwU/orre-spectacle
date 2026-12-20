"""Restore the later species' cries from voice banks on the player's computer."""
from pathlib import Path
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parents[1])]
from tools.common import require
import bnk
import msadpcm


def sources(root):
    bank=root/'PM_VOICE.bnk'
    require(bank.is_file(),f'Supply the extracted voice bank in {root}')
    index={}
    for stream in sorted(root.glob('*.pck')):
        for code,(start,size) in bnk.pck(stream).items():index[code]=(stream,start,size)
    for code,(start,size) in bnk.media(bank.read_bytes()).items():index[code]=(bank,start,size)
    return index


def level(target,action):
    with wave.open(str(target),'rb') as audio:
        n=audio.getnframes()
        rate=audio.getframerate()
        channels=audio.getnchannels()
        require(audio.getsampwidth()==2 and channels in (1,2) and 0<n<=rate*12,
                f'Unexpected cry format in {target.name}')
        samples=struct.unpack(f'<{n*channels}h',audio.readframes(n))
    peak=max(abs(x) for x in samples)
    require(peak>0,'Empty sound')
    if not action:return
    require(action in (['double'],['normalize'],['half-rate']),'Unrecognized volume adjustment')
    if action==['half-rate']:
        require(channels==1 and rate==44100 and not n%2,'Unexpected source sample rate')
        samples=[(x+y)//2 for x,y in zip(samples[::2],samples[1::2])]
        n//=2
        rate//=2
    factor=2. if action==['double'] else int(32767*10**(-.5/20))/peak
    pcm=samples if action==['half-rate'] else [round(x*factor) for x in samples]
    require(max(pcm)<=32767 and min(pcm)>=-32768,'Clipped sound')
    with wave.open(str(target),'wb') as audio:
        audio.setparams((channels,2,rate,n,'NONE','not compressed'))
        audio.writeframes(struct.pack(f'<{n*channels}h',*pcm))


def build(ctx,dest):
    decoder=shutil.which('vgmstream-cli')
    require(decoder,'Install vgmstream-cli to convert the voice banks.')
    events=json.loads((here/'events.json').read_text())
    require(len(events)==255,'Incomplete voice event list')
    tables={}
    with tempfile.TemporaryDirectory(dir=ctx['work']) as tmp:
        wem=Path(tmp)/'sample.wem'
        for rel,(key,code,*action) in events.items():
            target=dest/rel
            require(target.resolve().is_relative_to(dest) and not target.exists(),'Invalid voice destination')
            target.parent.mkdir(parents=True,exist_ok=True)
            root=Path(ctx[key])
            if key=='sword-base':
                camp=root/f'bin/misc/palma/bin/wave/pv{code:04d}_000_Common.wav'
                target.write_bytes(msadpcm.to_pcm_wav(camp.read_bytes())[0])
            else:
                if key not in tables:
                    folder='bin/sound/NX64/wwise/bank' if key=='arceus' else 'audio/wwise/bin/Switch'
                    tables[key]=sources(root/folder)
                require(code in tables[key],f'{key} is missing the voice for {rel}')
                archive,start,size=tables[key][code]
                require(0<size<16*1024**2 and 0<=start<=archive.stat().st_size-size,'Invalid voice section')
                with archive.open('rb') as f:
                    f.seek(start)
                    wem.write_bytes(f.read(size))
                subprocess.run([decoder,'-o',target,wem],check=True,stdout=subprocess.DEVNULL)
            level(target,action)
    print(f'Converted {len(events)} cries')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'voices')
