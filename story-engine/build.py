#!/usr/bin/env python3
"""Build private Shadow Stones game sources for the original Orre Launcher."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import port
import verify
import trainers
import reveals
from tools.common import sha

LAUNCHER = '7cae8a12066973bf1945e0bd88761e4ed4e29b03'
COLO = 'c2684d5dfc059603c7cb4c0063a9c383b5de8111'
XD = '919b71308ac76bf788b5ad8b67c8f7830793eaf1'
GAMES = {'colosseum': ('GC6E01', COLO), 'xd': ('GXXE01', XD)}
MODULES = {'roster','effects','stadiums','z','max','ordinary','mega','bond','items'}


def git(root, *args):
    return subprocess.check_output(
        ['git', '-C', root, '-c', 'user.name=Local Mods', '-c', 'user.email=local@localhost',
         '-c', 'commit.gpgsign=false', '-c', 'core.hooksPath=/dev/null', *args],
        env={**os.environ, 'GIT_TERMINAL_PROMPT':'0'}, text=True).strip()


def check(condition, msg):
    if not condition:
        raise ValueError(msg)


def launcher(tmp):
    path = tmp/'launcher'
    path.mkdir()
    git(path, 'init', '-q')
    git(path, 'fetch', '-q', '--depth=1', '--no-tags', 'https://github.com/chasem-dev/orre-launcher.git', LAUNCHER)
    check(git(path, 'rev-parse', 'FETCH_HEAD') == LAUNCHER, 'Unexpected launcher revision')
    git(path, 'checkout', '-q', '--detach', LAUNCHER)
    return path/'src'


def definition(src, game, kit, out):
    # Bind the game to the matching story edits and verify them on every build.
    settings = src/'tools/orre11_settings.json'
    record = json.loads(settings.read_text())
    check(set(record['modules'])==MODULES and record['decomp']==XD,
          'Build and verify the full 11g Preview 2 kit first. Select all nine modules.')
    record['settings'].pop('ORRE11_PREVIEWS', None)
    if game=='colosseum':
        record['settings']['COLO_DYNAMAX_HEIGHT']='44'
    record['kit']=str(kit)
    record['decomp']=GAMES[game][1]
    record['reveals']=sha(out/'mega-roster.bin')
    record['story']=hashlib.sha256((out/(game+'.in')).read_bytes()).hexdigest()
    settings.write_text(json.dumps(record, ensure_ascii=False, indent=2)+'\n')
    script = src/'tools/orre11.py'
    t = script.read_text().replace('Orre-11g.git', 'Shadow-Stones-'+game+'.git')
    t = t.replace('spectacle-11g','shadow-stones')
    t = port.change(t, "os.getenv('COLO_GAME') == 'xd'", "(os.getenv('COLO_GAME') or 'colosseum') == "+repr(game))
    t = t.replace("Select Pokémon XD in Orre.", "Select "+game+" in Orre.")
    t = t.replace('XD Decomp','custom Decomp')
    t = port.change(t,"    deps=game/'deps/pkmn-xd'",f"""    story=root/'{game}.in'
    require(story.resolve()==story and story.is_file() and digest(story)==record['story'],
            'Restore the matching {game}.in next to the Game repository.')
    record['settings']['COLO_STORY_EDITS']=str(story)
    roster=root/'mega-roster.bin'
    require(roster.resolve()==roster and roster.is_file() and digest(roster)==record['reveals'],
            'Restore mega-roster.bin next to the Game repository.')
    record['settings']['COLO_POKEMON_PACKS']=str(roster)
    root=Path(record['kit'])
    deps=game/'deps/pkmn-{game}'""")
    script.write_text(t)


def guide(out, game, stadiums):
    plan = json.loads((out/(game+'.plan')).read_text())
    lines = ['Shadow Stones • Spectacle',game.upper(), '',
             'Game repository   '+str(out/('Shadow-Stones-'+game+'.git')),
             'Branch            shadow-stones', 'Leave the Decomp override blank.',
             'Private saves     ~/.orre-shadow-stones-'+game,
             '', 'Press R in the move list to arm or cancel a special action.',
             'A compatible stone or crystal takes priority over Dynamax.',
             'Shadow Pokémon return to their base form with their item after the battle.',
             '', 'SHOPS']
    for place, goods in plan['shopGuide']:
        lines.extend([place, '  '+goods,''])
    lines.append('ORIGINAL SHADOW STONES ENCOUNTERS')
    for b in plan['classic']:
        lines.append(f"{b['key']:7}  {b['trainer']}   Lv. {b['level']} {b['pokemon']}   {b['item']}")
    lines.extend(['', 'SPECTACLE ENCOUNTERS', 'The star marks an added Shadow Pokémon.'])
    for b in sorted(plan['report'],key=lambda b:(b['level'],b['key'])):
        star='★' if b['shadow'] else ' '
        lines.append(f"{star} {b['kind']:5} Lv. {b['level']:2}  {b['name']}  {b['item']}   ·   {b['area']}   [{b['key']}]")
    if game=='colosseum':
        lines.extend(['','STADIUMS', 'Mt. Battle visits all 53 stadiums by the end of area 6.'])
        for key, name, row in plan['venues']:
            lines.append(f"{key:7} {name}   ·   {stadiums[row]}")
    return '\n'.join(lines)+'\n'


def create(kit, colo, xd, dest, inputs, work):
    check(not dest.exists() and not dest.is_symlink(),'Choose an unused output folder.')
    check(kit not in dest.parents, 'Put the new folder next to Spectacle, outside its contents.')
    for folder in [kit,dest]:
        check(len(os.fsencode(folder))<220 and not set(';\n\r').intersection(str(folder)), 'Use a shorter, single-line folder name.')
    for game,iso in [('colosseum',colo),('xd',xd)]:
        with iso.open('rb') as f:
            check(iso.stat().st_size==1459978240 and f.read(8)==GAMES[game][0].encode()+bytes(2),
                  f'Expected a full US revision 0 {game} ISO.')
    base=kit/'Orre-11g.git'
    check(base.is_dir(),'Choose the full Spectacle folder containing Orre-11g.git.')
    with (kit/'mods/mega/mega-evolution-4.bin').open('rb') as f:
        check(f.read(8)==b'MGFX\0\0\0\5','The full v5 Mega effect is required.')
    check(int(subprocess.check_output(['node','-p','process.versions.node.split(".")[0]']))>=22,'Use Node.js 22 or later.')
    stadiums=verify.library(kit)
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent,prefix='.story-') as tmp:
        tmp=Path(tmp)
        out=tmp/'staged'
        out.mkdir()
        print('Loading the Orre 0.7.1 story editor and reading both discs…',flush=True)
        src=launcher(tmp)
        for game in GAMES:
            repo=tmp/game
            git(tmp,'clone','-q','--no-hardlinks','-b','spectacle-11g',base,repo)
            if game=='colosseum':
                subprocess.run(['node',HERE/'teams.cjs',src,repo/'host',kit,out,colo,xd],check=True)
                reveals.prepare(repo/'host', kit, out, inputs, work)
            definition(repo,game,kit,out)
            port.adapt(repo,game)
            trainers.install(repo, game, colo if game == "colosseum" else xd)
            shutil.copyfile(out/(game+'.h'),repo/'host/story_trainers.h')
            if game=='xd':
                shutil.copyfile(out/'venues.h',repo/'host/story_venues.h')
                (out/'venues.h').unlink()
            (out/(game+'.h')).unlink()
            (out/(game+'-guide.txt')).write_text(guide(out,game,stadiums).replace(str(out),str(dest)))
            git(repo,'add','-f','host','tools','port_src')
            if game=='colosseum':
                git(repo,'add','-f','patches/series/870-story-model-space.patch')
            git(repo,'switch','-q','-c','shadow-stones')
            git(repo,'commit','-qm','Enable the local '+game+' story campaign')
            # A single local branch. No remotes or online service.
            result=out/('Shadow-Stones-'+game+'.git')
            git(tmp,'clone','-q','--bare','--no-hardlinks','--single-branch',repo,result)
            git(result,'remote','remove','origin')
            check(git(result,'rev-parse','shadow-stones')==git(repo,'rev-parse','HEAD'),'Game source did not match')
        check(not dest.exists(), 'Output appeared during the build.')
        out.rename(dest)
    for game in GAMES:
        print(game, dest/('Shadow-Stones-'+game+'.git'))
    print('Set the Game branch to shadow-stones. Keep this folder and the original Spectacle kit in place.')


if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    for name in ('kit','colo','xd','out','inputs','work'):
        args.add_argument('--'+name,required=True,type=Path)
    a=args.parse_args()
    try:
        create(*(x.expanduser().resolve() for x in (a.kit,a.colo,a.xd,a.out,a.inputs,a.work)))
    except (ValueError,OSError,subprocess.CalledProcessError) as ex:
        raise SystemExit('Shadow Stones could not build. '+str(ex))
