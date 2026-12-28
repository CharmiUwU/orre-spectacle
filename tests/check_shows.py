"""Test local selector routing and JSON playback without starting XD or the launcher."""
import argparse
import json
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from tools.common import ROOT
from engine.exhibitions import render
from spectacle import MODULES, OPTIONAL, resolve
import subprocess
import tempfile
from itertools import combinations
from pathlib import Path


def require(cond, issue):
    if not cond:
        raise ValueError(issue)


def check(kit, game, appkit=False, selection='all'):
    script = Path(__file__).resolve().parent
    deck = json.loads((ROOT/'engine/exhibitions.json').read_text())
    host = game / 'host/xd'
    harness = (host / 'harness.inc').read_text()
    require('    h_listen();' not in harness and 'return orre11_active;' in harness, 'Listener enabled')
    reader = harness[harness.index('enum { JNULL,'):harness.index("/* ---- the game's names")]
    digit = next(line for line in (host / 'online.c').read_text().splitlines()
                 if line.startswith('static int hex_digit('))
    record=json.loads((game/'tools/orre11_settings.json').read_text())
    installed=set(record['modules'])
    available=set(MODULES[1:])
    settings=record['settings']
    expected=set(resolve(selection))-{'engine'}
    without={k for k in OPTIONAL if selection=='all' and k not in installed}
    if without:
        print('Built without:', ', '.join(sorted(without)), flush=True)
        expected-=without
    require(installed == expected, 'Requested and installed selection differ')
    shows=[s for s in deck['shows'] if s['pack'] in expected]
    stages=[s for s in deck['arenas'] if s['id']<66 or 'stadiums' in expected]
    require(len(shows)>0 and len(stages) in (44,97),'Invalid installed picker selection')
    require('COLO_NOCARD' not in settings, 'Story card disabled')
    require(render(deck, installed) == (host / 'orre11_data.inc').read_text(),
            'Installed build tables differ from local deck')
    require(len(deck['shows']) == 59 and len(deck['arenas']) == 97, 'Unexpected menu count')
    for a in stages if appkit else []:
        name = kit / 'Previews' / ('%02d.jpg' % a['id'])
        require(name.read_bytes()[:2] == b'\xff\xd8', name)
    modules = {name: json.loads((kit / 'mods' / name / 'pack.json').read_text())
               for name in installed}
    for name,mod in modules.items():
        require(mod['id']==name and set(mod.get('requires',[]))<=installed,'Module dependency '+name)
    valid = invalid = 0
    for n in range(len(available) + 1):
        for subset in combinations(sorted(available), n):
            enabled = set(subset)
            ok = 'roster' in enabled and ('effects' in enabled or
                                          not enabled.intersection({'z', 'max', 'ordinary'}))
            supported=bool(subset) and set(resolve(','.join(subset))) == enabled | {'engine'}
            require(supported == ok, subset)
            if supported: valid += 1
            else: invalid += 1
    print(f'{valid} supported selections and {invalid} incomplete selections checked', flush=True)
    with tempfile.TemporaryDirectory() as td:
        root = Path(td).resolve()
        # Compile the original game JSON reader and the actual shipped local router.
        # The C test stubs battle validation and checks indices, not rendered gameplay.
        (root / 'reader.inc').write_text(digit + '\n' + reader)
        (root / 'orre11_show.inc').write_bytes((host / 'orre11_show.inc').read_bytes())
        for packs in (installed, {'roster', 'stadiums'}, {'roster', 'z', 'effects'}, {'roster'}):
            (root / 'orre11_data.inc').write_text(render(deck, packs))
            driver = root / 'check_shows'
            subprocess.run(['clang', '-std=gnu11', '-Wall', '-Werror', '-Wno-unused-function',
                            '-I', root, script / 'check_shows.c', '-o', driver], check=True)
            subprocess.run([driver], check=True)
        if appkit:
            menu = (game / 'host/orre11_menu.m').read_text()
            for old, new in [('NSApplicationActivationPolicyRegular', 'NSApplicationActivationPolicyProhibited'),
                             ('[NSApp activateIgnoringOtherApps:YES];', ''),
                             ('[dialog runModal]', 'check_picker(dialog)')]:
                require(menu.count(old) == 1, 'Review menu before running in isolation')
                menu = menu.replace(old, new)
            (root / 'orre11_data.inc').write_bytes((host / 'orre11_data.inc').read_bytes())
            program = root / 'picker.m'
            program.write_text((script / 'check_menu.m').read_text() + '\n' + menu +
                               '\n' + (script / 'check_shows.c').read_text())
            driver = root / 'picker'
            subprocess.run(['clang', '-std=gnu11', '-DORRE_MENU_TEST',
                            f'-DEXPECTED_BATTLES={len(shows)}', f'-DEXPECTED_STAGES={len(stages)}', '-framework', 'Cocoa',
                            program, '-o', driver], check=True)
            subprocess.run([driver, kit / 'Previews'], check=True, timeout=30)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('kit', type=Path)
    parser.add_argument('game', type=Path)
    parser.add_argument('--packs', default='all', help='Expected gameplay selection')
    parser.add_argument('--appkit', action='store_true', help='Also test the hidden menu in a Mac login session')
    args = parser.parse_args()
    check(args.kit.resolve(strict=True), args.game.resolve(strict=True), args.appkit, args.packs)
