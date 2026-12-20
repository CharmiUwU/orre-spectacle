"""Measure how much of the supplied music appears in an offline battle WAV."""
from pathlib import Path
import argparse
import re
import struct
import numpy as np
from scipy.signal import correlate


def check(folder,bank):
    log=(folder/'battle.log').read_text(errors='replace')
    raw=(folder/'mix.wav').read_bytes()
    assert raw[8:12]==b'WAVE' and struct.unpack_from('<HI',raw,22)==(2,32000)
    # The game refreshes the WAV length periodically. Read every complete stereo frame.
    mix=np.frombuffer(raw,dtype='<i2',offset=44,count=((len(raw)-44)//4)*2).reshape(-1,2)[:,0]
    data=bank.read_bytes()
    magic,rate,n,lead=struct.unpack_from('<4sIII',data)
    assert magic==b'ASH1' and rate==32000 and len(data)==16+n*4
    theme=np.frombuffer(data,dtype='<i2',offset=16).reshape(-1,2)[lead:,0].astype(float)
    first=int(re.search(r"first sample at retrace (\d+)",log)[1])
    markers=re.findall(r'Battle Bond: theme (start|stop), (\w+), .*?retrace (\d+)',log)
    assert len(markers)==6
    for i,reason in enumerate(['switch','faint','battle_end']):
        a,b=markers[2*i:2*i+2]
        assert a[:2]==('start','transform') and b[:2]==('stop',reason)
        expected=round((int(a[2])-first)*rate/60)
        length=round((int(b[2])-int(a[2]))*rate/60)
        def score(start,sample,window):
            x=mix[start-window:start+len(sample)+window].astype(float)
            y=sample-sample.mean()
            fit=correlate(x,y,mode='valid',method='fft')
            j=int(np.argmax(fit))
            return float(fit[j]/np.linalg.norm(y)/max(1,np.linalg.norm(x[j:j+len(y)]))),j-window
        coeff,offset=score(expected+rate,theme[rate:3*rate],rate*2)
        before=score(expected+offset-2*rate,theme[rate:2*rate],2000)[0]
        print(reason,'theme correlation',round(coeff,4),'before',round(before,4),'offset',offset)
        assert coeff>.5 and before<.2
        if len(mix)>expected+length+offset+2*rate:
            after=score(expected+length+offset+rate//2,theme[length+rate//2:length+rate+rate//2],2000)[0]
            print('after release',round(after,4))
            assert after<.20

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('kit',type=Path)
    a=p.parse_args()
    check(a.folder,a.kit/'mods/bond/ash-theme.bin')
