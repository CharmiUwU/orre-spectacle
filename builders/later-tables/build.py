"""Rebuild the generation 8/9 tables with the pinned public Dex and our Orre changes."""
from pathlib import Path
import sys
import json
import subprocess
import tempfile
import shutil
import hashlib

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]))
from tools.common import PINS,require,files,sha,copy_dir,seal,verify


def build(ctx,dest):
    src=Path(ctx['launcher'])/'src'
    work=Path(ctx['work'])
    rev=hashlib.sha256(PINS['launcher'][1].encode())
    for name,path in files(here):rev.update(sha(path).encode())
    cache=work/'generation-tables'/rev.hexdigest()
    if cache.exists():
        verify(cache)
        copy_dir(cache,dest)
        (dest/'SHA256SUMS').unlink()
        return
    cache.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
        npm=Path(tmp)
        for name in ('package.json','package-lock.json'):
            shutil.copyfile(here/name,npm/name)
        subprocess.run(['npm','ci','--ignore-scripts','--no-audit','--no-fund','--no-progress',
                        '--registry=https://registry.npmjs.org'],cwd=npm,check=True)
        lib=npm/'tool'
        folder=lib/'generations'
        copy_dir(src/'generations',folder)
        patch=json.loads((here/'engine.json').read_text())
        js=src/'generations.js'
        require(sha(js)==patch['base'],'Unknown generations.js revision')
        body=js.read_text().splitlines(True)
        for start,count,lines in reversed(patch['edits']):body[start:start+count]=[lines]
        (lib/js.name).write_text(''.join(body))
        require(sha(lib/js.name)==patch['expected'],'Generation patch failed')
        for f in ('mechanics.js','evolution-ways.js'):shutil.copyfile(src/f,lib/f)
        for f in ('generate.cjs','extend.cjs'):
            shutil.copyfile(here/f,lib/f)
            subprocess.run(['node',lib/f],cwd=lib,check=True)
            (lib/f).unlink()
        shutil.copyfile(here/'abilities.json',folder/'gen9-abilities.json')
        dex=json.loads((folder/'gen9.json').read_text())
        require(len(dex['species'])>=284,'Generation table incomplete')
        seal(lib)
        lib.rename(cache)
    verify(cache)
    copy_dir(cache,dest)
    (dest/'SHA256SUMS').unlink()


if __name__=='__main__':
    ctx=json.loads(Path(sys.argv[1]).read_text())
    build(ctx,Path(ctx['mods'])/'later-tables')
