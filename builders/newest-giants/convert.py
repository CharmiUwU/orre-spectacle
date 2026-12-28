"""The steps that make a finished giant from its first conversion and Sword's files."""
import always
import eye_moves
import joint_turns
import keys
import marks
import pictures
import scales
import swaps
from giant import Giant
from source import Source


def move(blob, how):
    """the marks of its blows, and joints that turn and grow as Sword's do"""
    blob = marks.set_marks(blob, how['hits'])
    blob = joint_turns.hurt(blob, how['sword'])
    return joint_turns.unflipped(scales.freed(blob, how['sword']))


def paint(blob, source, wanted):
    """-> the giant with the parts, the eyes and the pictures that Sword's files say it has"""
    giant = eye_moves.follow(swaps.put_in(Giant(blob, source), wanted), wanted)
    pictures.repaint(giant, wanted)
    return giant


def convert(blob, how, shiny):
    """how: the giant's row in giants.json"""
    wanted = how['pictures']
    source = Source(how['sword'], shiny, {n: p['sheet_of'] for n, p in wanted.items() if 'sheet_of' in p})
    giant = paint(move(blob, how), source, wanted)
    if 'always' in how:
        later = Giant(keys.settled(giant.build()), source, giant.hidden)
        later.recall(giant)
        always.add(later, **how['always'])
        return swaps.hide(later)
    return keys.settled(swaps.hide(giant))
