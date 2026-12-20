"""Probe Battle Bond with an installed theme and an isolated host stub."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
def check(theme):
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        (folder/'colo.h').write_text("""#include <stdint.h>
typedef int32_t s32;
typedef uint32_t u32,gptr;
typedef int16_t s16;
typedef float f32;
void colo_log(const char*,...);
""")
        exe=folder/'probe'
        subprocess.run(['clang','-std=c11','-O2','-Wall','-Werror','-I',tmp,root/'tests/check_bond.c',
                        root/'engine/src/host/xd/ash_music.c','-o',exe],check=True)
        invalid=folder/'invalid'
        with theme.open('rb') as track:
            invalid.write_bytes(track.read(32))
        for value in ('',str(folder/'missing'),str(invalid),str(theme)):
            subprocess.run([exe,*([theme] if value==str(theme) else [])],check=True,
                           env=dict(os.environ,XD_ASH_THEME=value),timeout=30)
        print('Normal music stayed on for absent, missing and truncated tracks')

if __name__=='__main__':check(Path(sys.argv[1]).resolve(strict=True)/'mods/bond/ash-theme.bin')
