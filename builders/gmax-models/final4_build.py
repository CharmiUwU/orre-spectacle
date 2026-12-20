import os
def sword_idle_hidden(pak, model_id):
    """the names a Sword model's battle idle holds hidden throughout (its visibility tracks, every key false)"""
    import sword
    from fb import T
    for n in sword.BATTLE['idle'] + sword.BATTLE['land']:
        d = pak.read('bin/pokemon/%s/anm/%s_%s.gfbanm' % (model_id, model_id, n))
        if not d:
            continue
        r = T.root(d)
        out = set()
        if r.has(3):
            for t in r.table(3).vtables(0):
                kind = t.sc(1, 'B'); v = t.table(2) if t.has(2) else None
                if v is None:
                    continue
                vals = [v.sc(0, 'B')] if kind == 1 else v.vsc(0, 'B') if kind == 2 else v.vsc(1, 'B')
                if vals and not any(vals):
                    out.add(t.str(0))
        return out
    return set()


def _sword_hidden():
    import sword, gfpak
    if getattr(sword, '_final4_hidden', False):
        return
    sword._final4_hidden = True
    orig = sword.load
    def load(pak_path, model_id, max_texture=256, shiny=False):
        model = orig(pak_path, model_id, max_texture, shiny)
        if os.environ.get('SWORD_SHOW_HIDDEN') != '1':
            hidden = sword_idle_hidden(gfpak.GFPak(pak_path), model_id)
            bones = model['skeleton']
            keep = [m for m in model['meshes'] if bones[m['bone']]['name'] not in hidden]
            if keep and len(keep) != len(model['meshes']):
                model['hidden_shapes'] = sorted(hidden)
                model['meshes'] = keep
        return model
    sword.load = load


