"""Run from the original launcher's clone, before the compiler starts."""
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys


def require(value, message):
    if not value:
        raise SystemExit('Spectacle: ' + message)


def git(folder,*args):
    return subprocess.check_output(['git','-C',folder,*args],text=True).strip()


def digest(path):
    result=hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda:stream.read(1024*1024), b''):
            result.update(chunk)
    return result.hexdigest()


def check_source(game):
    require(os.getenv('COLO_GAME') == 'xd', 'Select Pokémon XD in Orre.')
    require(sys.platform == 'darwin' and platform.machine() == 'arm64','Use an Apple silicon Mac.')
    origin=Path(git(game,'remote','get-url','origin'))
    require(origin.is_absolute() and origin.name=='Orre-11g.git','Choose the absolute path to Orre-11g.git.')
    require(git(game,'rev-parse','HEAD') == git(origin,'rev-parse','spectacle-11g'),
            'Re-select the spectacle-11g branch in Orre and rebuild.')
    root=origin.resolve(strict=True).parent
    require(len(os.fsencode(root))<240 and not set(';\n\r').intersection(str(root)),'Choose a shorter install path.')
    record=json.loads((game/'tools/orre11_settings.json').read_text())
    deps=game/'deps/pkmn-xd'
    require(git(deps,'rev-parse','HEAD') == record['decomp'], 'Clear the XD Decomp override.')
    for name,expected in record['data'].items():
        path=root/name
        require(path.resolve()==path and path.is_file() and digest(path)==expected,
                'Missing or changed '+name+'. Restore your installation before building.')
    settings=[]
    for key,value in record['settings'].items():
        if value.startswith('@/'):
            path=root/value[2:]
            require(path.resolve()==path and path.exists() and root in path.parents,'Invalid local path for '+key)
            value=str(path)
        settings.append('    {'+json.dumps(key)+', '+json.dumps(value,ensure_ascii=False)+'},\n')
    header=game/'host/orre11_paths.h'
    require(header.resolve()==header,'Unexpected link for generated header.')
    content='static const char *const orre11_settings[][2] = {\n'+''.join(settings)+'};\n'
    if not header.exists() or header.read_text()!=content:
        header.write_text(content)
    print('Verified Spectacle 11g data for '+', '.join(record['modules']),flush=True)


if __name__=='__main__':
    check_source(Path(sys.argv[1]).resolve(strict=True))
