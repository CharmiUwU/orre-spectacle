"""The three tables of the attacks that the game is compiled with, and where they belong in its source."""
import hashlib
from pathlib import Path
import re

import kinds
import picks
from rows import PARTS
from tools.common import require, write_json

ROWS = {'attackpicks.inc': 1273, 'attackkinds.inc': 701, 'attackrushes.inc': 66}      # looks, moves and moves that are in them


def numbers(path):
    """what a table says, without its comment"""
    return hashlib.sha256(re.sub(r'/\*.*?\*/|\s+', '', path.read_text(), flags=re.S).encode()).hexdigest()


def write(ctx, dest, packs, names, looks, choices, tracks):
    """packs: as they are without the rush; names: {row of a pack: its look}; looks: {look: (its game, its model)}; tracks: the
    table of the moves' tracks -> {table: the sum of its numbers}"""
    from trpfs import FS                                # (it looks for its tool when it is loaded)
    archives = {game: FS(Path(ctx[game]) / 'arc') for game in ('scarlet', 'za')}
    maker = picks.Picks(choices, looks, archives, picks.sword_table(ctx['sword']))
    known = {}
    for pack in packs:
        for tag in pack.parts.keys() & set(PARTS):
            for number, form, _, pieces in pack.models(tag):
                words = maker.row(names.get((tag, number, form)), pieces[0])
                if words:
                    require((number, form) not in known, f'Two looks with the numbers {number} and {form}')
                    known[number, form] = words
    moves = kinds.kinds(archives['scarlet'], tracks)
    rushes = kinds.rushes(archives['za'], moves)
    tables = {'attackpicks.inc': (len(known), "a look's two numbers in the packs, what its second blow is for, what its second shot is for",
                                  ['{%d,%d,0x%04x,0x%04x},' % (*look, *words) for look, words in sorted(known.items())]),
              'attackkinds.inc': (sum(map(any, moves.values())), "by a move's national number: Scarlet's number of its motion, and 16 times Sword's less 29",
                                  kinds.kind_rows(moves)),
              'attackrushes.inc': (len(rushes), "a move's national number; 1: every look that can rushes, 0: a look whose blow with the body is the rush",
                                   ['{%d,%d},' % row for row in sorted(rushes.items())])}
    for name, (count, what, rows) in tables.items():
        require(count >= ROWS[name], f'{name} has only {count} entries of {ROWS[name]}: some files of Scarlet, Sword or Legends: Z-A are missing')
        (dest / name).write_text(f'/* {what} */\n' + '\n'.join(rows) + '\n')
    write_json(dest / 'places.json', {name: 'host/xd/' + name for name in tables})
    return {name: numbers(dest / name) for name in tables}
