"""Prepare the complete source-only download set and check every archive offline."""
from pathlib import Path, PurePosixPath
import argparse
import hashlib
import re
import sys
import tempfile
import zipfile

root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root),str(root/'release')]
import game_archive
from spectacle import VERSION
from tools import stock_archives
from tools.common import require,seal,verify

def sources():
    names=set()
    for name in ('game_files.txt','project_files.txt'):
        listing=(root/'release'/name).read_text().splitlines()
        require(listing==sorted(set(listing)) and names.isdisjoint(listing),'Repeated or unsorted source list')
        names.update(listing)
    return names


def review(source):
    for name in sorted(source):
        path=root/name
        require(path.resolve()==path and root in path.parents and path.is_file(),'Missing or linked file '+name)
        if name.startswith('docs/screenshots/'):
            require(path.suffix in ('.jpg','.png') and path.stat().st_size<1_000_000,'Unexpected screenshot')
        else:
            text=path.read_text()
            require('\0' not in text and (name=='tools/stock_archives.py' or not stock_archives.PRIVATE.search(text)),
                    'Review content of '+name)
            require(not re.search(r'[A-Za-z0-9+/]{256,}',text),'Review embedded data in '+name)
    print(len(source),'source and documentation paths reviewed')


def audit(folder):
    game_archive.check_venue_profiles()
    source=sources()
    expected={f'Orre-{VERSION}-{name}-preview.zip':key for key,(name,_) in game_archive.KITS.items()}
    expected.update({f'Orre-{VERSION}-{key}-preview.zip':key for key in stock_archives.LABELS})
    require(verify(folder)==len(expected)==26,'Incomplete release')
    require({p.name for p in folder.glob('*.zip')}==set(expected),'Unexpected download list')
    entries=0
    for name,selection in expected.items():
        prefix=Path(name).stem+'/'
        with zipfile.ZipFile(folder/name) as z:
            paths=z.namelist()
            require(len(paths)==len(set(paths)) and z.testzip() is None,'Duplicate or corrupted entry')
            files={}
            for info in z.infolist():
                rel=info.filename.removeprefix(prefix)
                require(info.filename==prefix+rel and '\\' not in rel and
                        not PurePosixPath(rel).is_absolute() and '..' not in PurePosixPath(rel).parts,
                        'Invalid archive path')
                require(info.external_attr>>16 in (0o100644,0o100755),'Unexpected permissions')
                data=z.read(info)
                require(not stock_archives.PRIVATE.search(data.decode()) and b'\0' not in data,'Private content in '+rel)
                if rel not in ('selection.txt','README.md','SHA256SUMS'):
                    require(rel in source and not rel.startswith('docs/screenshots/') and
                            data==(root/rel).read_bytes(),'Source mismatch for '+rel)
                files[rel]=data
            require(files['selection.txt']==(selection+'\n').encode(),'Wrong selection '+name)
            checksums=files.pop('SHA256SUMS')
            require(checksums==''.join(hashlib.sha256(v).hexdigest()+'  '+k+'\n'
                                       for k,v in sorted(files.items())).encode(),'Inner checksum mismatch')
            entries+=len(files)
    print(len(expected),'verified downloads and',entries,'inner checksums')


def build(dest):
    dest=dest.resolve()
    require(not dest.exists() and not dest.is_relative_to(root),'Choose a new directory outside the checkout')
    review(sources())
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        temp=Path(temp)
        game_archive.package(temp/'game',individual=True)
        stock_archives.package(temp/'stock')
        combined=temp/'release'
        combined.mkdir()
        for family in ['game','stock']:
            for file in (temp/family).glob('*.zip'):file.rename(combined/file.name)
        seal(combined)
        audit(combined)
        combined.rename(dest)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dest',type=Path)
    parser.add_argument('--check',action='store_true',help='Check an existing download folder')
    args=parser.parse_args()
    (audit if args.check else build)(args.dest)
