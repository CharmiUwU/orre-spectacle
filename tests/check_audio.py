"""Validate a full 11g audio bank without starting Orre or playing a sound."""
import argparse
from collections import Counter
import mmap
from pathlib import Path
import struct
import sys

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
from check_effects import need, sound


def rows(data):
    _,_,count,table=struct.unpack_from('>4sIII',data)
    result={}
    for i in range(count):
        name,side,ch,frames,hz,pos,samples,cry,gain,flags=struct.unpack_from('>24sBBHIIIHHI',data,table+48*i)
        result[name.rstrip(b'\0').decode(),side]=(ch,frames,hz,samples,cry,gain,flags,pos)
    return result


def compare(file, reference):
    with file.open('rb') as local,reference.open('rb') as ref, \
         mmap.mmap(local.fileno(),0,access=mmap.ACCESS_READ) as a, \
         mmap.mmap(ref.fileno(),0,access=mmap.ACCESS_READ) as b:
        current,expected=rows(a),rows(b)
        need(current.keys()==expected.keys(),'Unexpected sound key set')
        histogram=Counter()
        for key,entry in current.items():
            other=expected[key]
            need(entry[:-1]==other[:-1],f'Changed duration, cry or audio format for {key}')
            size=entry[3]*4
            x=np.frombuffer(a[entry[-1]:entry[-1]+size],'<i2').astype(np.int32)
            y=np.frombuffer(b[other[-1]:other[-1]+size],'<i2').astype(np.int32)
            diff=int(np.abs(x-y).max())
            need(diff<=2 and (not key[0].startswith('z-') or diff==0),f'Difference of {diff} on {key}')
            histogram[diff]+=1
        print('Sound keys and timing matched. Entries by maximum absolute PCM difference',dict(sorted(histogram.items())))


def check(file,reference=None):
    indexed=sound(file)
    groups=Counter(key.partition('-')[0] for key,side in indexed)
    need(groups=={'z':88,'move':1028,'entrance':4,'return':6,'max':38,'gmax':66},'Missing sound families')
    for (name,side),(ticks,samples,_) in indexed.items():
        if name.startswith('z-'):
            need(side==0,'Unexpected extra Z audio channel')
        else:
            need((name,1-side) in indexed,'Missing alternate mix for '+name)
    print('1,230 sound entries passed. All 514 regular sequences and 57 Max or transition sequences have two mixes.')
    if reference:
        compare(file,reference)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file',type=Path)
    parser.add_argument('--reference',type=Path)
    args=parser.parse_args()
    check(args.file,args.reference)
