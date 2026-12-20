"""Script-level mixer: plays the sound commands of a battle cut-scene script (SESD) the way Battle.cro does
(see PROGRESS.md "the script's sound commands"), on top of render.SeqSound.

Time 0 = script frame 0; the game runs the script and calls the sound library's Update at 30 frames per second.
The sound library itself runs its control step every 160 DSP samples (4.889 ms) - render.STEP_MS.

Modelled:
- 68 Play3DActor(actor g): the actor is finalized first (its old sounds are detached from it and keep playing),
  then the new sound starts with the player override (unless -1); actor volume = vol/127, pitch = P(p).
- 60 PlaySE(slot g): the slot handle is re-attached (old sound detached, keeps playing); volume = vol/127,
  pitch = P(p), tempo ratio = tempo/127.
- 61 fader on the SE slot: from/127 -> to/127, linear per script frame.
- 69 Stop3DActor(g, frames): stops the sound attached to actor g with a linear fade of `frames` game frames.
- Sound players: playable sound count 1 for players 0..5; a new sound whose player priority is >= the lowest
  priority playing on that player shuts it down at once; a lower one is refused. A stopping sound has priority 0.
- 3D: listener / actor distance attenuation pow(decayRatio, (d - maxVolumeDistance)/unitDistance) for the
  sounds whose archive 3D decay ratio is not 1 (with ratio 1 there is none). Max priority reduction 0 (67's
  first value), so 3D does not change priorities. Pan from 3D assumed centre (all positions have x = 0).
"""
import json, math, os, re, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ctrsnd, render

FPS = 30.0
PLAYABLE = {0: 1, 1: 1, 2: 1, 3: 1, 4: 1, 5: 1, 6: 3, 7: 4, 8: 6, 9: 4, 10: 1, 11: 3}

def P(p):
    """pitch parameter -> frequency ratio (Battle.cro, same code in 60, 68, 6f)"""
    return 1.0 + p / 127.0 if p >= 0 else 0.5 + 0.5 * (p + 127) / 127.0

def opt_params(lst, idx):
    a = ctrsnd.archive(); d = a.d
    s = a.sounds[ctrsnd.item_id(lst, idx) & 0xffffff]; e = s['at']; fl = s['flags']
    p = e + 24; vals = {}
    for b in range(32):
        if fl >> b & 1: vals[b] = struct.unpack_from('<I', d, p)[0]; p += 4
    prio = vals.get(2, 64) & 0xff
    dec = (1.0, 1)
    if 8 in vals:
        flags3d, ratio = struct.unpack_from('<If', d, e + vals[8]); curve = d[e + vals[8] + 8]
        dec = (ratio, curve)
    return prio, dec

def parse_script(path):
    ev = []
    for line in open(path):
        m = re.match(r'([0-9a-f]{4}) f\s*(\d+)-\s*(\d+) g\s*(\d+)\s+\*?([0-9a-f]{2})\s*(.*)$', line.rstrip())
        if not m: continue
        off, s, e, g, cmd, rest = m.groups()
        args = rest.split()
        ev.append(dict(off=int(off, 16), start=int(s), end=int(e), group=int(g), cmd=cmd, args=args))
    return ev

def _fmt_params(p):
    """same rendering as the coordinator's tools/show.py"""
    out = []
    for o in range(0, len(p) - 3, 4):
        v = struct.unpack_from('<I', p, o)[0]; f = struct.unpack_from('<f', p, o)[0]; i = struct.unpack_from('<i', p, o)[0]
        if -4096 <= i < 65536: out.append(str(i))
        elif 1e-4 < abs(f) < 1e6: out.append('%gf' % round(f, 4))
        else: out.append('%08x' % v)
    return out

def events_from_sesd(path):
    import sound_commands as sesd
    d = open(path, 'rb').read()
    if d[-4:] == b'\xff\xff\xff\xff': d = d[:-4]
    recs, err = sesd.parse(d, sesd.load_sizes())
    ev = []; o = 0x10
    for s_, e_, g, fl, c, prm in recs:
        ev.append(dict(off=o, start=s_, end=e_, group=g, cmd='%02x' % c, args=_fmt_params(prm)))
        o += 16 + len(prm)
    return ev, struct.unpack_from('<I', d, 12)[0]

def num(x):
    x = x.rstrip('f')
    return float(x) if '.' in x else float(int(x, 0) if x.startswith('0x') else int(x))

def sound_of(word):
    v = int(word, 16); return v >> 16, v & 0xffff

def player_of(word):
    if word == '-1': return None
    v = int(word, 16)
    assert v >> 16 == 8, word
    return 2 + (v & 0xffff)          # sound list 8 entry N = player 0x04000002+N (resolver table, .code)

class Camera:
    """listener position from the 22 commands (camera group); linear move over [start, end] (guess)"""
    def __init__(self, ev):
        groups = {}
        for e in ev:
            if e['cmd'] == '22': groups.setdefault(e['group'], []).append(e)
        g = sorted(groups, key=lambda k: (-len(groups[k]), k))[0] if groups else None
        self.keys = []
        for e in (groups.get(g, []) if g is not None else []):
            a = [num(x) for x in e['args']]
            self.keys.append((e['start'], e['end'], np.array(a[2:5]), np.array(a[5:8])))
    def at(self, f):
        if not self.keys: return np.array([0, 50, 400.0]), np.array([0, 50, 0.0])
        pos, tgt = self.keys[0][2], self.keys[0][3]
        for s, e, p, t in self.keys:
            if f < s: break
            if f >= e or e == s: pos, tgt = p, t
            else:
                k = (f - s) / float(e - s); pos = pos + (p - pos) * k; tgt = tgt + (t - tgt) * k
                break
        return pos, tgt

class Mixer:
    def __init__(self, script_path, total_frames=None):
        if script_path.endswith('.bin'):
            self.ev, tot = events_from_sesd(script_path)
            self.total = total_frames or tot
        else:
            self.ev = parse_script(script_path)
            self.total = total_frames or max(e['end'] for e in self.ev)
        self.cam = Camera(self.ev)
        self.listener = (200.0, 200.0, 300.0)
        for e in self.ev:
            if e['cmd'] == '67':
                a = [num(x) for x in e['args']]; self.listener = (a[3], a[4], a[5])
        self.slots = {}; self.actors = {}; self.actor_vol = {}; self.actor_pitch = {}; self.actor_pos = {}
        self.players = {}
        self.sounds = []     # every started sound (with log)
        self.events = []     # timeline records
        self.faders = []     # (slot, from, to, start, end)
        self.cry = []
    # ---- players
    def _alloc(self, snd, frame):
        pl = snd.player_no; cnt = PLAYABLE.get(pl, 1)
        alive = [x for x in self.players.get(pl, []) if not x.dead]
        while len(alive) >= cnt:
            low = min(alive, key=lambda x: (x.cur_prio(), x.order))
            if snd.prio < low.cur_prio():
                return dict(result='refused (low priority)', by=low.name)
            low.stop_now(); low.info_log['cut_by'] = dict(frame=frame, sound=snd.name, player=pl)
            alive.remove(low)
        alive.append(snd); self.players[pl] = alive
        return dict(result='started')
    def _new(self, lst, idx, frame, player, kind, g, **kw):
        s = render.SeqSound(lst, idx, **kw)
        prio, dec = opt_params(lst, idx)
        s.prio = prio; s.decay = dec; s.order = len(self.sounds)
        s.player_no = player if player is not None else (s.info['player'] & 0xffff)
        s.cur_prio = (lambda s=s: 0 if s.stop_from is not None else s.prio)
        s.stem_L = []; s.stem_R = []; s.t0 = None
        s.info_log = dict(sound='%d-%x' % (lst, idx), label=sorted(s.seq.labels, key=lambda k: s.seq.labels[k])[0],
                     frame=frame, kind=kind, group=g, player='0x%08x' % (0x04000000 + s.player_no),
                     player_override=player is not None, priority=prio, decay_ratio=round(dec[0], 3))
        res = self._alloc(s, frame)
        s.info_log.update(res)
        if res['result'] != 'started': return None
        self.sounds.append(s)
        return s
    # ---- one script frame of commands
    def run_frame(self, f):
        for e in self.ev:
            if e['start'] != f: continue
            c = e['cmd']; a = e['args']; g = e['group']
            if c == '68':
                lst, idx = sound_of(a[0]); pl = player_of(a[1])
                vol, pan, pit = int(a[2]), int(a[3]), int(a[4])
                old = self.actors.pop(g, None)
                s = self._new(lst, idx, f, pl, '68 Play3DActor', g, pitch_ratio=P(pit), pan=pan / 127.0)
                rec = dict(frame=f, cmd='68', what='Play3DActor', actor=g, sound='%d-%x' % (lst, idx),
                           player=a[1], volume=vol, volume_scale=round(vol / 127.0, 4), pan=pan, pitch=pit,
                           pitch_ratio=round(P(pit), 4), script_offset='0x%04x' % e['off'])
                if s is not None:
                    s.actor_volume = vol / 127.0; self.actors[g] = s; s.actor = g
                    rec['result'] = 'started on player %s' % s.info_log['player']
                else:
                    rec['result'] = 'refused'
                if old is not None and not old.dead: old.info_log.setdefault('detached_from_actor', f)
                self.events.append(rec)
            elif c == '60':
                lst, idx = sound_of(a[0]); pl = player_of(a[1])
                vol, pan, pos, pit, tempo = int(a[2]), int(a[3]), int(a[4]), int(a[5]), int(a[6])
                old = self.slots.pop(g, None)
                s = self._new(lst, idx, f, pl, '60 PlaySE', g, pitch_ratio=P(pit), pan=pan / 127.0,
                              tempo_ratio=tempo / 127.0, volume=vol / 127.0)
                rec = dict(frame=f, cmd='60', what='PlaySE', slot=g, sound='%d-%x' % (lst, idx), player=a[1],
                           volume=vol, volume_scale=round(vol / 127.0, 4), pan=pan, pos=pos, pitch=pit,
                           pitch_ratio=round(P(pit), 4), tempo=tempo, tempo_ratio=round(tempo / 127.0, 4),
                           script_offset='0x%04x' % e['off'])
                if s is not None:
                    self.slots[g] = s; rec['result'] = 'started on player %s' % s.info_log['player']
                else: rec['result'] = 'refused'
                if old is not None and not old.dead: old.info_log.setdefault('detached_from_slot', f)
                self.events.append(rec)
            elif c == '61':
                fr, to = int(a[0]), int(a[1])
                self.faders.append([g, fr, to, e['start'], e['end']])
                self.events.append(dict(frame=f, cmd='61', what='SE slot volume fade', slot=g, end_frame=e['end'],
                                        frm=fr, to=to, scale_from=round(fr / 127.0, 4), scale_to=round(to / 127.0, 4),
                                        target=getattr(self.slots.get(g), 'name', None),
                                        script_offset='0x%04x' % e['off']))
            elif c == '69':
                n = int(a[0]); s = self.actors.get(g)
                rec = dict(frame=f, cmd='69', what='Stop3DActor', actor=g, fade_frames=n,
                           script_offset='0x%04x' % e['off'])
                if s is not None and not s.dead:
                    s.stop(n); s.info_log['stopped'] = dict(frame=f, fade_frames=n); rec['target'] = s.name
                    rec['result'] = 'fading out over %d frames' % s.stop_frames
                else:
                    rec['target'] = getattr(s, 'name', None); rec['result'] = 'nothing playing on the actor'
                self.events.append(rec)
            elif c == '6f':
                vol, pit = int(a[1]), int(a[2])
                self.cry.append(dict(frame=f, volume=vol, volume_scale=round(vol / 127.0, 4), pitch=pit,
                                     pitch_ratio=round(P(pit), 4), script_offset='0x%04x' % e['off']))
                self.events.append(dict(frame=f, cmd='6f', what='cry (not in the mix)', volume=vol, pitch=pit,
                                        script_offset='0x%04x' % e['off']))
            elif c == '6b':
                v = [num(x) for x in a]; self.actor_pos[g] = np.array(v[2:5])
            elif c == '6e':
                self.actor_pos[g] = None     # attached to a model node: position unknown, camera target used
    def game_update(self, f):
        # script fader tasks (61): ChangeSEVolume each frame
        for fd in self.faders:
            g, fr, to, s0, s1 = fd
            if f < s0 or f > s1: continue
            s = self.slots.get(g)
            if s is None: continue
            k = 1.0 if s1 == s0 else (f - s0) / float(s1 - s0)
            s.handle_volume = (fr + (to - fr) * k) / 127.0
        # 3D attenuation
        pos, tgt = self.cam.at(f)
        imax, vmax, unit = self.listener
        for g, s in self.actors.items():
            if s.dead or s.decay[0] == 1.0: continue
            p = self.actor_pos.get(g); p = tgt if p is None else p
            d = float(np.linalg.norm(pos - p))
            s.atten = s.decay[0] ** ((d - vmax) / unit) if d > vmax else 1.0
            s.info_log.setdefault('atten', []).append((f, round(s.atten, 3), round(d, 1)))
        for s in self.sounds:
            if not s.dead: s.game_frame()
    def render(self, tail_s=12.0):
        out_L = []; out_R = []
        t = 0; acc = 0.0; frame = -1
        nmax = int((self.total / FPS + tail_s) * render.OUT_RATE)
        while True:
            # game frames whose time has come
            while (frame + 1) / FPS * render.OUT_RATE <= t:
                frame += 1        # the game keeps calling the sound library's Update after the script ends
                if frame <= self.total: self.run_frame(frame)
                self.game_update(frame)
            acc += render.STEP_MS * render.OUT_RATE / 1000.0
            n = int(acc); acc -= n
            L = np.zeros(n); R = np.zeros(n)
            for s in self.sounds:
                if s.t0 is None: s.t0 = t
                if s.dead: continue
                l, r = s.render_step(n)
                s.stem_L.append((t, l)); s.stem_R.append((t, r))
                L += l; R += r
                if s.dead and 'end_sample' not in s.info_log: s.info_log['end_sample'] = t + n
            out_L.append(L); out_R.append(R); t += n
            if frame >= self.total and all(s.dead for s in self.sounds): break
            if t > nmax: break
        L = np.concatenate(out_L); R = np.concatenate(out_R)
        return L, R

    def stem(self, s, n):
        L = np.zeros(n); R = np.zeros(n)
        for (t, l), (_, r) in zip(s.stem_L, s.stem_R):
            L[t:t + len(l)] += l[:max(0, n - t)]; R[t:t + len(r)] += r[:max(0, n - t)]
        return L, R
