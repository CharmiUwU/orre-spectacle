"""Reference player + preview renderer for Sword's Dynamax particle effects (MPTC v2 records, see SPEC.md).

  play.py alone PACK [PACK...]        each pack alone on black      -> work/look/alone-<pack>.png
  play.py key KEY                     a script (EFFECTS.json key)   -> work/look/key-<key>.png
  options: --every N (frame step of the sheet, default 6), --size WxH (default 960x720), --frames A:B,
           --space linear|display (display = what the GX player does with the baked values)

The simulation works on the flat records of tools/rec.py, i.e. only on what the baked file stores. Time unit: one
Sword frame (1/60 s). Everything marked GUESS here is listed in SPEC.md section 3.
"""
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ['ORRE_FX']
sys.path.insert(0, HERE)
import rec      # noqa: E402
import vfxb     # noqa: E402
import prims    # noqa: E402
import textures  # noqa: E402

NONE64 = 2 ** 64 - 1
TAU = 2 * math.pi


# ----------------------------------------------------------------------------------------------- pack loading
class Pack:
    """records (flat, children after their parents), meshes {index: mesh}, textures {index: float RGBA linear}"""

    def __init__(self, name):
        self.name = name
        d = open(os.path.join(ROOT, 'work', 'vfxb', name + '.vfxb'), 'rb').read()
        v = vfxb.load(d)
        meshes_by_id = prims.load_all(d)
        self.meshes, self.textures, self.tex_meta = [], [], []
        mesh_ix, tex_ix = {}, {}
        self.records = []
        self.missing = []

        def mesh_index(pid):
            if pid == NONE64:
                return -1
            if pid not in mesh_ix:
                m = meshes_by_id.get(pid)
                if m is None:
                    self.missing.append('mesh %x' % pid)
                    return -1
                mesh_ix[pid] = len(self.meshes)
                self.meshes.append(m)
            return mesh_ix[pid]

        def tex_index(tid):
            if tid == NONE64:
                return -1
            if tid not in tex_ix:
                t = textures.get(tid, name)
                if t is None:
                    self.missing.append('texture %08x' % tid)
                    tex_ix[tid] = -2
                else:
                    tex_ix[tid] = len(self.textures)
                    self.textures.append(t)
            return tex_ix[tid]

        def add(e, parent):
            i = len(self.records)
            self.records.append(None)
            texs = [tex_index(s['texture_id']) for s in e['samplers']]
            r = rec.build(e, parent, mesh_index(e['particle']['primitive_id']), [max(-1, t) if t != -2 else -2
                                                                                  for t in texs])
            # (MOVES, 2026-12-16: an opaque mesh whose slot 0 is a normal map ('_n': Sword's custom rock shader lights
            #  with it) drew as a pale see-through shard (Stone Edge's pillars, early-e f49-f62). Slot 0 then gives
            #  colour one and alpha one: the mesh shows its own colour (C0/C1) shaded by the other slots, solid.
            #  MOVES_NORMAL_AS_COLOUR=1 keeps the normal map as colour.)
            #  Only rocks (emitter name with 'rock' or 'pillar'): other normal-mapped meshes (waves, cores) are left.
            if (r['mesh'] >= 0 and r['blend'] == 0 and e['samplers'] and os.environ.get('MOVES_NORMAL_AS_COLOUR') != '1'
                    and ('rock' in e['name'].lower() or 'pillar' in e['name'].lower())
                    and str(v['textures'].get(e['samplers'][0]['texture_id'], '')).endswith('_n')):
                r['tex_cin'] = [1] + list(r['tex_cin'][1:])
                r['tex_ain'] = [2] + list(r['tex_ain'][1:])
            self.records[i] = r
            kids = [add(c, i) for c in e['children']]
            r['first_child'] = kids[0] if kids else -1
            r['child_count'] = len(kids)
            return i

        for st in v['sets']:
            for e in st['emitters']:
                add(e, -1)
        self.top = [i for i, r in enumerate(self.records) if r['parent'] == -1]


# ----------------------------------------------------------------------------------------------- maths helpers
def tex_linear(t):
    if '_lin' not in t:
        a = t['rgba'].astype(np.float32) / 255.0
        if t['srgb']:
            rgb = a[..., :3]
            a[..., :3] = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
        t['_lin'] = a
    return t['_lin']
