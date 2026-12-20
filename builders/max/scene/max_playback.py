"""Build the native XD camera timeline from Sword tracks."""
import math, struct
from . import max_camera, max_timeline

HEADER = struct.Struct('<4s7I')
FRAME = struct.Struct('<24f')
DURATION = 1248
LANDING_VIEW = 227  # Moving close-up after the low-angle landing shot.


def _ramp(a, b, tick, curve=0):
    u = 1. if tick >= b else (tick-a)/(b-a)
    if curve==9:
        return 1. - (1.-u)**3
    if curve==8:
        return u**3
    return u


def _growth(keys, tick):
    scale = 0.
    for first, last, target, curve, _node in keys:
        if first>tick:
            break
        scale += (target[0]-scale)*_ramp(first, last, tick, curve)
    return scale


def _tints(keys, tick):
    back = [0.]*4
    fade = [0.]*4
    for first, last, command, rgba in keys:
        if first>tick:
            continue
        u = _ramp(first, last, tick)
        if command==333:
            back = [v+(dest-v)*u for v,dest in zip(back,rgba)]
        else:
            if command==197:
                fade[:3] = [v/255. for v in rgba[:3]]
            fade[3] += ((rgba[3]/255. if command==197 else 0.)-fade[3])*u
    return back+fade


def cameras(archive):
    """Keep both perspectives. Ground, trainer and actor attachment offsets are in cm."""
    data = bytearray()
    for side in ('player','rival'):
        source = max_timeline.timeline(archive=archive, side=side, branch=123, view=LANDING_VIEW, audience=True)
        timing = source['timing']
        rows = max_camera.sample(archive,side=side,branch=123,view=LANDING_VIEW,
                                 anchors={7:(0.,1500.,0.),31:(0.,1500.,0.)})
        lift = [(e['start'],e['end'],e['position'][1:2],e['curve'],0)
                for e in source['events']
                if e['command']==2 and e['group']==2 and e['actor']==0]
        if len(rows)!=DURATION or source['end']!=DURATION:
            raise ValueError('Unexpected Sword Max cut length')
        if not data:
            data.extend(HEADER.pack(b'SMAX',1,len(rows),2,
                                    timing['actors']['40'][0][0],timing['actors']['14'][0][0],
                                    timing['actors']['183'][0][0],timing['actors']['16'][-1][0]))
        for tick, row in enumerate(rows):
            view=[v for line in row['view'] for v in line]
            # SESD specifies the axis, initial and final amplitude, and frequency.
            for start, end, axis, (a,b,speed) in timing['shakes']:
                if start<=tick<=end:
                    # Closeups in a 4:3 XD arena need less shake at this distance.
                    amount = (a+(b-a)*_ramp(start,end,tick))*(.09 if tick<450 else 1.)
                    view[4*axis+3] += amount*math.sin(math.pi*(tick-start)/max(speed,1.))
            values = [*view,row['fov'],_growth(timing['growth'],tick),
                      *_tints(timing['transitions'],tick),float(row['space']=='trainer'),
                      _growth(lift,tick)]
            if not all(map(math.isfinite,values)) or not 1.<values[12]<150:
                raise ValueError(f'Invalid Sword camera at {tick}')
            data.extend(FRAME.pack(*values))
    return bytes(data)
