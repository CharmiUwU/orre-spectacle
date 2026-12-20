"""Variant materials and texture path normalization."""
import os,sys
def _normalised_paths():
    """A form that shares its base form's textures names them '../pm1120_11_00/pm1120_11_00_body_a_alb.bntx' (Ogerpon's
    masks, Cramorant's two, Morpeko-Hangry, Minior's cores): the archive's names are hashes of the plain path, so the
    converter found none and made the look untextured (0 textures). Read every path normalised; other paths are unchanged."""
    import posixpath, trpfs
    if getattr(trpfs.FS, '_final3_norm', False): return
    read, has = trpfs.FS.read, trpfs.FS.has
    trpfs.FS.read = lambda self, path: read(self, posixpath.normpath(path) if '..' in path else path)
    trpfs.FS.has = lambda self, path: has(self, posixpath.normpath(path) if '..' in path else path)
    trpfs.FS._final3_norm = True


FORM_COLOURS = {'pm1120_12_00': 1, 'pm1120_13_00': 2, 'pm1120_14_00': 3}   # Ogerpon's Wellspring, Hearthflame, Cornerstone masks


def colour_variants(data, entry='normal'):
    """A TRMMT's "color" property, every track of it: {material: {param: {variant: (r, g, b, a)}}}. Read by its tables
    (trinity.read_colour_variants reads one track by pattern, which is all Squawkabilly has): the file's entries
    ('normal', 'rare') each hold properties; the one named "color" carries an embedded animation whose time is the
    variant number: mesh tracks -> material tracks -> parameter tracks -> four channels of (time, value) keys.
    Ogerpon's cloak, club and vines are green in every mask's own material file; the game recolours them with variant
    1 (Wellspring, blue), 2 (Hearthflame, red) or 3 (Cornerstone, grey), as its own pictures of the masks show."""
    from fb import T
    out = {}
    for e in T.root(data).vtables(2):
        if e.str(0) != entry: continue
        for prop in e.vtables(3):
            if prop.str(0) != 'color' or not prop.has(4): continue
            blob = bytes(prop.table(4).vbytes(0))
            for mesh in T.root(blob).vtables(1):
                x = mesh.table(4)
                if x is None or not x.has(2): continue
                for mat in x.vtables(2):
                    for par in (mat.vtables(2) if mat.has(2) else []):
                        c = par.table(1)
                        chans = []
                        for q in range(4):
                            ch = c.table(q) if c is not None and c.has(q) else None
                            chans.append(sorted((k.sc(0, 'f', 0.0), k.sc(1, 'f', 0.0)) for k in ch.vtables(0)) if ch is not None and ch.has(0) else [])
                        top = int(max([k for ch in chans for k, _ in ch] or [0]))
                        def at(ch, v):
                            if not ch: return 1.0
                            lo = [kv for kv in ch if kv[0] <= v]; hi = [kv for kv in ch if kv[0] >= v]
                            if not lo: return hi[0][1]
                            if not hi: return lo[-1][1]
                            (k0, v0), (k1, v1) = lo[-1], hi[0]
                            return v0 if k1 == k0 else v0 + (v1 - v0) * (v - k0) / (k1 - k0)
                        out.setdefault(mat.str(0), {})[par.str(0)] = {v: tuple(at(ch, v) for ch in chans) for v in range(top + 1)}
    return out


def _form_colours():
    import trinity
    if getattr(trinity, '_final3_colours', False): return
    load = trinity.load
    def load_with_colours(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, vec4_override=None, colour_variant=None):
        v = FORM_COLOURS.get(model_id)
        if v is not None and not vec4_override:
            d = fs.read(folder + (layout['mdl'] if layout else '') + model_id + '.trmmt')
            cv = colour_variants(d) if d else {}
            vec4_override = {m: {p: by[v] for p, by in ps.items() if v in by} for m, ps in cv.items()}
        return load(fs, folder, model_id, max_texture, motion_names, layout, vec4_override, colour_variant)
    trinity.load = load_with_colours
    trinity._final3_colours = True


