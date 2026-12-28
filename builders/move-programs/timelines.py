"""Scarlet's battle timelines: the commands of a move that play in an ordinary single battle."""
from scarlet import decode


def timeline(archive, n):
    """[] where the game has no single timeline for the move (its parts lie in several files)"""
    stem = 'ew%04d' % n
    data = archive.read(f'effect/battle_ew/{stem}/{stem}{"_attack" if n == 905 else ""}.trtml')       # (905 charges first)
    return [e for e in decode(n, stem, data)['events'] if e['selected']] if data else []
