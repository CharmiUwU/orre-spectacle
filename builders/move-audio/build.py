"""Build a self-contained DMFX bank from the same inputs as the move playback table."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here.parents[1]),str(here.parent/'effects')]
from tools.common import require, write_json, source
from zaudio import build as z_audio

ENTRY=struct.Struct('>24sBBHIIIHHI')
HEADER=struct.Struct('>4sIIII')


def assemble(parts,table,dest):
    raw=table.read_bytes()
    require(struct.unpack_from('>4sIII',raw)==(b'MVFX',2,514,0),'Invalid playback table')
    ordered={}
    for n in range(514):
        key,frames=struct.unpack_from('>16sh',raw,20+32*n)
        for side in (0,1):ordered[key.rstrip(b'\0'),side]=frames
    require(len(ordered)==1028,'Duplicate playback keys')
    entries={}
    other=[]
    for p in parts:
        with p.open('rb') as fp:
            magic,version,n,pos,start=HEADER.unpack(fp.read(HEADER.size))
            require((magic,version)==(b'DMFX',1) and 0<n<=1230 and pos>=32,'Invalid audio input')
            fp.seek(pos)
            for _ in range(n):
                row=list(ENTRY.unpack(fp.read(ENTRY.size)))
                key,side,ch,frames,rate,at,count=row[:7]
                ident=(key.rstrip(b'\0'),side)
                require(ident not in entries and side in (0,1) and rate==32000 and ch==2 and count>0,
                        f'Invalid audio entry {ident}')
                require(at>=32 and at%32==0 and (at+count*4<=pos or at>=pos+n*ENTRY.size),
                        f'Invalid PCM region {ident}')
                if key.startswith(b'move-'):
                    require(ordered.get(ident)==frames,f'Missing or mistimed move sound {ident}')
                else:other.append(ident)
                entries[ident]=p,row
    require(len(entries)==1230 and len(other)==202 and sum(k.startswith(b'z-') for k,s in other)==88,
            'Missing sound keys')
    rows=[]
    positions={}
    dest.parent.mkdir(parents=True,exist_ok=True)
    with dest.open('xb') as output:
        output.write(bytes(32))
        for key in [*other,*ordered]:
            path,row=entries[key]
            identity=(path,row[5],row[6])
            if identity not in positions:
                with path.open('rb') as source_file:
                    source_file.seek(row[5])
                    data=source_file.read(row[6]*4)
                require(len(data)==row[6]*4 and any(data),f'Empty or short audio {key}')
                positions[identity]=output.tell()
                output.write(data)
                output.write(bytes(-output.tell()%32))
            row[5]=positions[identity]
            rows.append(ENTRY.pack(*row))
        offset=output.tell()
        output.write(b''.join(rows))
        output.seek(0)
        output.write(HEADER.pack(b'DMFX',1,len(rows),offset,32))
    print('Combined 1,230 sound entries into',dest.name,flush=True)


def build(ctx):
    work=Path(ctx['work'])
    root=Path(ctx['mods'])
    dest=Path(ctx.get('audio_dest',root/'move-audio'/'moves-fx-13.bin'))
    with tempfile.TemporaryDirectory(dir=work) as scratch:
        tmp=Path(scratch)
        table=root/'ordinary/moves-table-13.bin'
        def run(script,*args):
            subprocess.run([sys.executable,'-I','-B',here.parent/script,*args],check=True,cwd=tmp)
        if not table.is_file():
            job=tmp/'job.json'
            write_json(job,{**ctx,'mods':str(tmp)})
            run('ordinary/build.py',job)
            table=tmp/'ordinary/moves-table-13.bin'
        max_bank=tmp/'max.bin'
        z_bank=tmp/'z.bin'
        sword=tmp/'sword.bin'
        ultra=tmp/'ultra.bin'
        later=tmp/'later.bin'
        original=tmp/'original.bin'
        common=['--work',work]
        def sword_tracks():
            run('max-audio/regular.py',*common,'--table',table,'--sword',ctx['sword'],'--out',sword)
            run('max-audio/build.py',*common,'--sword',ctx['sword'],'--out',max_bank)
        with ThreadPoolExecutor(max_workers=1) as pool:
            worker=pool.submit(sword_tracks)
            z_audio(ctx,z_bank)
            run('regular-audio/alola.py',*common,'--usum',ctx['usum'],'--out',ultra)
            run('regular-audio/switch.py',*common,'--table',table,'--original','--out',original)
            run('regular-audio/switch.py',*common,'--table',table,'--scarlet',ctx['scarlet'],'--za',ctx['za'],'--out',later)
            worker.result()
        assemble([max_bank,z_bank,sword,ultra,later,original],table,dest)


if __name__=='__main__':
    build(json.loads(Path(sys.argv[1]).read_text()))
