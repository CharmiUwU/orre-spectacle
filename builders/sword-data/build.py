"""Create the Sword pose table and the two local-only equipment pictures."""
from pathlib import Path
import sys
import json
import io
import struct
import re

import numpy as np
from PIL import Image

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import poses


def icon(path):
    raw=path.read_bytes()
    off=raw.index(b'BRTI')
    fmt,width,height=struct.unpack_from('<I4xII',raw,off+28)
    if (fmt>>8,width,height)!=(0x1a,64,64) or struct.unpack_from('<I',raw,off+52)[0]&7 != 1:
        raise ValueError('Expected a 64×64 BC1 Sword item texture.')
    table=struct.unpack_from('<Q',raw,off+112)[0]
    base=struct.unpack_from('<Q',raw,table)[0]
    result=np.zeros((32,32,4),dtype=np.uint8)
    for by in range(16):
        for bx in range(16):
            x=8*bx
            addr=(x//64)*1024+((by//8)%2)*512+(x%64//32)*256+(by%8//2)*64+(x%32//16)*32+(by%2)*16+x%16
            start,end,indices=struct.unpack_from('<HHI',raw,base+addr)
            # BC1 interpolation in the source 5/6/5 color space.
            colors=[]
            for c in [start,end]:
                colors.append(np.array([c>>11,(c>>5)&63,c&31],dtype=float)/[31,63,31])
            a,b=colors
            if start>end:
                colors.extend([(2*a+b)/3,(a+2*b)/3])
            else:
                colors.extend([(a+b)/2,None])
            for j in range(2):
                for i in range(2):
                    color=colors[(indices>>(16*j+4*i))&3]
                    if color is not None:
                        result[2*by+j,2*bx+i]=[*np.floor(color*255+.5).astype(int),255]
    # Only trim the light perimeter connected to the background.
    outside=result[:,:,3]==0
    white=result[:,:,:3].min(axis=2)>230
    for _ in range(3):
        adj=np.logical_or.reduce([np.roll(outside,(u,v),axis=(0,1)) for u in (-1,0,1) for v in (-1,0,1)])
        new=outside|(adj & white)
        if np.array_equal(new,outside):break
        outside=new
    result[outside]=0
    data=io.BytesIO()
    Image.fromarray(result).save(data,format='PNG',compress_level=9)
    return data.getvalue()


def pictures(base,rom,dest):
    src=base.read_text()
    src=src.replace('G6_ABILITY_PATCH) */',"""G6_ABILITY_PATCH)
 *   rusted-sword, rusted-shield: Zacian's and Zamazenta's items (host/gen9_items.h), from the player's Sword and Shield
 *   (romfs bin/appli/icon_item item_1103 and item_1104: 64 x 64 drawn at twice the size, taken back to 32 x 32 pixel
 *   for pixel, their white outline left out as the 3DS icons have none) */""")
    front,back=src.rsplit('static const struct',1)
    for i,key in [(1103,'rusted-sword'),(1104,'rusted-shield')]:
        data=icon(rom/f'item_{i}.bntx')
        name=key.replace('-','_')+'_png'
        front+=f'static const unsigned char {name}[] = {{\n'
        front+=',\n'.join('    '+', '.join(f'0x{x:02x}' for x in data[j:j+24]) for j in range(0,len(data),24))+',\n};\n'
        back=back.replace('\n};',f'\n    {{ "{key}", {name}, sizeof {name} }},\n}};')
    dest.write_text(front+'static const struct'+back)


def build(ctx,target):
    rom=Path(ctx['sword'])/'bin'
    target.mkdir(parents=True,exist_ok=True)
    poses.generate(rom/'battle/waza/sequence',target)
    pictures(Path(ctx['port'])/'host/itempictures.h',rom/'appli/icon_item',target/'itempictures.h')


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'sword-data')
