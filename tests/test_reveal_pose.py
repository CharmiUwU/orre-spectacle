"""Pose corrections shared by the two campaigns."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'story-engine'))
import reveal_pose as pose


class PoseTests(unittest.TestCase):
    def test_bind_mesh_and_motions_stay_aligned(self):
        def clip():
            return {'bones': {name: {'tracks': [None]*7+[[(f, 2, 0.5) for f in (0, 5, 15, 22)]]}
                              for name in ('root', 'body', 'tail')}}
        model = dict(skeleton=[dict(name=name, parent=parent, translation=(0, 2, 0))
                               for name, parent in (('root', None), ('body', 'root'), ('tail', 'body'))],
                     meshes=[{'positions': [(3, 1, 9)]}],
                     motions={k: [(k, clip())] for k in ('roar', 'idle', 'faint')})
        pose._lift(model, 47)
        pose._ramp(model, {'faint': [(5, 0), (20, 12)]})
        self.assertEqual(model['meshes'][0]['positions'], [(3, 48, 9)])
        self.assertEqual([b['translation'][1] for b in model['skeleton']], [2, 49, 2])
        for kind, ((name, motion),) in model['motions'].items():
            for bone, row in motion['bones'].items():
                offsets = [0, 0, 8, 12] if bone == 'body' and kind == 'faint' else [0]*4
                base = 49 if bone == 'body' else 2
                self.assertEqual(row['tracks'][7], [(f, base+delta, 0.5) for f, delta in
                                                     zip((0, 5, 15, 22), offsets)])

    def test_orb_projection(self):
        tri = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
        self.assertEqual(pose._ray_tri((.2, .3, 2), (0, 0, -1), *tri), (2, .2, .3))
        self.assertIsNone(pose._ray_tri((.8, .9, 2), (0, 0, -1), *tri))
        self.assertIsNone(pose._ray_tri((.2, .3, 2), (0, 0, 1), *tri))
