#!/usr/bin/env python3
"""Build stock Orre folders outside the launcher. Pass local paths or use the macOS picker."""
from pathlib import Path
import argparse
import datetime
import json
import platform
import shutil
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
import spectacle
from tools.common import require


def choose(message,folder=False):
    command='choose folder' if folder else 'choose file'
    result=subprocess.run(['osascript','-e',f'POSIX path of ({command} with prompt "{message}")'],
                          capture_output=True,text=True)
    if result.returncode:raise ValueError('Selection cancelled. No launcher files were changed.')
    return Path(result.stdout.rstrip('\n')).resolve(strict=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    preset=here/'selection.txt'
    specs=('stock',*spectacle.STOCK,'hd',*spectacle.HD,'stock-full',*spectacle.LATER)
    if preset.is_file():
        specs=(preset.read_text().strip(),)
    parser.add_argument('--packs',default=preset.read_text().strip() if preset.is_file() else 'stock',choices=specs)
    parser.add_argument('--inputs',type=Path)
    parser.add_argument('--out',type=Path)
    parser.add_argument('--work',type=Path,default=Path.home()/'Library/Caches/Orre-Spectacle')
    if 'stock-full' in specs:
        parser.add_argument('--with-cries',action='store_true',help='Add later cries to stock-full using Legends Arceus and vgmstream-cli')
    args=parser.parse_args()
    try:
        require((platform.system(),platform.machine())==('Darwin','arm64'),'Use an Apple silicon Mac.')
        require(args.packs in specs,'Unknown selection.')
        stock=args.packs.startswith('stock')
        selection=spectacle.resolve(args.packs)
        needed=sorted(set().union(*(spectacle.INPUTS[k] for k in selection)))
        if getattr(args,'with_cries',False):
            require(args.packs=='stock-full','Use --with-cries with the complete Pokédex kit.')
            require(shutil.which('vgmstream-cli'),'Install vgmstream-cli first. See README.md.')
            needed.append('arceus')
        if stock:
            tools=['git','node']
            if 'usum' in needed:tools+=['ffmpeg']
            if set(selection).intersection(spectacle.LATER):tools+=['clang','clang++','npm']
            for tool in tools:
                require(shutil.which(tool),f'Install {tool} first. See README.md.')
        with tempfile.TemporaryDirectory() as tmp:
            if not args.inputs:
                labels={'colo':'USA Colosseum ISO','usum':'already decrypted Ultra Sun cartridge image',
                        'sword':'updated Sword RomFS','sword-base':'base Sword RomFS',
                        'scarlet':'updated Scarlet RomFS','scarlet-base':'base Scarlet RomFS',
                        'za':'updated Legends Z-A RomFS','za-base':'base Legends Z-A RomFS',
                        'arceus':'Legends Arceus RomFS','hd':'parent of your Orre 4x texture folders'}
                values={k:choose('Choose the '+labels[k],k not in ('usum','colo')) for k in needed}
                args.inputs=Path(tmp)/'paths.json'
                args.inputs.write_text(json.dumps({k:str(p) for k,p in values.items()}))
            interactive=not args.out
            if interactive:
                parent=choose('Choose where to create a new folder for your packs',True)
                now=datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
                args.out=parent/('Orre-'+args.packs+'-'+now)
            args.cmd='build'
            spectacle.run(args)
        result=args.out/'Stock'/('mods/pokemon' if stock else 'custom-textures')
        print('Ready to copy into Orre:',result)
        if interactive:subprocess.run(['open',result],check=True)
    except (ValueError,OSError,subprocess.CalledProcessError) as e:
        parser.error(str(e))


if __name__=='__main__':
    main()
