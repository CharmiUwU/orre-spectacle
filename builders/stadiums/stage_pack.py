"""stage_pack.py SPEC.json OUT.bin: the file of added battle stages the port's host/xd/stages.c reads (XD_STAGES=OUT.bin).

SPEC.json: {"stages": [{"name": "...", "template_row": N, "terrain": N or null, "rdat": "path",
                        "rel": "path of the template battlefield's module or null", "template_rdat_id": "0x1a320200",
                        "shadow_light": light index or null, "receive": [model indices]}]}
Stage K's entries get ids of their own: the model archive (0x7100 + K) << 16 | 0x0200, the module (0x7000 + K) << 16 |
0x1C00. The module is the template's with its graphics info (FloorGfxInfo, in its data section: {sun, shadow light,
8 shadow receivers, 3 secondary renders, 3 fog models}) rewritten for the stage: the shadow light and the models that
receive shadows by the stage's own resource ids (model archive id's high half | 0x1600 | light, | 0x1000 | model)."""
import json, struct, sys

def pad32(b):
    return b + b'\0' * (-len(b) % 32)

def patch_rel(rel, template_id, new_id, shadow_light, receive):
    rel = bytearray(rel)
    nsec, soff = struct.unpack_from('>II', rel, 0xC)
    hi = template_id & 0x7FFF0000
    info = None
    for i in range(nsec):
        off, size = struct.unpack_from('>II', rel, soff + i * 8)
        if not off or off & 1 or size < 0x48:
            continue
        for o in range(off, off + size - 0x44, 4):
            light, recv = struct.unpack_from('>II', rel, o + 4)
            if (light & 0x7FFFFF00) == (hi | 0x1600) and (recv & 0x7FFFFF00) == (hi | 0x1000):
                info = o
                break
    if info is None:
        raise SystemExit('the template module has no graphics info for its model archive %#x' % template_id)
    old = struct.unpack_from('>16I', rel, info)
    nh = new_id & 0x7FFF0000
    new = [old[0], (nh | 0x1600 | shadow_light) if shadow_light is not None else 0]
    new += [(nh | 0x1000 | m) for m in receive[:8]] + [0] * (8 - len(receive[:8]))
    new += [0] * 6
    struct.pack_into('>16I', rel, info, *new)
    return bytes(rel), {'info_at': info, 'template_info': ['%08x' % w for w in old], 'stage_info': ['%08x' % w for w in new]}

def build(spec, out):
    blob = bytearray(b'XDSTAGE1' + struct.pack('>I', len(spec['stages'])))
    report = []
    for k, s in enumerate(spec['stages']):
        rdat = open(s['rdat'], 'rb').read()
        rdat_id, rel_id = (0x7100 + k) << 16 | 0x0200, (0x7000 + k) << 16 | 0x1C00
        rel, note = b'', None
        if s.get('rel'):
            rel, note = patch_rel(open(s['rel'], 'rb').read(), int(str(s['template_rdat_id']), 0), rdat_id, s.get('shadow_light'), s.get('receive') or [])
        name = s['name'].encode('ascii')[:47]
        terrain = 0xFFFFFFFF if s.get('terrain') is None else int(s['terrain'])
        head = name + b'\0' * (48 - len(name)) + struct.pack('>6I', int(s['template_row']), terrain, len(rdat), len(rel), rdat_id, rel_id if rel else 0)
        blob += head + b'\0' * (0x60 - len(head)) + pad32(rdat) + pad32(rel)
        report.append({'stage': k, 'name': s['name'], 'template_row': s['template_row'], 'rdat_bytes': len(rdat), 'rel_bytes': len(rel), 'rdat_id': '%08x' % rdat_id, 'module': note})
    open(out, 'wb').write(blob)
    return report

