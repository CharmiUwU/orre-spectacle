"""The weather and the terrain that last. No script of Sword names these effects: the battle itself plays them from the tick on
at which a script switches the weather on (c260), 60 ticks later, until it ends.

A key has an end, so a piece is cut out of them here. Their files stay as they are but for the numbers in CHANGES; pictures,
programs, colours, sizes, speeds and counts are Sword's.
  timing     the 60 ticks before the first drop are left out
  fades      how long it comes and goes: 20 and 30 ticks instead of 50 to 90, so that it fits into a turn's end
  _range     the drops right before the lens. Each of them falls for ever through a box and comes in again above, which the
             player of the effects does not know: instead of it a higher column of them, as dense, that falls past
  -fill      what is in the air already when it has been raining for a while: the same drops once, strewn over their way down
  terrain    it goes with the key's last 30 ticks. Its sets for the lens (_cam) are left out: no file says how far before the
             lens they hang
At a turn's end the stage stands in the light that Sword's own table of the weathers has for it, and back with the drops."""
import math
import os
from pathlib import Path
import struct

from fb import T
import vfxb

# where the fields lie in an emitter's block, and their form
FIELDS = dict(follow=('B', 0x753), fade_alpha=('B', 0x755), fade_time=('i', 0x768), fade_in_time=('i', 0x76C), trans=('3f', 0x770),
              one_time=('B', 0x7F0), timing=('i', 0x7F8), duration=('i', 0x7FC), rate=('f', 0x800), interval=('i', 0x808),
              volume=('B', 0x838), radius=('3f', 0x85C))
COMES, GOES = 20, 30        # ticks
BEGINS, TURN = 120, 96      # ticks for which the drops fall in the key of its beginning and at a turn's end


def in_the_air(rate, speed, slower, gravity=0., height=2000.):
    """how many drops are between the cloud and the floor: `rate` a tick, their speed up to `slower` percent less, `gravity` more each tick"""
    ticks, steps = 0, 400
    for i in range(steps):
        v = speed * (1 - (i + .5) / steps * slower / 100)
        ticks += (height / v if not gravity else (-v + math.sqrt(v * v + 2 * gravity * height)) / gravity) / steps
    return round(rate * ticks)


def grains(ticks):
    """the grains of sand. 96 of them fly through a round box of 8 m, 15 to 30 cm a tick, and who leaves it comes in again on the
    other side. Without that: as dense, over a longer box against the wind, so that the last ones have just come in at the end"""
    way = 30. * ticks
    half = 800. + way / 2
    count = 96 * (2 * half * 1600) / (math.pi * 800 * 800)
    return dict(volume=11, trans=(-way / 2, 0., 0.), radius=(half, 800., 800.), rate=round(count / 12, 2))


def before_lens(ticks, half, aside, box, speed, count):
    """the drops before the lens: `count` of them in a box of +-half cm, `aside` cm to the sides, falling `speed` cm a tick; they go with the camera"""
    way = speed * ticks
    height = half + way / 2
    return dict(follow=0, one_time=1, duration=1, interval=0, timing=0, rate=float(round(count * height / half)), volume=11 if box else 9,
                trans=(0., 15. + way / 2, 0.), radius=(aside, height, aside))


def filled(count):
    return dict(TURNS, one_time=1, duration=1, rate=float(count), interval=0, volume=9, trans=(0., 1000., 0.), radius=(2500., 1000., 6000.))


TURNS = dict(timing=0, fade_in_time=COMES, fade_time=GOES, fade_alpha=1)
AT_ONCE = dict(timing=0, fade_time=GOES)
SHRUNK = dict(timing=0, fade_alpha=1, fade_time=GOES)
NEVER = dict(timing=30000)
ENDS = dict(fade_alpha=1, fade_time=GOES)

# piece: (its file, {emitter: fields})
CHANGES = {
    'ee050_grs01-start': ('ee050_grs01', dict.fromkeys(('02_smoke01_lo', '02_smoke_xz_lo', 'leaf_lo'), ENDS)),
    'ee051_mst01-start': ('ee051_mst01', dict.fromkeys(('02_smoke01_lo', '02_smoke_xz_lo'), ENDS)),
    'ee052_elc01-start': ('ee052_elc01', dict.fromkeys((
        'pri_line_thun01', 'pri_line_thun02', '02_smoke01_lo', '02_smoke_xz_lo', '02_smoke02_xz_lo', '02_smoke02_lo',
        'thunder_blue_lo', 'thunder_yellow_lo'), ENDS)),
    'ee053_psy01-start': ('ee053_psy01', dict.fromkeys(('02_thunder01_lo', '02_smoke01_lo', '02_smoke_xz_lo'), ENDS)),
    'et001_rain01-start': ('et001_rain01', {'drop': AT_ONCE, 'sibuki': SHRUNK}),
    # (what begins its 20 m later than that does not come into the picture before the rain goes)
    'et001_rain01-turn': ('et001_rain01', {'drop': dict(TURNS, one_time=1, duration=40), 'sibuki': TURNS}),
    'et001_rain01-fill': ('et001_rain01', {'drop': filled(in_the_air(70 / 2, 40, 50)), 'sibuki': NEVER}),
    'et001_rain01_range-start': ('et001_rain01_range', {
        'drop': dict(before_lens(BEGINS, 40., 30., False, 2.5, 120), fade_time=GOES),
        'drop02': dict(before_lens(BEGINS, 60., 60., True, 3.5, 120), fade_time=GOES)}),
    'et001_rain01_range-turn': ('et001_rain01_range', {
        'drop': dict(TURNS, **before_lens(TURN, 40., 30., False, 2.5, 120)),
        'drop02': dict(TURNS, **before_lens(TURN, 60., 60., True, 3.5, 120))}),
    'et002_hail01-start': ('et002_hail01', {'drop': SHRUNK, 'ice': SHRUNK}),
    'et002_hail01-turn': ('et002_hail01', {'drop': TURNS, 'ice': TURNS}),
    'et002_hail01-fill': ('et002_hail01', {'drop': filled(in_the_air(2 / 5, 40, 60, .3)), 'ice': filled(in_the_air(2 / 5, 40, 50, .3))}),
    'et002_hail01_range-start': ('et002_hail01_range', dict.fromkeys(('drop_Copy1', 'ice'), dict(SHRUNK, follow=0))),
    'et002_hail01_range-turn': ('et002_hail01_range', dict.fromkeys(('drop_Copy1', 'ice'), dict(TURNS, follow=0))),
    'et003_sandstorm01-start': ('et003_sandstorm01', {
        'pri_kem_dome': AT_ONCE, 'pri_kem_dome02_tubu': AT_ONCE, 'drop02': dict(grains(BEGINS), **AT_ONCE)}),
    'et003_sandstorm01-turn': ('et003_sandstorm01', {
        'pri_kem_dome': TURNS, 'pri_kem_dome02_tubu': TURNS, 'drop02': dict(TURNS, **grains(TURN))}),
    'et004_sunny01-start': ('et004_sunny01', {
        'pri_kem_dome02': AT_ONCE, 'pri_shine_dome01_onece': dict(fade_time=GOES), 'pri_shine_dome02_onece': dict(fade_time=GOES)}),
    'et004_sunny01-turn': ('et004_sunny01', dict.fromkeys(('pri_kem_dome02', 'pri_shine_dome01_onece', 'pri_shine_dome02_onece'), TURNS)),
}
# key: [(piece, its first tick)]; each goes with the key's last 30 ticks
PIECES = {
    'common-rain': [('et001_rain01-start', 40), ('et001_rain01_range-start', 40)],
    'common-hail': [('et002_hail01-start', 40), ('et002_hail01_range-start', 40)],
    'common-sandstorm': [('et003_sandstorm01-start', 40)],
    'common-sun': [('et004_sunny01-start', 45)],
    'common-grassy': [('ee050_grs01-start', 0)],
    'common-misty': [('ee051_mst01-start', 0)],
    'common-electric': [('ee052_elc01-start', 0)],
    'common-psychic': [('ee053_psy01-start', 0)],
    'common-rain-turn': [('et001_rain01-fill', 0), ('et001_rain01-turn', 0), ('et001_rain01_range-turn', 0)],
    'common-hail-turn': [('et002_hail01-fill', 0), ('et002_hail01-turn', 0), ('et002_hail01_range-turn', 0)],
    'common-sandstorm-turn': [('et003_sandstorm01-turn', 0)],
    'common-sun-turn': [('et004_sunny01-turn', 0)],
}
# key: (event, its bank, tick): what the battle itself plays with them; in the other keys the script has the sound already
SOUNDS = {
    'common-rain': ('Play_et001_rain', 'et001_rain', 40),
    'common-rain-turn': ('Play_et001_rain', 'et001_rain', 0),
    'common-hail-turn': ('Play_et002_snow', 'et002_snow', 0),
    'common-sandstorm-turn': ('Play_et003_sand', 'et003_sand', 0),
    'common-sun-turn': ('Play_et004_shine', 'et004_shine', 0),
}
# A weather that begins with a turn's last action: the game's message closes 96 to 102 ticks after its start, and the key of the
# turn's end follows at once. Sword's scripts take the dark of the start back at ticks 129 or 139 to 160, so both would lie on
# the stage for 58 ticks. Here the dark goes as the light of the turn's end comes. (Only these ticks are ours.)
BRIGHT_AGAIN = 100, 120
# How much of the light on the stage is the first of the table's two lights is in no file: three fifths is ours (the rain comes
# out as strong as the game's own dimming in the rain).
FIRST_LIGHT = .6
LIGHT_COMES = 18            # ticks


def table():
    """{weather: its row in Sword's table}; rows 9 to 12 are the battle's own, in the order of the numbers of c260"""
    rows = T.root((Path(os.environ['ORRE_SWORD']) / 'bin/field/param/weather/weather_data.bin').read_bytes()).vtables(0)
    return dict(zip(('sun', 'rain', 'hail', 'sandstorm'), rows[9:13]))


def lens():
    """how far before the camera the drops hang, in cm"""
    distance = {row.sc(5, 'f') for row in table().values()}
    if len(distance) != 1:
        raise ValueError('Sword has other distances for the drops before the lens.')
    return distance.pop()


def stage(weather):
    """what the stage's colours are multiplied by: each light turns itself to 1 - weight + weight x strength x colour"""
    lights = [table()[weather].table(i) for i in (12, 17)]
    lights = [[light.sc(i, 'f') for i in range(5)] for light in lights]
    return [round(min(1., sum(share * (1 - w + w * s * c[j]) for share, (w, s, *c) in zip((FIRST_LIGHT, 1 - FIRST_LIGHT), lights))), 3)
            for j in range(3)]


def screen(key, rows):
    """the rows of a key's screen (command c333 darkens the stage) with what is ours in them"""
    weather, _, turn = key.removeprefix('common-').partition('-')
    if weather not in ('rain', 'hail', 'sandstorm'):
        return rows
    if not turn:
        back = [r for r in rows if r['c'] == 333 and r['a'] > 0]
        if len(back) != 1 or any(back[0]['v'][:4]):
            raise ValueError(f'{key}: the script brightens the stage in another way.')
        back[0]['a'], back[0]['b'] = BRIGHT_AGAIN
        return rows
    light = {'c': 333, 'size': 0, 'ease': 0, 'mode': 1, 'mask': 7, 'i0': 0, 'i1': 0}      # (mode 1: times a colour, in units of 0.3)
    return rows + [dict(light, a=a, b=b, v=[.3 * x for x in colour] + [1., 0.])
                   for a, b, colour in ((0, LIGHT_COMES, stage(weather)), (TURN - GOES, TURN, (1., 1., 1.)))]


def blocks(archive):
    """{emitter: place of its block}"""
    found = {}

    def walk(section):
        at = section.off + section.bin
        name = archive[at + 16:at + 80].split(b'\0')[0].decode()
        if name in found:
            raise ValueError(f'Two emitters are called {name}.')
        found[name] = at
        for child in section.children():
            walk(child)
    for top in vfxb.top_sections(archive)[1]:
        if top.magic == 'ESTA':
            for effect in top.children():
                for emitter in effect.children():
                    walk(emitter)
    return found


def piece(name, archive):
    """the file of a piece; archive(name) gives Sword's own"""
    source, changes = CHANGES[name]
    data = bytearray(archive(source))
    at = blocks(bytes(data))
    for emitter, fields in changes.items():
        for field, value in fields.items():
            form, offset = FIELDS[field]
            struct.pack_into('<' + form, data, at[emitter] + offset, *(value if isinstance(value, tuple) else (value,)))
    return bytes(data)


def sets(key, ticks):
    """a key's pieces in the form of places.part: in the middle of the field, as the terrain's own effects are (they have no placing command)"""
    out = []
    for i, (name, first) in enumerate(PIECES.get(key, ())):
        at = dict(kind='ground', node=None, offset=[0., 0., 0.], side_param=None, ref=None)
        track, space = [], 'world'
        if '_range' in name:            # in the camera's axes: right, up, ahead
            at, space = dict(at, kind='camera', offset=[0., 0., lens()]), 'camera'
            track = [dict(at, cmd='c115', conditions={}, move=False, raw='', pct=100, turn=1, along=0, ease=0, axes=[1, 1, 1], **{'from': first, 'to': first})]
        size = {'from': first, 'to': first, 'xyz': [1., 1., 1.], 'conditions': {}, 'rel': 0, 'ease': 0}
        out.append(dict(pack=name, start=first, end=ticks, stop=ticks - GOES, group=900 + i, conditions={}, anchor=at, track=track, scale=[size],
                        rotate_deg=[0., 0., 0.], commands=[], space=space, early=0, turns=[], arcs=[], aims=[]))
    return out
