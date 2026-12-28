"""Unown's other letters hover as high as A does: each is lifted until its lowest point in the idle is where A's is."""
# in cm: the lowest point of A in its own idle, and how much A is lifted
FLOOR = 0.6383649670392388 + 44.12


def install():
    import ground
    import ground_faint
    if getattr(ground, '_hover', False):
        return
    ground._hover = True
    look_at = ground.look_at

    def lifted(rig, motions, more, key, report=None):
        if key.startswith('form/201-'):
            name, motion = motions['idle'][0]
            low = ground_faint.Low(rig).curve(rig.arrays(motion, name=name), motion)[0]
            ground.table('ground_heights.json')[key] = {'lift': round(FLOOR - float(low.min()), 2)}
        return look_at(rig, motions, more, key, report)
    ground.look_at = lifted
