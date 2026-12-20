"""Select a Sword Max sequence from the owner's private max_scene.zip.

Run `python -m arena.max_timeline --side rival --branch 123 --view 226` for
the timing report. Add --events for every command, in original order. Times
are 60 Hz Sword ticks. The last tick may carry camera cleanup commands.

eg_ball01 already contains the landing. eg_land01 is a separate cutscene
with its own clock, scale track, Pokémon motion and voice command.
"""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import PurePosixPath
import struct
from zipfile import ZipFile

from . import max_scene


SIDES = {'player': 1, 'rival': 2}
BRANCHES = (123, 124, 125, 126, 127)
CAMERAS = (50, 52, 53, 57, 58, 59, 61, 64)


def _vibration_id(name):
    """Sword's 64-bit ID for a named entry in vibration_data_table.prmb."""
    value = 0xcbf29ce484222645
    for c in name.upper().encode('ascii'):
        value = (value ^ c) * 0x100000001b3 & 0xffffffffffffffff
    return value


# Names resolved against the owner's vibration table. SESD 226 loads a cue,
# 225 plays it. In particular, the five opening pulses do not play at tick 0.
VIBRATIONS = {_vibration_id(s): s for s in (
    *(f'bt_eg_ball_intro_{i:02d}' for i in range(1, 6)), 'bt_eg_ball01_big',
    'bt_eg_storm_02', 'bt_eg_timeout_hado1', 'bt_eg_timeout_hado2',
    'bt_eg_down_ball_bomb1', 'bt_eg_down_ball_bomb2')}


def _decode(event, stream, index):
    """Keep every original argument word, including unknown flags and curves."""
    e = dict(event, index=index)
    offset, size, cmd = e['offset'], e['size'], e['command']
    payload = stream[offset:offset+size]
    if size % 4:
        raise ValueError(f'Unaligned Sword command {cmd}')
    words = struct.unpack(f'<{size//4}i', payload)
    e.update(words=words, command_hash=f'{struct.unpack_from("<Q", stream, offset-8)[0]:016x}')

    def floats(start, count=3):
        return struct.unpack_from(f'<{count}f', payload, start*4)

    def label(start):
        return payload[start*4:].split(b'\0', 1)[0].decode('ascii')

    if cmd == 2:
        e.update(actor=words[0], curve=words[7])
    elif cmd == 8:
        e.update(actor=words[0], node=words[1])
    elif cmd in (14, 40):
        e.update(actor=words[0], enabled=words[1])
    elif cmd in (15, 16, 236):
        e.update(enabled=words[0])
    elif cmd in (19, 20):
        e.update(actor=words[0], action=label(1), value=words[-1])
    elif cmd == 28:
        e.update(actor=words[0], color_from=floats(1, 4), color_to=floats(5, 4))
    elif cmd == 50:
        e.update(actor=words[0], node=words[1], eye=floats(2), target=floats(5), fov=floats(8, 1)[0])
    elif cmd == 52:
        e.update(preset=words[0])
    elif cmd == 57:
        e.update(shake=floats(0), axis=words[3])
    elif cmd == 58:
        e.update(roll=floats(0, 1)[0])
    elif cmd == 61:
        e.update(actor=words[129], joint=label(130))
    elif cmd in (110, 113, 139):
        e.update(joint=label(1 if cmd == 110 else 2))
    elif cmd in (124, 129, 132):
        e['position' if cmd == 124 else 'rotation'] = floats(0)
    elif cmd == 166:
        e.update(sound=label(0))
    elif cmd in (197, 333):
        e.update(rgba=floats(0, 4))
    elif cmd in (225, 226):
        cue, = struct.unpack('<Q', payload)
        e.update(vibration_id=f'{cue:016x}', vibration=VIBRATIONS.get(cue))
    elif cmd in (228, 229, 233):
        e.update(actor=words[0])
        e['rotation' if cmd == 233 else 'position'] = floats(3 if cmd == 229 else 1)
        e['curve'] = words[12 if cmd == 229 else 5]
    elif cmd in (238, 239):
        e.update(actor=words[0], action=label(1))
        if cmd == 239:
            e['value'] = words[-1]
    return e


def _read(archive, name):
    info = json.loads(archive.read('manifest.json'))
    if (info.get('version'), info.get('game')) != (1, 'sword-upd'):
        raise ValueError('Expected a Sword max_scene.zip archive')
    if name not in max_scene.SEQUENCES or name not in info['sequences']:
        raise ValueError(f'Unavailable Sword Max sequence {name!r}')
    assets = info['assets']
    path = f'battle/waza/sequence/{name}.bseq'
    record = assets[path]
    raw = archive.read(record['source'])
    if sha256(raw).hexdigest() != record['sha256']:
        raise ValueError(f'Damaged Sword sequence {name}')
    scene = json.loads(archive.read(record['track']))
    # Reparse the original stream before trusting exported event offsets.
    if scene != json.loads(json.dumps(max_scene.sequence(raw))):
        raise ValueError(f'Sword timeline disagrees with {name}.bseq')
    events = [_decode(e, raw, i) for i, e in enumerate(scene['events'])]
    tracks = {}

    def clip(key):
        data = json.loads(archive.read(assets[key]['track']))
        if data['fps'] != 60 or data['frames'] <= 0:
            raise ValueError(f'Unexpected Sword clip timing for {key}')
        tracks[key] = dict(frames=data['frames'], fps=data['fps'])
        return data

    for e in events:
        for ref in e.get('assets', ()):
            if ref not in assets:
                raise ValueError(f'Unresolved Sword reference {ref}')
            if ref.endswith('.gfbcama'):
                e['camera'] = ref
                if ref not in tracks:
                    clip(ref)
            if ref.endswith('.gfbanmcfg'):
                e['clips'] = assets[ref]['clips']
                for key in e['clips']:
                    if key in tracks:
                        continue
                    data = clip(key)
                    if PurePosixPath(key).name.startswith('eg_land'):
                        t = data['joints']['loc_attach']['translation']
                        # Original seek key at the bottom of the ball's arc.
                        tracks[key]['lowest'] = min(zip(t['frames'], t['values']),
                                                    key=lambda kv: kv[1][1])[0]

    if name in ('eg_ball01', 'eg_ball01_crw'):
        # The PC/ENM camera pair shares one throw. NPC trainer throws in
        # eg_ball02 are a different length and have different hand paths.
        throw, = [p for p in info['throws'] if '_pc0002_00_' in p]
        ball = clip(throw)
        waist = ball['joints']['Waist']['translation']
        # Translation relative to loc_attach remains zero (round-off below
        # 1e-12 cm) until the ball leaves the hand in the original motion.
        tracks[throw]['detach'] = next(f for f, xyz in zip(waist['frames'], waist['values'])
                                       if max(map(abs, xyz)) > 1e-6)
        for e in events:
            if e.get('motion') == 'ba_g_ballthrow01':
                e['clips'] = [throw]
                e['sync_action'] = e['motion']+'_end'

    return dict(scene, name=name, fps=60, sha256=record['sha256'], events=events, tracks=tracks)


def read(archive=max_scene.OUTPUT, name='eg_ball01'):
    """Read and cross-check the BSEQ, JSON track and referenced motion clocks."""
    if isinstance(archive, ZipFile):
        return _read(archive, name)
    with ZipFile(archive) as bundle:
        return _read(bundle, name)


def profiles(scene):
    """Return legal (growth, landing camera) pairs from the actual camera calls."""
    return [(e['conditions']['9'], e['conditions'].get('27'))
            for e in scene['events'] if e['command'] == 59 and '9' in e['conditions']]


def _conditions(scene, side, branch, view, audience, trainer, ball):
    if side not in SIDES:
        raise ValueError(f'Invalid Sword side {side!r}')
    active = {'1': SIDES[side]}
    if audience:
        active['25'] = 190
    pairs = profiles(scene)
    if pairs:
        legal = [v for b, v in pairs if b == branch]
        if not legal:
            raise ValueError(f'Invalid growth branch {branch}')
        active['9'] = branch
        if view is None:
            view = legal[0]
        if view not in legal:
            raise ValueError(f'Growth branch {branch} does not use camera predicate {view}')
        if view is not None:
            active['27'] = view
    elif view is not None:
        raise ValueError('Sequence has no landing camera branches')
    for key, value in (('30', trainer), ('11', ball)):
        available = {e['conditions'][key] for e in scene['events'] if key in e['conditions']}
        if value is not None:
            if value not in available:
                raise ValueError(f'Unknown predicate {key}={value}')
            active[key] = value
        elif key == '11' and available:
            raise ValueError('Select a ball predicate for eg_down_ball')
    return active


def select(scene, side='player', branch=123, view=None, audience=False, *, trainer=None, ball=None):
    """Keep matching commands, including all ties in their authored order.

    With no view specified, use the first matching camera declaration.
    Omit trainer to leave out trainer-specific overlays in eg_ball02/03.
    """
    active = _conditions(scene, side, branch, view, audience, trainer, ball)
    return [e for e in scene['events'] if e['conditions'].items() <= active.items()]


def _markers(events, motion):
    # A command 14 visibility toggle is distinct from a 261/258 reload.
    # Keep the actor audio commands separate from explicit voice events
    # since the actual species cry depends on the selected sound bank.
    markers = {}
    for e in events:
        cmd, start = e['command'], e['start']
        if cmd == 14 and e['actor'] == 0:
            markers['pokemon_show' if e['enabled'] else 'pokemon_hide'] = start
        elif cmd == 40:
            markers['max_on' if e['enabled'] else 'max_off'] = start
        elif cmd == 95:
            effect = PurePosixPath(e['assets'][0]).stem
            if effect in ('eg_hokaku_01_c02_ball_open01', 'eg_hokaku_01_c05_out_shine01',
                          'eg_land_shout_wind01'):
                markers[effect] = start
        elif cmd == 238:
            markers[e['action']] = start
        elif cmd == 261:
            markers['actor_reload'] = start
        elif cmd == 183:
            markers['actor_audio_183'] = start
        elif cmd == 185:
            markers['actor_audio_185'] = (start, e['end'])
        elif cmd == 180:
            markers['voice_180'] = start
        elif cmd == 52 and e['preset'] == 6:
            markers['battle_camera'] = start
        elif cmd == 8 and e['actor'] == 0:
            if e['end'] > start:
                markers.setdefault('scale_motion', start)
            if e['scale'] == [1., 1., 1.]:
                markers.setdefault('full_scale', e['end'])
    for entry in motion:
        if isinstance(entry, dict):
            if 'detach' in entry:
                markers['throw_select'] = entry['command']
                markers['ball_leaves_hand'] = entry['detach']
            if 'lowest' in entry:
                markers['landing_clip'] = entry['play']
                markers['ball_lowest'] = entry['lowest']
    return markers


def _report(scene, events):
    """Summarize named cues without assigning invented times to opaque commands."""
    result = dict(trainer=[], cameras=[], audio=[], vibration=[], growth=[], particles=[], actors={},
                  ball=[], transitions=[], motion=[], shakes=[])
    for e in events:
        cmd, a, b = e['command'], e['start'], e['end']
        if cmd in (14, 15, 16, 18, 24, 38, 39, 40, 41, 180, 183, 185, 231, 236, 258, 261):
            result['actors'].setdefault(str(cmd), []).append((a, b, *e['words']))
        if cmd in (238, 239):
            result['trainer'].append((a, e['action'], e.get('value')))
        if cmd in CAMERAS:
            result['cameras'].append((a, b, cmd, e.get('camera', e.get('preset'))))
        if cmd == 57:
            result['shakes'].append((a, b, e['axis'], e['shake']))
        if cmd == 157:
            result['audio'].append((a, e['cue']))
        if cmd == 225:
            result['vibration'].append((a, e['vibration']))
        if cmd == 8:
            result['growth'].append((a, b, e['scale'], e['curve'], e['node']))
        if cmd == 95:
            result['particles'].append((a, b, e['group'], e['assets'][0]))
        if cmd in (121, 122):
            result['ball'].append((a, b, cmd))
        if cmd in (196, 197, 333):
            result['transitions'].append((a, b, cmd, e.get('rgba')))
        if cmd in (19, 20):
            result['motion'].append((a, e['action'], e['value']))
        if cmd in (148, 151) and len(e.get('clips', ())) == 1:
            path, = e['clips']
            clip = scene['tracks'][path]
            play = a
            if 'sync_action' in e:
                play, = [q['start'] for q in events if q['command'] == 238 and
                         q['action'] == e['sync_action']]
            binding = dict(command=a, play=play, clip=path, frames=clip['frames'])
            for key in ('detach', 'lowest'):
                if key in clip:
                    binding[key] = play+clip[key]
            result['motion'].append(binding)
    result['markers'] = _markers(events, result['motion'])
    return result


def timeline(archive=max_scene.OUTPUT, name='eg_ball01', *, side='player', branch=123, view=None,
             audience=False, trainer=None, ball=None):
    """Resolve one complete path. Raw arguments are signed little-endian words."""
    scene = read(archive, name)
    active = _conditions(scene, side, branch, view, audience, trainer, ball)
    events = select(scene, side, branch, view, audience, trainer=trainer, ball=ball)
    return dict(name=name, fps=scene['fps'], end=scene['end'], sha256=scene['sha256'],
                side=side, conditions=active, count=len(events),
                timing=_report(scene, events), events=events)
