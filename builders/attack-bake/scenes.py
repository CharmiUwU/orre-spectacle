"""The battle effects of Scarlet and Legends: Z-A: their effect files, what is mended in them, and the timelines that start them."""
import math
from pathlib import Path

import scarlet
from trpfs import FS

# scripts that do not simply have a move's number: the attack behind a turn of charging, other types and other users of a move
SCRIPTS = {905: '_attack', 10905: '', 20873: '_fire', 30873: '_water', 40873: '_fighting', 20904: '_fire', 30904: '_water', 40904: '_grass',
           50904: '_rock', 851: '_00', 888: '_1', 20888: '_2', 906: '_1', 30906: '_poke_only_2', 907: '_2', 911: '_poke_only_1',
           20911: '_poke_only_2'}
READY = 'cmn_ready_foot_tp15_01'        # Z-A's rings under a body that gathers strength
ENDLESS = ('ew0861_spin_lop', 'ew0905_bullet02', 'ew0892_charge', 'ew0902_chasen')
LENGTHWISE = 'ew0876_at_beam'


class Scenes:
    """what the two games hold of their battle effects; both arguments are folders with a game's files"""

    def __init__(self, scarlet_files, za_files):
        self.files, self.za = (FS(Path(p) / 'arc') for p in (scarlet_files, za_files))

    def effect(self, name):
        """an effect file (VFXB) by its name"""
        if name == READY:
            found = self.za.read('ik_effect/data/battle/cmn/ready/%s.ptcl' % name)
        elif name.startswith('ew0920'):
            found = self.za.read('ik_effect/data/battle/ew09/ew0920/%s.ptcl' % name)
        else:
            found = self.files.read('effect/battle_ew/%s/%s.ptcl' % (name[:6], name))
        if not found:
            raise ValueError('The effect file %s is not in the game' % name)
        return found

    def timeline(self, number):
        """(length, [(object, command, from, to, its values)]) of a move's script: what counts in a plain battle, by its begin"""
        name = 'ew%04d%s' % (number % 10000, SCRIPTS.get(number, ''))
        d = scarlet.read(self.files, number, name)
        events = sorted((e for e in d['events'] if e['selected']), key=lambda e: e['start'])
        return d['frames'], [(e['target'], e['command'].split('/')[-1], e['start'], max(e['start'], e['end'] - 1), e['args']) for e in events]


def mend(name, records):
    """what the player does in another way than the source"""
    if name == LENGTHWISE:              # a set is stretched along its z; this beam lies along the y of an emitter that is turned by pi
        for r in records:
            if r['mesh'] >= 0:
                r['rot_axes'][0] = 1
                r['rot_init'][0] = -math.pi * .5
                r['rot_add'][0] = r['rot_add_rand'][0] = r['rot_init_rand'][0] = 0.
    if name in ENDLESS:                 # their scripts fade these particles out when they stop the set
        for r in records:
            if r['infinite_life'] and not r['fade_alpha']:
                r['fade_alpha'] = 1
                r['fade_time'] = max(4, r['fade_time'])
