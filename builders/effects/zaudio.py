"""Build just the Z portion of the host DMFX audio bank from Ultra Sun."""
from pathlib import Path
import json
import os
import struct
import sys

import numpy as np

here=Path(__file__).resolve().parent
sys.path[:0]=[str(here.parent/'usum'),str(here.parents[1])]
from tools.common import require
from effects import load_audio
import mix, render, sound_commands

SIGNATURE={658:(967,966),702:(969,968),701:(971,970),703:(973,972),695:(975,974),696:(977,976),697:(979,978),700:(981,980),
           698:(983,982),699:(985,984),719:(987,986),726:(989,988),728:(993,992),727:(997,996),725:(1003,1002),724:(1007,1006),723:(1011,1010)}
scripts={622+q:948+q//2 for q in range(36)}
scripts.update({-(i+1):929+i for i in range(18)})
for nid,pair in SIGNATURE.items():
    scripts[nid],scripts[-nid]=pair


def scan(data, sizes):
    require(data[:4]==b'SESD','Expected an Ultra Sun animation')
    total=struct.unpack_from('<I',data,12)[0]
    records,err=sound_commands.parse(data,sizes)
    require(not err, f'Unexpected sound command stream {err}')
    events=[]
    cursor=16
    for start,end,group,flag,cmd,params in records:
        offset=cursor
        cursor+=16+len(params)
        if cmd!=0x22 and not 0x60<=cmd<=0x6f:
            continue
        require(start<=end<=total and len(params)==sizes[cmd],'Truncated cue')
        events.append(dict(off=offset,start=start,end=end,group=group&65535,cmd='%02x'%cmd,
                           args=mix._fmt_params(params)))
    return total,events

class LabelledSound(render.SeqSound):
    # Some retail effects contain no optional text label. The audit log still
    # needs a name. Sequences always start at the archive's real offset.
    def __init__(self,lst,idx,**kwargs):
        super().__init__(lst,idx,**kwargs)
        if not self.seq.labels:
            self.seq.labels={f'bank{lst}_{idx:x}':self.info.get('start',0)}

render.SeqSound=LabelledSound
class ZMix(mix.Mixer):
    def __init__(self,sequence):
        self.total,self.ev=sequence
        self.cam=mix.Camera(self.ev)
        self.listener=(200.,200.,300.)
        for e in self.ev:
            if e['cmd']=='67':
                a=[mix.num(x) for x in e['args']]
                self.listener=tuple(a[3:6])
        self.slots={};self.actors={};self.actor_vol={};self.actor_pitch={};self.actor_pos={}
        self.players={};self.sounds=[];self.events=[];self.faders=[];self.cry=[]
    def run_frame(self,f):
        super().run_frame(f)
        for e in self.ev:
            c=e['cmd']
            if c not in ('62','63','65') or not e['start']<=f<=e['end']:continue
            s=self.slots.get(e['group'])
            if s is None:continue
            if c=='65':
                s.stop(int(e['args'][0]));continue
            v0,v1=map(int,e['args'])
            t=(f-e['start'])/(e['end']-e['start']) if e['end']!=e['start'] else 1.
            val=v0+(v1-v0)*t
            if c=='62': s.pan=val/127.
            else: s.pitch_ratio=mix.P(val)

def bake(i):
    m=ZMix(i)
    L,R=m.render(tail_s=0.6)
    assert render.OUT_RATE==32000 and len(m.sounds)>0
    n=max(int(round(m.total/30*32000)),1)
    # End the tail on the last retrace, with a short ramp before the next cut.
    x=np.stack([L[:n],R[:n]],axis=1)
    if len(x)<n:x=np.pad(x,((0,n-len(x)),(0,0)))
    x[-960:]*=np.linspace(1,0,960)[:,None]
    assert np.isfinite(x).all() and np.max(np.abs(x))>0.01
    # Equalise perceived loudness across scripts without flattening quiet passages.
    power=np.mean(x*x,axis=1)
    blocks=np.sqrt(np.mean(power[:n//1600*1600].reshape(-1,1600),axis=1))
    gain=np.clip(0.172/max(np.percentile(blocks,90),0.001),.15,1.5)
    x*=gain
    knee=0.64
    mask=np.abs(x)>knee
    x[mask]=np.sign(x[mask])*(knee+0.24*np.tanh((np.abs(x[mask])-knee)/.24))
    peak=float(abs(x).max())
    assert 0.01<peak<=0.880001
    pcm=np.round(x*32767).astype('<i2').tobytes()

    return m.total*2,n,pcm


def build(ctx,dest):
    sys.path.insert(0,str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    os.environ['ORRE_SCRIPTS']=sys.path[0]
    sys.path.insert(0,str(here.parent/'z-effects/signature'))
    from sizes import sz
    import rom3ds
    widths=sz()
    entries=[]
    offsets={}
    row=struct.Struct('>24sBBHIIIHHI')
    dest.parent.mkdir(exist_ok=True,parents=True)
    with rom3ds.Rom3DS(ctx['usum']) as rom, dest.open('xb') as out:
        load_audio(rom,ctx['usum'])
        archive=rom.garc('/a/0/8/8')
        out.write(bytes(32))
        for number,script in scripts.items():
            if script not in offsets:
                frames,count,pcm=bake(scan(archive.get_entry(script),widths))
                require(0<frames<=7200 and count*4==len(pcm),'Invalid rendered PCM')
                out.write(bytes(-out.tell()%32))
                offsets[script]=frames,count,out.tell()
                out.write(pcm)
                print('Z sound',script,frames,'frames',flush=True)
            frames,count,at=offsets[script]
            entries.append(row.pack(f'z-{number}'.encode('ascii'),0,2,frames,32000,at,count,0xffff,0,0))
        require(len(entries)==88 and len(offsets)==70,'Unexpected Z cue count')
        out.write(bytes(-out.tell()%32))
        table=out.tell()
        out.write(b''.join(entries))
        out.seek(0)
        out.write(struct.pack('>4sIII',b'DMFX',1,len(entries),table))
