"""Render the Scarlet and original move keys to DMFX, indexed by the generated MVFX table."""
import argparse
from pathlib import Path
import sys
import struct
from tempfile import TemporaryDirectory
import runpy
import shutil

here=Path(__file__).resolve().parent
models=here.parent/'gmax-models'
sys.path[:0]=[str(here),str(here.parent/'voices'),str(models),str(here.parent/'motion'),str(here.parents[1])]
from tools.common import require
import synth,score,bank,paldea,scarlet


def original(num,frames):
    scene=synth.Scene(num,{'frames':frames})
    getattr(score,'move_'+str(num))(scene)
    return [scene.pcm,scene.pcm[:,::-1]]


def custom(sv,za,num,frames):
    rows=[]
    def cue(t,name,who):
        rows.append(dict(start=t,end=t+1,command='Audio/PostEventAtObject',args={'EventName':name},
                         selected=True,target=who))
    if num==860:
        for idx,t in enumerate((71,84,96,108,119,130,140,150,160,173),1):
            events=scarlet.active(scarlet.read(sv,num,f'ew0860_{idx}'))
            lead=next(e['start'] for e in events if e['command']=='Particle/Emit')
            event=next(e for e in events if e['command'].startswith('Audio/'))
            cue(t+event['start']-lead,event['args']['EventName'],'DEF')
    elif num==865:
        cue(10,'PLAY_EW0865_01','ATK')
        for idx,t in enumerate((0,66,132),1):
            events=scarlet.active(scarlet.read(sv,num,f'ew0865_{idx}'))
            sounds={e['start']:e['args']['EventName'] for e in events if e['command'].startswith('Audio/')}
            for time in (38,80):cue(time+t,sounds[time],'DEF')
            if idx<3:cue(84+t,sounds[112],'DEF')
        cue(244,'PLAY_EW0865_01','DEF')
        cue(285,'PLAY_EW0865_02','ATK')
    elif num==920:
        script=za.read('ik_effect/data/battle/ew09/ew0920/ew0920.trtml')
        events=scarlet.decode(num,'ew0920',script)['events']
        fire=next(e['start'] for e in events if e['command']=='Title/Bullet/Shoot')
        for t,i,who in ((10,1,'ATK'),(30,3,'ATK'),(fire,4,'ATK'),(fire+24,5,'DEF')):
            cue(t,f'PLAY_EW0920_{i:02d}',who)
    return paldea.mix(dict(events=rows,frames=frames,script=str(num)),'za-upd' if num==920 else 'scarlet-upd')


def render(sv,num,frames,suffix):
    name='ew%04d'%(num%10000)+('_'+suffix[num] if num in suffix else '')
    d=scarlet.read(sv,num,name)
    if num in (888,20888,911,20911,907):
        selected=scarlet.active(d)
        audio=[]
        for e in selected:
            if not e['command'].startswith('Audio/'):continue
            side=(paldea.source_pan(selected,e)>0 if num==907 else
                  ('hit' in e['target'] or 'blade' in e['target']))
            audio.append(dict(e,target='DEF' if side else 'ATK'))
        d.update(events=audio,frames=frames)
    if num==40913:
        for g in d['groups']:
            if g['conditions'].get('TargetMulti')=='DEF02':
                g['selected']=scarlet.select({k:v for k,v in g['conditions'].items() if k!='TargetMulti'})
        for event in d['events']:event['selected']=d['groups'][event['group']]['selected']
    return paldea.mix(d)


def build(args):
    dest=args.out.absolute()
    require(not dest.exists() and not dest.is_symlink(),'Select a new output file')
    raw=args.table.read_bytes()
    require(struct.unpack_from('>4sIII',raw)==(b'MVFX',2,514,0),'Invalid moves file')
    dest.parent.mkdir(parents=True,exist_ok=True)
    args.work.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory(dir=args.work) as tmp:
        if not args.original:
            require(args.scarlet and args.za and bank.VGM,'Supply Scarlet, Z-A and vgmstream-cli')
            bank.roots={'scarlet-upd':args.scarlet,'za-upd':args.za}
            runpy.run_path(str(models/'build.py'))['compile_tools']({'work':str(args.work)},Path(tmp))
            from trpfs import FS
            sv=FS(args.scarlet/'arc')
            za=FS(args.za/'arc')
            suffix=runpy.run_path(str(here.parent/'ordinary/build.py'))['suffix']
        rows=[]
        staged=Path(tmp)/'audio.bin'
        with staged.open('wb') as output:
            output.write(bytes(32))
            for i in range(514):
                num,flags,key,frames,hit,start,kind,sid,*_=struct.unpack_from('>HH16shhhBBhBB',raw,16+32*i)
                if args.original and sid==7:
                    sides=original(num,frames)
                elif not args.original and num in (860,865,920):
                    sides=custom(sv,za,num,frames)
                elif not args.original and sid==4:
                    sides=render(sv,num,frames,suffix)
                else:continue
                for side,samples in enumerate(sides):
                    rows.append(struct.pack('>24sBBHIIIHHI',f'move-{num}'.encode(),side,2,frames,32000,
                                            output.tell(),len(samples),65535,0,0))
                    output.write(samples.tobytes())
                    output.write(bytes(-output.tell()%32))
                print('Rendered',num,flush=True)
            require(len(rows)==(26 if args.original else 212),'Incomplete render')
            table=output.tell()
            output.write(b''.join(rows))
            output.seek(0)
            output.write(struct.pack('>4sIIII',b'DMFX',1,len(rows),table,32))
        if not args.original:
            sv.f.close()
            za.f.close()
        with staged.open('rb') as src,dest.open('xb') as dst:shutil.copyfileobj(src,dst)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('work','table','out','scarlet','za'):
        parser.add_argument('--'+arg,type=Path,required=arg not in ('scarlet','za'))
    parser.add_argument('--original',action='store_true')
    build(parser.parse_args())
