"""Which of Sword's battle scripts plays which common effect.

The game looks these keys up by their names. NAME-g is Sword's own version for a Dynamax Pokemon. What hurts at a turn's
end and Spectral Thief's theft are asked for like moves: move-NUMBER, with a row in the table of moves."""
import struct

from choice import Rule
import script

# What differs from the rule of the older moves: c6 67 the battle's own view (66: a field move's view over the whole field;
# 68 to 70: larger ones for raids and giants); c25: the voices in a stadium with people, never; c29: 231 the stars of a shiny
# Pokemon in the first place (234, 237, 240: in the other three; 232, 235, 238, 241: its squares).
RULE = Rule({0: (1, 7), 1: (1, 4), 5: (65,), 6: (67,), 8: (101, 103), 12: (61,), 23: (173,), 25: (), 27: (214,), 29: (231,)})
# the same for the sounds: one value of each condition, c1 (the side) and c0 (the kind of battle) are the mixer's
SOUND_CONDITIONS = {4: 63, 5: 65, 6: 67, 8: 101, 12: 61, 23: 173, 27: 214, 29: 231}

ONE = {     # on one Pokemon; each has a version for a Dynamax Pokemon, whose script ends in _g
    'stat-up': 'es008', 'stat-down': 'es009', 'sleep': 'es001', 'poison': 'es002', 'burn': 'es003', 'freeze': 'es004',
    'paralysis': 'es005', 'confusion': 'es006', 'infatuation': 'es007', 'heal': 'es010', 'pp-heal': 'es011',
    'cured': 'ee016',               # a condition is healed: a sound only, for every size
    'weather-hit': 'ee015',         # hurt by hail or sand
    'hit': 'es062',                 # hurt without an attacker
    'blocked': 'ee024',             # Protect stops an attack
    'berry': 'ee006', 'item-used': 'ee005', 'item-given': 'ee004', 'shiny': 'ee003',
    'status-blocked': 'es012'}      # Safeguard and the like keep a condition off it
FIELD = {   # over the whole field
    'rain': 'et001', 'hail': 'et002', 'sandstorm': 'et003', 'sun': 'et004', 'weather-ends': 'et000',
    'grassy': 'ee050', 'misty': 'ee051', 'electric': 'ee052', 'psychic': 'ee053',
    'grassy-ends': 'ee050_1', 'misty-ends': 'ee051_1', 'electric-ends': 'ee052_1', 'psychic-ends': 'ee053_1'}
TRAPS = {   # the damage at a turn's end
    50463: 'ew463_turn', 50611: 'ew611_turn', 50779: 'ew779_turn', 50819: 'ew819_turn'}
LATER = {   # on the Pokemon that comes in
    'healing-wish': 'ew361_heal', 'lunar-dance': 'ew461_heal'}
WEATHER_TURNS = ('rain', 'hail', 'sandstorm', 'sun')    # it goes on at a turn's end: pieces of the lasting effects, no script
TURN = 96                                               # their ticks

LEFT_BEHIND = {     # what G-Max Cannonade, Volcalith and Vine Lash do at a turn's end
    50765: 'eg765_0009_turn', 50770: 'eg770_0839_turn', 50773: 'eg773_0003_turn'}
THEFT = {20712: 'ew712_only'}                           # Spectral Thief takes the target's stats: between two texts, no blow


def scripted(key, name):
    return dict(key=key, script=name, parts=[[name, 0]], frames=script.load(name).frames)


def common():
    """the keys of the first group, in their order: key, script, parts [script, first tick], frames (ticks, 60 a second)"""
    keys = []
    for name, own in ONE.items():
        keys.append(scripted('common-' + name, own))
        if name != 'cured':
            keys.append(scripted(f'common-{name}-g', own + '_g'))
    keys += [scripted('common-' + name, own) for name, own in FIELD.items()]
    keys += [scripted(f'move-{number}', own) for number, own in TRAPS.items()]
    keys += [scripted('common-' + name, own) for name, own in LATER.items()]
    return keys + [dict(key=f'common-{name}-turn', script=FIELD[name], parts=[], frames=TURN) for name in WEATHER_TURNS]


def numbered(moves):
    return [scripted(f'move-{number}', own) for number, own in moves.items()]


def row(key):
    """a key's row in the table of moves, None for the keys that are looked up by name only"""
    kind, number = key['key'].split('-', 1)
    if kind != 'move':
        return None
    blows = [r.start for r in script.load(key['script']).records
             if r.idx == 18 and RULE.want(r) and struct.unpack_from('<ii', r.params) == (1, 16)]    # (the target flinches)
    hit = min(blows, default=-1)
    return (int(number), 0, key['key'].encode().ljust(16, b'\0'), key['frames'], hit if blows else key['frames'], -1, 0, 1, hit, int(bool(blows)), 0)
