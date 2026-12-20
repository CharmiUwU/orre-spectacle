"""Read battle resources directly from the player's decrypted Ultra Sun cartridge."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import atexit
from cartridge import _exefs_code


def setup(ctx, feature):
    sys.path.insert(1,str(Path(ctx['launcher'])/'scripts/3ds2pkx'))
    scratch=tempfile.TemporaryDirectory(dir=ctx['work'],prefix=feature+'-')
    atexit.register(scratch.cleanup)
    root=Path(scratch.name)
    (root/'tools').mkdir()
    (root/'work').mkdir()
    dest=Path(ctx['mods'])/feature
    dest.mkdir(parents=True)
    return root/'work', dest


def load_audio(rom, path):
    import ctrsnd, bcsar
    start, size=rom.files['/data/sound/niji_sound.bcsar']
    rom.f.seek(start)
    ctrsnd._A=bcsar.Bcsar(rom.f.read(size))
    # Read the item lists referenced by the battle sequence commands at runtime.
    code=_exefs_code(path)
    entries={}
    for index in range(24):
        count, addr=struct.unpack_from('<II',code,0x5013F8+index*8)
        offset=addr-0x100000
        if count and (offset<0 or offset+4*count>len(code)):
            raise ValueError('Unsupported Ultra Sun sound table')
        entries[str(index)]=list(struct.unpack_from(f'<{count}I',code,offset)) if count else []
    ctrsnd._L=entries


def sound(path, out, selections):
    import rom3ds, mix, render
    with rom3ds.Rom3DS(path) as rom:
        load_audio(rom,path)
        for number, name in selections.items():
            script=out/f'{number:04d}.bin'
            script.write_bytes(rom.garc('/a/0/8/8').get_entry(number))
            print(f'Rendering audio for {name}',flush=True)
            mixer=mix.Mixer(str(script))
            left,right=mixer.render()
            render.write_wav(str(out/(name+'.wav')),left,right,gain=.5)
