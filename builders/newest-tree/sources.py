"""A look's files in the player's games, and its colours where several looks share one model."""
import os

_open = {}


def archive(model_id, folders):
    """a Sword model's archive: the update's where it has one (it holds the Pokemon of the two expansions), else the game's.
    folders: {game: its folder}"""
    for game in ('sword', 'sword-base'):
        path = os.path.join(folders[game], 'bin/archive/pokemon', model_id + '.gfpak')
        if os.path.exists(path):
            return path
    raise ValueError('Sword has no ' + model_id)


def files(game, model_id):
    """the file system of one of the newer games: Legends: Arceus keeps each model in an archive of its own"""
    import run_trinity
    if game == 'arceus':
        return run_trinity.fs_for(game, model_id)
    if game not in _open:
        _open[game] = run_trinity.fs_for(game)
    return _open[game]


def install(look):
    """look: the row being converted. A form that is a colour variant of a shared model (Arceus's types, Minior's cores,
    Squawkabilly's plumages, Ogerpon's masks): the normal look takes the table's 'normal' colours, the shiny its 'rare' ones"""
    import trinity
    import variants
    load = trinity.load

    def load_colour(fs, folder, model_id, max_texture=256, motion_names=None, layout=None, vec4_override=None, colour_variant=None):
        v = look.get('colour')
        if v is None:
            v = variants.FORM_COLOURS.get(model_id)
        if v is None:
            return load(fs, folder, model_id, max_texture, motion_names, layout, vec4_override, colour_variant)
        d = fs.read(folder + (layout['mdl'] if layout else '') + model_id + '.trmmt')

        def over(entry):
            table = variants.colour_variants(d, entry) if d else {}
            return {m: {p: by[v] for p, by in ps.items() if v in by} for m, ps in table.items()}
        plain, rare = over('normal'), over('rare')
        if not any(plain.values()):
            raise ValueError('no colour variant %s in %s' % (v, model_id))
        a = load(fs, folder, model_id, max_texture, motion_names, layout, plain)
        # (without a 'rare' table the shiny is the model's own, untouched by the variant: Minior's black core)
        b = load(fs, folder, model_id, max_texture, motion_names, layout, rare if any(rare.values()) else None)
        for k in ('shiny_texture_data', 'shiny_material_textures', 'rare_materials_raw'):
            if k in b:
                a[k] = b[k]
        return a
    trinity.load = load_colour
