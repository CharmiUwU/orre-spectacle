"""Make a local-only Game source from a verified upstream revision and local conversions."""
import json
from pathlib import Path
import subprocess
from engine.exhibitions import edits, render
from tools.common import ROOT, PINS, files, git, require, sha, verify

BRANCH='spectacle-11n'
REPOSITORY='Orre-11n.git'
SOURCE=ROOT/'engine'
# Tables read from the player's games while building, and their places in the Game source.
GENERATED={
    **{name:'host/'+name for name in (
        'gen8_dmxaura_data.inc','gmm_rooms.inc','itempictures.h','max_pose_times.inc','motion_tracks.inc',
        'move_camera_keys.inc','move_camera_shows.inc','move_doubles_looks.inc','xd_move_doubles.inc',
        'xd_move_doubles_cam.inc','xd_move_tracks.inc','xd_prop_data.inc','xd_zsize.inc')},
    **{name:'host/xd/'+name for name in ('attackkinds.inc','attackpicks.inc','attackrushes.inc')},
    **{name:'port_src/xd/'+name for name in ('dmxpicdata.inc','dmxprograms.inc','dmxshotdata.inc')},
    'gx_layer_programs.inc':'ext/sms_gx/src/gx_layer_programs.inc',
}


def patched_sources(port, generated, enabled):
    data={}
    for part in sorted((SOURCE/'edits').glob('*.json')):
        for name,change in json.loads(part.read_text(encoding='utf-8')).items():
            path=port/name
            require(path.resolve()==path and port in path.parents and sha(path)==change['base'],
                    'Unexpected upstream version of '+name)
            lines=path.read_text(encoding='utf-8').splitlines(keepends=True)
            end=len(lines)
            for start,count,new in reversed(change['edits']):
                require(0<=start<=start+count<=end,'Invalid source edit in '+name)
                lines[start:start+count]=[new]
                end=start
            data[name]=''.join(lines).encode()
    for name, path in files(SOURCE/'src'):
        require(not (port/name).exists() and name not in data,'Unexpected existing source: '+name)
        data[name]=path.read_bytes()
    require(sha(port/'host/itempictures.h')=='327a47cdb955085f4f00154a292d86c18da7f9abd60b9d3a46d6e6d88c4102ea',
            'Wrong item picture table revision')
    for name,place in GENERATED.items():
        path=generated/name
        require(path.is_file() and not path.is_symlink(),'Missing generated header '+name)
        require(place not in data,'Two sources for '+place)
        data[place]=path.read_bytes()
    for name,pairs in edits().items():
        body=data.get(name)
        if body is None: body=(port/name).read_bytes()
        for old,new in pairs:
            require(body.count(old.encode())==1,'Missing or ambiguous exhibition anchor in '+name)
            body=body.replace(old.encode(),new.encode())
        data[name]=body
    deck=json.loads((SOURCE/'exhibitions.json').read_text())
    data['host/xd/orre11_data.inc']=render(deck,enabled).encode()
    for dst,src in [('host/orre11.inc','battle.inc'),('host/orre11_menu.m','menu.m'),
                    ('host/xd/orre11_show.inc','show.inc'),('tools/orre11.py','prepare.py')]:
        data[dst]=(SOURCE/src).read_bytes()
    script=(port/'build.sh').read_bytes()
    marker=b'. "$P/tools/env.sh"'
    require(script.count(marker)==1,'Unexpected game build script')
    data['build.sh']=script.replace(marker,b'python3 -I -B "$P/tools/orre11.py" "$P"\n'+marker)
    return data


def local_repository(port, dest, data):
    pin=PINS['port'][1]
    require(git(port,'rev-parse','HEAD')==pin and not git(port,'status','--porcelain','--ignored'),
            'Expected a clean port at the tested pin')
    require(not dest.exists(),'Choose a fresh install location.')
    subprocess.run(['git','init','-q','--bare','-b',BRANCH,dest],check=True)
    git(dest,'fetch','-q','--no-tags','--depth=1',str(port),pin)
    git(dest,'read-tree',pin)
    entries=[]
    for name,body in sorted(data.items()):
        blob=subprocess.check_output(['git','-C',dest,'hash-object','-w','--stdin'],input=body).strip().decode()
        mode='100755' if name=='build.sh' or (port/name).exists() and (port/name).stat().st_mode & 0o111 else '100644'
        entries.append(f'{mode} {blob}\t{name}\0')
    subprocess.run(['git','-C',dest,'update-index','-z','--index-info'],input=''.join(entries).encode(),check=True)
    tree=git(dest,'write-tree')
    revision=git(dest,'-c','user.name=Local Orre build','-c','user.email=build@localhost',
                 '-c','commit.gpgsign=false','commit-tree',tree,'-p',pin,'-m','Build Spectacle 11n locally')
    git(dest,'update-ref','refs/heads/'+BRANCH,revision)
    for file in ('index','FETCH_HEAD'):
        (dest/file).unlink(missing_ok=True)
    require(git(dest,'rev-parse','HEAD')==revision,'Local Game source is incomplete.')
    git(dest,'fsck','--no-dangling')
    return revision


def assemble(ctx):
    out=Path(ctx['out'])
    settings={'COLO_COOP':'0','COLO_QUICK_MOVES':'0','COLO_FAST_STATUS':'0'}
    enabled=[k for k in ctx['packs'] if (ROOT/'modules'/(k+'.json')).is_file()]
    require('roster' in enabled,'The engine requires the roster.')
    sums={}
    for key in enabled:
        folder=out/'mods'/key
        verify(folder)
        pack=json.loads((folder/'pack.json').read_text())
        require(pack['id']==key and pack['version']=='11n' and set(pack['requires'])<=set(enabled),
                'Unsatisfied dependencies in '+key)
        for k,v in pack['settings'].items():
            require(k not in settings,'Duplicate setting '+k)
            if v.startswith('@/'):
                path=folder/v[2:]
                require(path.resolve()==path and folder in path.parents and path.exists(),'Missing local data '+k)
                v='@/'+path.relative_to(out).as_posix()
            settings[k]=v
        for line in (folder/'SHA256SUMS').read_text().splitlines():
            h,name=line.split('  ',1)
            sums[f'mods/{key}/{name}']=h
    if 'trainers' in enabled:
        require((out/'Trainers.txt').is_file(),'The list of the trainers is missing.')
        settings['COLO_TRAINER_LIST']='@/Trainers.txt'      # (the player's own list, it may change at any time)
    from tools.catalog import create
    create(out,enabled)
    settings.setdefault('COLO_DYNAMAX','0')
    if (out/'Previews').is_dir():settings['ORRE11_PREVIEWS']='@/Previews'
    port=Path(ctx['port'])
    data=patched_sources(port,Path(ctx['generated']),enabled)
    data['tools/orre11_settings.json']=json.dumps(dict(decomp=PINS['decomp'][1],modules=enabled,
                                                       data=sums,settings=settings),sort_keys=True).encode()
    revision=local_repository(port,out/REPOSITORY,data)
    print('Local Game source',revision,'on',BRANCH,flush=True)
