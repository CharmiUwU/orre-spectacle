"""Which moves a look shows with its second blow, and with its second shot. host/xd/modelattacks.inc of the game source says how the game uses it.

A row: the look's two numbers in the packs, a word for its blows, a word for its shots. Bits 5 to 9: the second motion is the one for the
body, the fist, the leg, the tail, the teeth, by the model's own controller. With SWORD the bits are Sword's numbers from 30 on, by its own table."""
from pathlib import Path

from fb import T

import controllers
import hits

RUSH, UNTOLD, FIRST, SECOND, SWORD = 0x0800, 0x1000, 0x2000, 0x4000, 0x8000
BODY, FIST, LEG, TAIL, TEETH = (1 << number for number in range(5, 10))
TURNED = SECOND | BODY | FIST | LEG | TEETH                             # (not the tail: such a blow turns its back to the target, that is how it strikes)
SECOND_BLOW, SECOND_SHOT = 1, 5                                         # in Sword's table: 0 to 3 are blows, 4 to 7 shots
BLOWS, SHOTS = range(2, 8), range(8, 13)                                # its numbers for a part of the body, and for a kind of shot


def sword_table(romfs):
    """Sword's own table: for each model 13 numbers, which clip it plays for each of the game's kinds of motion"""
    root = T.root((Path(romfs) / 'bin/battle/data_table/poke_data.prmb').read_bytes())
    nodes, values = root.vtables(0), root.vtables(1)
    rows = [nodes[row].vsc(1, 'I') for row in nodes[0].vsc(1, 'I')]
    return [[values[nodes[cell].sc(2, 'i')].table(1).sc(0, 'i') for cell in row] for row in rows if len(row) == 13]


def seconds(model):
    """has the look a second blow, a second shot of its own?"""
    motion = {section: number for number, sections in hits.attacks(model).items() for section in sections}
    wait = hits.motion_of(model, 0)
    return [motion.get(second) not in (None, wait, motion.get(first)) for first, second in ((2, 3), (1, 12))]


class Picks:
    """makes the rows. looks: {name of a look: (its game, its model)}; archives: {game: its files}; sword: sword_table(..)"""
    def __init__(self, choices, looks, archives, sword):
        self.looks, self.archives, self.sword, self.rows, self.known = looks, archives, sword, choices['sword'], {}
        self.rush = {name: kind for kind, names in choices['rush'].items() for name in names}
        self.straight = {kind: set(names) for kind, names in choices['straight'].items()}

    def controller(self, name):
        """{number of an attack: its clip}, {} for a model without a controller"""
        game, model = self.looks.get(name, (None, None))
        if game not in controllers.FOLDERS:
            return {}
        if model not in self.known:
            self.known[model] = controllers.read(self.archives[game], game, model)
        return self.known[model]

    def straighter(self, name, what):
        """for a move that names nothing: the one that keeps the face on the target where the other one turns it away"""
        return FIRST if name in self.straight['first ' + what] else SECOND if name in self.straight['second ' + what] else 0

    def row(self, name, model):
        """the two words of a look, None where nothing is known; model: as it is without the rush"""
        two_blows, two_shots = seconds(model)
        blows, shots = self.straighter(name, 'blow'), self.straighter(name, 'shot')
        told = bool(blows or shots)
        if name in self.rush:
            body = self.rush[name] == 'body' or self.rush[name] == 'moves' and self.controller(name).get(5) == 'attack03'
            return TURNED if self.rush[name] == 'turned' else RUSH * (self.rush[name] == 'moves') | BODY * body, shots
        game, own = self.looks.get(name, (None, None))
        if game == 'sword' and (two_blows or two_shots):
            numbers = self.sword[self.rows[own]]
            blows |= SWORD | sum(1 << i for i in BLOWS if two_blows and numbers[i] == SECOND_BLOW)
            shots |= SWORD | sum(1 << i for i in SHOTS if two_shots and numbers[i] == SECOND_SHOT)
            return blows, shots
        if two_blows:
            own = self.controller(name)
            blows |= sum(1 << number for number in range(5, 10) if own.get(number) == 'attack02') if own else UNTOLD
            told = told or bool(own)
        return (blows, shots) if told else None
