"""Sword's Wwise banks (v128) -> what an event plays.

Reads wwiser's XML dumps (one file per bank) so that
every HIRC field is parsed by wwiser (an open-source Wwise bank reader), and walks:
  event (FNV-1 of the lower-case name) -> actions (Play/Stop/... with delay, fade) -> node (sound / random-sequence /
  switch / layer container) -> sounds -> media (embedded DIDX/DATA or Stream.pck)
collecting the properties that change the sound on the way up the actor-mixer and bus tree (Volume, BusVolume,
MakeUpGain, Pitch, LPF, HPF; ranged modifiers are recorded, not applied).
"""
import os, struct, sys, subprocess, xml.etree.ElementTree as ET

import re
BANKDIR=WORK=XMLDIR=VGM=WWISER=None


def fnv1(s):
    h = 0x811C9DC5
    for c in s.lower().encode():
        h = (h * 0x01000193) & 0xFFFFFFFF
        h ^= c
    return h


def _v(f):
    v = f.attrib.get('value')
    try:
        return int(v)
    except (TypeError, ValueError):
        try:
            return float(v)
        except (TypeError, ValueError):
            return v


def _props(node):
    """(plain props {name: value}, ranged props {name: (min, max)}) of the first two AkPropBundles under node"""
    plain, ranged = {}, {}
    for ob in node.iter('object'):
        nm = ob.attrib.get('name', '')
        if nm.startswith('AkPropBundle<AkPropValue'):
            for p in ob.iter('object'):
                if p.attrib.get('name') == 'AkPropBundle':
                    fs = {f.attrib['name']: f for f in p.findall('field')}
                    key = fs['pID'].attrib['valuefmt'].split('[')[-1].rstrip(']')
                    plain[key] = _v(fs['pValue'])
            break
    for ob in node.iter('object'):
        nm = ob.attrib.get('name', '')
        if nm.startswith('AkPropBundle<RANGED'):
            for p in ob.iter('object'):
                if p.attrib.get('name') == 'AkPropBundle':
                    fs = {f.attrib['name']: f for f in p.iter('field')}
                    key = fs['pID'].attrib['valuefmt'].split('[')[-1].rstrip(']')
                    ranged[key] = (_v(fs.get('min')) if 'min' in fs else None, _v(fs.get('max')) if 'max' in fs else None)
            break
    return plain, ranged


def _first(node, name):
    for f in node.iter('field'):
        if f.attrib.get('name') == name:
            return _v(f)
    return None


def _all(node, name):
    return [_v(f) for f in node.iter('field') if f.attrib.get('name') == name]


def ensure_xml(bank):
    if not re.fullmatch(r'[A-Za-z0-9_.-]+',bank): raise ValueError('Invalid bank name')
    path = os.path.join(XMLDIR, bank + '.xml')
    if not os.path.exists(path):
        os.makedirs(XMLDIR, exist_ok=True)
        subprocess.run(['nice', '-n', '10', sys.executable, '-I', '-B', '-c',
                        'import sys; sys.path.insert(0,sys.argv.pop(1)); from wwiser import wcli; wcli.Cli().start()',
                        WWISER, '-d', 'xml', '-dn', os.path.join(XMLDIR, bank),
                        os.path.join(BANKDIR, bank + '.bnk')], stdout=subprocess.DEVNULL,check=True)
    return path


def load(bank, objs=None):
    """add every HIRC object of a bank to objs {id: dict}"""
    objs = {} if objs is None else objs
    root = ET.parse(ensure_xml(bank)).getroot()
    hirc = [o for o in root.iter('object') if o.attrib.get('name') == 'HircChunk']
    if not hirc:
        return objs
    for o in hirc[0].find('list'):
        kind = o.attrib['name']
        oid = _first(o, 'ulID')
        d = {'kind': kind, 'id': oid, 'bank': bank}
        plain, ranged = _props(o)
        d['props'], d['ranged'] = plain, ranged
        if kind == 'CAkEvent':
            d['actions'] = _all(o, 'ulActionID')
        elif kind.startswith('CAkAction'):
            d['type'] = [f.attrib['valuefmt'] for f in o.iter('field') if f.attrib['name'] == 'ulActionType'][0]
            d['target'] = _first(o, 'idExt')
            d['is_bus'] = _first(o, 'bIsBus')
            d['fade_curve'] = _first(o, 'eFadeCurve')
        else:
            d['parent'] = _first(o, 'DirectParentID')
            d['bus'] = _first(o, 'OverrideBusId')
            d['children'] = _all(o, 'ulChildID')
            d['is3d'] = _first(o, 'cbIs3DPositioningAvailable')
            d['aux'] = [a for a in _all(o, 'auxID') if a]
            d['rtpc'] = [(f.attrib.get('valuefmt'),) for f in o.iter('field') if f.attrib['name'] == 'ParamID']
            d['states'] = _first(o, 'ulNumStateGroups')
            d['fx'] = _first(o, 'uNumFx')
            if kind == 'CAkSound':
                d['source'] = _first(o, 'sourceID')
                d['stream'] = [f.attrib['valuefmt'] for f in o.iter('field') if f.attrib['name'] == 'StreamType'][0]
                d['plugin'] = [f.attrib['valuefmt'] for f in o.iter('field') if f.attrib['name'] == 'ulPluginID'][0]
                d['media_size'] = _first(o, 'uInMemoryMediaSize')
            if kind == 'CAkRanSeqCntr':
                d['mode'] = [f.attrib.get('valuefmt') for f in o.iter('field') if f.attrib['name'] in ('eMode', 'eRandomMode')]
                d['playlist'] = list(zip(_all(o, 'ulPlayID'), _all(o, 'weight')))
                d['loop'] = _first(o, 'sLoopCount')
            if kind == 'CAkSwitchCntr':
                d['default'] = _first(o, 'ulDefaultSwitch')
            if kind.endswith('Bus'):
                d['parent'] = d['bus']
        objs[oid] = d
    return objs


def media(bank):
    """{wem id: bytes} embedded in a bank"""
    d = open(os.path.join(BANKDIR, bank + '.bnk'), 'rb').read()
    p, sec = 0, {}
    while p + 8 <= len(d):
        t, n = d[p:p + 4], struct.unpack_from('<I', d, p + 4)[0]
        sec[t] = (p + 8, n)
        p += 8 + n
    out = {}
    if b'DIDX' in sec:
        s, n = sec[b'DIDX']
        ds = sec[b'DATA'][0]
        for k in range(n // 12):
            wid, off, size = struct.unpack_from('<III', d, s + 12 * k)
            out[wid] = d[ds + off:ds + off + size]
    return out


SOUND_PROPS = ('Volume', 'MakeUpGain', 'Pitch', 'LPF', 'HPF', 'BusVolume', 'OutputBusVolume')


def chain(objs, nid):
    """the node and its ancestors (actor-mixers / containers), then its output bus and that bus's parents"""
    out, seen, n = [], set(), objs.get(nid)
    bus = None
    while n is not None and n['id'] not in seen:
        seen.add(n['id'])
        out.append(n)
        if bus is None and n.get('bus'):
            bus = n['bus']
        n = objs.get(n.get('parent')) if n.get('parent') else None
    buses = []
    b = objs.get(bus) if bus else None
    while b is not None and b['id'] not in seen:
        seen.add(b['id'])
        buses.append(b)
        b = objs.get(b.get('parent')) if b.get('parent') else None
    return out, buses, bus


def voices(objs, nid, depth=0):
    """the sounds a node plays (containers expanded: random -> every child listed with its weight, sequence -> first,
    layer -> all, switch -> default)"""
    n = objs.get(nid)
    if n is None or depth > 8:
        return [{'missing': nid}]
    k = n['kind']
    if k == 'CAkSound':
        return [{'sound': nid}]
    if k == 'CAkLayerCntr':
        return [v for c in n['children'] for v in voices(objs, c, depth + 1)]
    if k == 'CAkRanSeqCntr':
        out = []
        for c in n['children']:
            for v in voices(objs, c, depth + 1):
                v = dict(v)
                v.setdefault('random_of', []).append((nid, len(n['children'])))
                out.append(v)
        return out
    if k == 'CAkSwitchCntr':
        return [{'switch': nid}]
    return [{'unhandled': k, 'id': nid}]


def describe_sound(objs, sid):
    nodes, buses, bus = chain(objs, sid)
    total = {}
    ranged = {}
    for n in nodes + buses:
        for key, val in n['props'].items():
            if key in SOUND_PROPS and isinstance(val, (int, float)):
                total[key] = total.get(key, 0.0) + val
        for key, val in n['ranged'].items():
            ranged.setdefault(key, []).append((n['id'], val))
    s = objs[sid]
    return {'sound': sid, 'source': s['source'], 'stream': s['stream'], 'plugin': s['plugin'],
            'props': total, 'ranged': ranged, 'bus': bus, 'bus_chain': [b['id'] for b in buses],
            'is3d': any(n.get('is3d') for n in nodes), 'aux': sorted({a for n in nodes for a in n.get('aux', [])}),
            'rtpc': [r for n in nodes + buses for r in n.get('rtpc', [])],
            'chain': [(n['kind'], n['id'], n['props']) for n in nodes]}


def event(objs, name):
    ev = objs.get(fnv1(name))
    if not ev or ev['kind'] != 'CAkEvent':
        return None
    acts = []
    for a in ev['actions']:
        act = objs.get(a)
        if act is None:
            acts.append({'missing_action': a})
            continue
        e = {'type': act['type'], 'target': act['target'], 'props': act['props'], 'ranged': act['ranged'],
             'fade_curve': act['fade_curve']}
        if 'Play' in act['type']:
            e['voices'] = []
            for v in voices(objs, act['target']):
                if 'sound' in v:
                    dv = describe_sound(objs, v['sound'])
                    dv['random_of'] = v.get('random_of')
                    e['voices'].append(dv)
                else:
                    e['voices'].append(v)
        acts.append(e)
    return {'event': name, 'id': fnv1(name), 'actions': acts}


_PCK = {}


def stream_media(wem_id):
    """a streamed wem from Stream.pck (AKPK: header, language/bank/stream tables; entries id, block, size, offset/block, lang)"""
    path = os.path.join(BANKDIR, 'Stream.pck')
    if not _PCK:
        f = open(path, 'rb')
        h = f.read(28)
        hsize, ver, langs, banks, stms = struct.unpack_from('<IIIII', h, 4)
        ext = struct.unpack_from('<I', h, 24)[0] if hsize > 20 + langs + banks + stms else 0
        f.seek(28 if ext else 24)
        body = f.read(langs + banks + stms + ext)
        for off, size in ((langs, banks), (langs + banks, stms)):
            if size < 4:
                continue
            n = struct.unpack_from('<I', body, off)[0]
            for k in range(n):
                fid, block, sz, offb, lang = struct.unpack_from('<IIIII', body, off + 4 + 20 * k)
                _PCK[fid] = (offb * block, sz)
    e = _PCK.get(wem_id)
    if e is None:
        return None
    with open(path, 'rb') as f:
        f.seek(e[0])
        return f.read(e[1])


def decode(bank, wem_id, stream_pck=None):
    """wem -> wav (cached in work/wem/), via vgmstream"""
    out = os.path.join(WORK, 'wem', '%s_%d.wav' % (bank, wem_id))
    if os.path.exists(out):
        return out
    os.makedirs(os.path.dirname(out), exist_ok=True)
    data = media(bank).get(wem_id)
    if data is None:
        data = stream_media(wem_id)
    if data is None:
        return None
    tmp = os.path.join(WORK, 'wem', '_tmp_%d.wem' % wem_id)
    open(tmp, 'wb').write(data)
    try:
        subprocess.run(['nice', '-n', '10', VGM, '-o', out, tmp], stdout=subprocess.DEVNULL,check=True)
    finally:
        os.remove(tmp)
    return out if os.path.exists(out) else None
