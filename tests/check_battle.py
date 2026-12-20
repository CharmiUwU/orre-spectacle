"""Replay exhibitions offscreen from a verified native test build. Keep your output private."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import time

# Link the stock build objects into a separate executable with no window or chooser.
# Only the menu object changes. The game still calls its own selector and validates
# a real team's available choices. No socket, launcher state or regular cards.
CHOOSER=r"""
#include <stdio.h>
#include <stdlib.h>
extern int orre11_select(unsigned, unsigned);
int orre11_menu(void) {
    if (!getenv("SMS_HEADLESS") || !getenv("REPLAY_SHOW") || !getenv("REPLAY_ARENA")) return 0;
    return orre11_select(atoi(getenv("REPLAY_SHOW")),atoi(getenv("REPLAY_ARENA")));
}
"""

def link(game,work):
    build=game/'build'
    output=work/'xd-check'
    source=work/'select.c'
    source.write_text(CHOOSER)
    obj=source.with_suffix('.o')
    opts=['-arch','arm64','-mmacosx-version-min=11.0']
    subprocess.run(['clang',*opts,'-c',source,'-o',obj],check=True)
    args=shlex.split((build/'xd-game/link/cmd.rsp').read_text())
    if args[:2]!=['-o',str(build/'xd')]:raise ValueError('Expected an unmodified Orre link command')
    args[1]=str(output)
    args[args.index(str(build/'xd-game/host/orre11_menu.m.o'))]=str(obj)
    rsp=work/'test.rsp'
    rsp.write_text('\n'.join(json.dumps(word) for word in args))
    subprocess.run(['clang++',*opts,'@'+str(rsp)],cwd=game,check=True)
    for dep in ['SDL2.framework','libMoltenVK.dylib']:
        if (build/dep).exists():(work/dep).symlink_to(build/dep)
    return output

def check_playback(text, shows, first, count):
    """Require the promised effects in each completed exhibition, even if combat ended."""
    parts=text.split('Spectacle: ')[1:]
    if len(parts)<count:raise ValueError('Missing exhibition log')
    for offset,part in enumerate(parts[:count]):
        show=shows[(first+offset)%len(shows)]
        if not part.startswith(show['title']+' in '):raise ValueError('Unexpected show for '+show['title'])
        part=part.split('): battle_end',1)[0]
        seen=set(re.findall(r'fx: move (\S+) starts at retrace',part))
        seen.update(f'z-{number}-{phase}' for number,phase in
                    re.findall(r'ZFX: (\d+) (attack|buildup) starts at retrace',part))
        missing=set(show['keys'])-seen
        if missing:
            raise ValueError(show['title']+' did not play '+', '.join(sorted(missing)))


def run(game,iso,out,show,arena,count,every,seconds,shows=None):
    out.mkdir(parents=True)
    frames=out/'frames'
    frames.mkdir()
    exe=link(game,out)
    log=out/'battle.log'
    env=dict(PATH='/usr/bin:/bin:/usr/sbin:/sbin', HOME=str(out), TMPDIR=str(out),
             SMS_HEADLESS='1',SMS_GX_SCALE='1',COLO_NOCARD='1',COLO_GAME='xd',
             COLO_AUDIO='0',COLO_AUDIO_WAV=str(out/'mix.wav'),COLO_DETERMINISTIC='1',
             XD_HARNESS_LOG='1',COLO_MECHANICS_LOG='1',COLO_BATTLE_POLISH_LOG='1',
             SMS_GX_SHADER_CACHE='0',REPLAY_SHOW=str(show),REPLAY_ARENA=str(arena))
    if every:env.update(SMS_GX_DUMP_DIR=str(frames),SMS_GX_DUMP_EVERY=str(every))
    start=time.monotonic()
    with log.open('wb') as stream:
        proc=subprocess.Popen(['/usr/bin/nice','-n','14',exe,iso],cwd=game,env=env,
                              stdin=subprocess.DEVNULL,stdout=stream,stderr=subprocess.STDOUT)
        try:
            prev=0
            while time.monotonic()-start<seconds:
                text=log.read_text(errors='replace')
                if 'exhibition diverged' in text:raise ValueError('Exhibition choice failed')
                if proc.poll() is not None:raise RuntimeError('Game exited before results. See '+str(log))
                completed=text.count('): battle_end')
                if completed!=prev:
                    prev=completed
                    print('Finished',completed,'of',count,round(time.monotonic()-start,1),'seconds',flush=True)
                if completed>=count:
                    if shows is not None:check_playback(text,shows,show,count)
                    return
                time.sleep(.5)
            raise TimeoutError('No result. See '+str(log))
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:proc.wait(timeout=5)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--check-full',action='store_true',help='Require featured effects for the complete gameplay edition')
    for k in ('game','iso','out'):ap.add_argument(k,type=Path)
    for k,default in [('show',0),('arena',0),('count',1),('every',0),('seconds',300)]:
        ap.add_argument('--'+k,type=int,default=default)
    a=ap.parse_args()
    shows=None
    if a.check_full:
        shows=json.loads((Path(__file__).resolve().parents[1]/'engine/exhibitions.json').read_text())['shows']
    run(a.game.resolve(strict=True),a.iso.resolve(strict=True),a.out.absolute(),
        a.show,a.arena,a.count,a.every,a.seconds,shows)
