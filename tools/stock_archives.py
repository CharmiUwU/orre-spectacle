"""Assemble source-only previews from a fixed list of reviewed installer files."""
import argparse
import hashlib
from pathlib import Path
import re
import sys
import tempfile
from zipfile import ZipFile,ZipInfo,ZIP_DEFLATED

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from tools.common import ROOT,require,seal,verify
from spectacle import HD,STOCK,LATER,VERSION

FILES=('Create Packs.command','stock.py','spectacle.py','tools/common.py','tools/stages.py','tools/textures.py',
       'tools/stock/ORRE-LICENSE','builders/stock/build.py','builders/stock/numbers.json',
       'builders/stock/pokemon.cjs','tests/check_pokemon.cjs')
LABELS={'stock':'all 148 fixed forms','stock-ash':'Ash-Greninja','stock-mega':'50 Mega and Primal forms',
        'stock-special':'six battle forms','stock-regional':'91 alternate forms','hd':'all three texture packs',
        'hd-xd':'XD textures','hd-pbr':'Battle Revolution textures','hd-usum':'Ultra Sun textures'}
LABELS.update({'stock-full':'all 514 Pokémon entries','stock-za':'49 Legends Z-A Mega forms',
               'stock-max':'33 G-Max forms','stock-later':'218 later species','stock-variants':'66 later forms'})
RECIPES={
    'stock-later':'build.py create.cjs',
    'gmax-models':'bntx.py build.py decoder.cpp fb.py final4_build.py fixes4.py gcfg.py gcloud.py gfpak.py gmaxfix.py run_sword.py skinbake.c skinbake.py stdafx.h switch2pkx.py sword.py targets.json texdec.c trinity.py',
    'switch-models':'build.py run_trinity.py targets.json variants.py',
    'motion':'trpfs.py',
    'voices':'bnk.py msadpcm.py events.json build.py',
    'max-forms':'names.json',
    'za-models':'build.py face_view.json fix_a.py fix_b.py fix_c.py fix_d.py legs_fix.py skinbake_art.c targets.json',
    'later-tables':'abilities.json build.py engine.json extend.cjs generate.cjs package-lock.json package.json',
}


def extras(spec):
    if spec not in (*LATER,'stock-full'):return {}
    groups=['gmax-models','stock-later','later-tables']
    if spec in ('stock-max','stock-full'):groups+=['max-forms']
    if spec!='stock-max':groups+=['motion','switch-models']
    if spec in ('stock-za','stock-full'):groups+=['za-models']
    if spec=='stock-full':groups+=['voices']
    selected={}
    for folder in groups:
        for name in RECIPES[folder].split():
            rel=f'builders/{folder}/{name}'
            path=ROOT/rel
            require(path.resolve()==path and path.is_file(),'Unexpected source path '+rel)
            selected[rel]=path.read_bytes()
    return selected

PRIVATE=re.compile(r'/Users/|/Volumes/|/private/|/home/|/tmp/|[.]codex/|192[.]168[.]|gh[pousr]_[a-zA-Z0-9]{15}|PRIVATE KEY')


def package(dest):
    dest=dest.resolve()
    require(not dest.exists() and not dest.is_relative_to(ROOT),'Choose a new folder outside the source')
    require(set(LABELS)=={'stock','hd','stock-full',*STOCK,*HD,*LATER},'Unreviewed selections')
    common={}
    for name in FILES:
        file=ROOT/name
        require(file.resolve()==file and file.is_file(),'Unexpected source path '+name)
        common[name]=file.read_bytes()
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        folder=Path(temp)/'kits'
        folder.mkdir()
        for spec,label in LABELS.items():
            body={**common,**extras(spec),'selection.txt':(spec+'\n').encode(),
                  'README.md':(ROOT/'docs/STOCK.md').read_text().replace('%%PACK%%',label).encode()}
            for name,content in body.items():
                require(not PRIVATE.search(content.decode('utf8')) and b'\x00' not in content,
                        'Review '+name+' for sensitive material')
            body['SHA256SUMS']=''.join(hashlib.sha256(blob).hexdigest()+'  '+key+'\n'
                                      for key,blob in sorted(body.items())).encode()
            base=f'Orre-{VERSION}-{spec}-preview'
            path=folder/(base+'.zip')
            with ZipFile(path,'x') as archive:
                for key,blob in sorted(body.items()):
                    info=ZipInfo(base+'/'+key)
                    info.external_attr=(0o100755 if key.endswith('.command') else 0o100644)<<16
                    info.compress_type=ZIP_DEFLATED
                    archive.writestr(info,blob)
            with ZipFile(path) as archive:
                require(len(archive.namelist())==len(body) and not archive.testzip(),'Bad ZIP')
                for key,blob in body.items():
                    require(archive.read(base+'/'+key)==blob,'ZIP entry mismatch')
        seal(folder)
        print('Verified',verify(folder),'source-only stock previews')
        folder.rename(dest)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('dest',type=Path)
    package(cli.parse_args().dest)
