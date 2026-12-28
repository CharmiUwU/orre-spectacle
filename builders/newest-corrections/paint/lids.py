"""A half-shut lid stays over the eye while the pupil changes: Unown ! and ?, and Mega Garchomp.

The lid is a picture of its own that no motion of these models moves. Sliding the finished eye picture would push it
aside with the pupil, so the eye is drawn once for every state of the pupil instead."""
# the lid of ? is pure black in its file, that of ! dark grey; in the game both look the same
LID = (.0044, .0044, .0044)


def install():
    import bake3
    import expr
    if getattr(expr, '_lids', False):
        return
    expr._lids = True
    together, study = expr._together, expr.study

    def moves_as_one(material, content):
        return not bake3._lid_parts(material) and together(material, content)

    def with_lid_colour(model, source):
        if source[3] == 'pm0201_38_00':
            colours = model['materials_raw']['eye']['vec4']
            old = tuple(colours['BaseColorLayer7'])
            if max(old[:3]) == 0:
                colours['BaseColorLayer7'] = LID + old[3:]
        return study(model, source)
    expr._together, expr.study = moves_as_one, with_lid_colour
