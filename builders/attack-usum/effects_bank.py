"""The effects of the old moves out of Ultra Sun's battle scripts: every scene as a block with its camera, ways and actions, in one bank."""
import between
import block
import camera
import cues
import facing
import models
import opacity
import particles
import props3ds
import ways
import zbank
from usum_scripts import of_group

PARTICLES = (0x32, 0x86)


def scene(cartridge, scene, folder):
    """-> script, ticks, tick of the blow, its pieces as the bank has them, the (model, motion) of its parts"""
    when, curve = cues.cues(scene), ways.ways(scene)
    shots = camera.timeline(scene, curve)
    parts, pictures = models.convert(cartridge, scene.records)
    numbers = sorted({r.i(0) for r in scene.records if r.command in PARTICLES})
    given = {}
    for k, r in enumerate(scene.records):
        if r.command == 0x32:
            given.setdefault(r.i(0), []).extend(v for _, v in block.told(list(of_group(scene.records, k)), 0x39, True))
    sets = particles.convert(cartridge, numbers, given, folder) if numbers else (b'', {}, set())
    pieces = (block.build(cartridge, scene, parts, pictures, sets, shots), between.cameras(shots), ways.way_table(curve), when.actions,
              ways.size_table(scene))
    return scene.script, when.ticks, when.hit, pieces, [(p['model'], p['motion']) for p in parts]


def bank(cartridge, scenes, folder):
    """scenes: {row: Scene} -> the bank (bytes), what there is to say about it. folder: for the converter's own files"""
    made = {s.row: scene(cartridge, s, folder) for s in scenes.values()}
    data = zbank.write({20000 + row: s.row for row, s in scenes.items()}, {row: m[:4] for row, m in made.items()})
    data, notes = props3ds.treat(cartridge, data)
    parts = {20000 + row: made[s.row][4] for row, s in scenes.items()}
    data, clear = opacity.treat(cartridge, data, parts)
    data, turned = facing.treat(cartridge, data, parts)
    notes.append('%d scenes, %d materials with an opacity from the vertex colour, %d batches that turn to the camera' % (len(made), clear, turned))
    return data, notes
