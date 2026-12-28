"""Package the complete edition and individual gameplay selections from reviewed source."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import sys
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from tools.common import ROOT, require, seal, verify
from tools.stock_archives import PRIVATE
from spectacle import resolve, missing_recipes, MODULES, VERSION

SUFFIXES={'.py','.c','.cc','.cpp','.h','.inc','.m','.js','.cjs','.patch','.html','.json','.md','.txt'}
KITS={'all':('game-source','Complete gameplay edition'),
      '00':('00-engine','XD game source and exhibition picker'),
      '01':('01-roster','Expanded roster'),
      '02':('02-effects','Shared effects and sound library'),
      '03':('03-stadiums','Stadiums'),
      '04':('04-z-moves','Z-Moves'),
      '05':('05-dynamax','Dynamax and Gigantamax'),
      '06':('06-moves','Regular moves'),
      '07':('07-mega','Mega Evolution and Primal Reversion'),
      '08':('08-battle-bond','Battle Bond'),
      '09':('09-items','Item icons'),
      '10':('10-trainers','Trainers of Pokémon Masters EX')}


def check_venue_profiles():
    """Recreate every pinned script before publishing, even on a warm build machine."""
    base=ROOT/'builders/stadiums'
    venues=json.loads((base/'venues.json').read_text())
    profiles=json.loads((base/'profiles.json').read_text())
    require([r['id'] for r in venues]==list(range(66,119)),'Wrong arena order')
    referenced={tag for row in venues for tag in row['scripts'].values()}
    require(referenced==set(profiles),'Missing or unused stadium converter profile')
    # Use the actual installer, which applies the edits and checks the resulting hash.
    old_path=sys.path[:]
    try:
        profile=runpy.run_path(str(base/'build.py'))['profile']
        with tempfile.TemporaryDirectory() as tmp:
            for row in venues:
                dest=Path(tmp)/str(row['id'])
                dest.mkdir()
                try:
                    profile(row,dest)
                    for script in dest.glob('*.py'):
                        compile(script.read_bytes(),str(script),'exec')
                except (KeyError,ValueError,SyntaxError) as error:
                    raise ValueError(f"Stadium {row['id']}: {error}") from error
    finally:
        sys.path[:]=old_path
    return len(venues),len(profiles)


def source_files():
    check_venue_profiles()
    body={}
    listing=Path(__file__).with_name('game_files.txt').read_text().splitlines()
    require(listing==sorted(set(listing)), 'The source list must be unique and sorted')
    for rel in listing:
        src=ROOT/rel
        require(src.resolve()==src and src.is_file() and ROOT in src.parents,'Invalid source '+rel)
        require(src.suffix in SUFFIXES or rel=='tools/stock/ORRE-LICENSE','Invalid type '+rel)
        name='README.md' if rel=='docs/GAME.md' else rel
        require(name not in body and '\\' not in name,'Invalid name '+name)
        data=src.read_bytes()
        require(not PRIVATE.search(data.decode('utf-8')) and b'\0' not in data,'Review '+name)
        body[name]=data
    return body


def write_kit(folder,source,selection):
    slug,title=KITS[selection]
    name=f'Orre-{VERSION}-{slug}-preview'
    packs=resolve(selection)
    require(not missing_recipes(packs),'Incomplete converters')
    body=source.copy()
    body['selection.txt']=(selection+'\n').encode()
    numbers=', '.join(f'{MODULES.index(k):02d}' for k in packs)
    header=f'# Orre Spectacle {VERSION} · {title}\n\nThis download selects **{selection}** and installs **{numbers}**. Run the commands below as written for this selection.\n'
    body['README.md']=header.encode()+body['README.md'].split(b'\n',1)[1]
    body['SHA256SUMS']=''.join(hashlib.sha256(blob).hexdigest()+'  '+key+'\n'
                              for key,blob in sorted(body.items())).encode()
    path=folder/(name+'.zip')
    with ZipFile(path,'x') as z:
        for key,blob in sorted(body.items()):
            entry=ZipInfo(name+'/'+key,(2026,1,1,0,0,0))
            entry.external_attr=0o100644<<16
            z.writestr(entry,blob,compress_type=ZIP_DEFLATED)
    with ZipFile(path) as z:
        require(z.testzip() is None and len(z.namelist())==len(body),'Invalid ZIP')
        for key,blob in body.items():
            require(z.read(name+'/'+key)==blob,'Archive mismatch for '+key)
    print(len(body),'entries in',path.name,flush=True)


def package(dest,individual=False):
    dest=dest.resolve()
    require(not dest.exists() and not dest.is_relative_to(ROOT),'Choose a new directory outside this project')
    source=source_files()
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        folder=Path(tmp)/'delivery'
        folder.mkdir()
        for selection in (KITS if individual else ['all']):
            write_kit(folder,source,selection)
        seal(folder)
        verify(folder)
        folder.rename(dest)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dest',type=Path)
    parser.add_argument('--individual',action='store_true',help='Add a preselected download for each feature')
    args=parser.parse_args()
    package(args.dest,args.individual)
