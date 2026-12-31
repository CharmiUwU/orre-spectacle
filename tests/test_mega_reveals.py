"""Small synthetic CPKM fixtures. No game files required."""
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'story-engine'))
import reveals


def word(value):
    return struct.pack('>I', value)


def blob(data):
    return word(len(data)) + data + bytes(-len(data) % 4)


def model(index=None):
    header = struct.pack('>3I', 32, 0, 17) + bytes(52)
    sections = bytearray(208*17)
    slot = 208*14
    struct.pack_into('>II', sections, slot, 4, 1)
    struct.pack_into('>III', sections, slot+136, 1, int(index is None), index or 0)
    return header + bytes(32) + sections + bytes(20)


def pack(forms):
    faces = rows = word(len(forms))
    for species, form, name in forms:
        key = struct.pack('>HH', species, form)
        label = name.encode('utf-16-be')
        faces += key + struct.pack('>HH', len(name), 0) + label + bytes(-len(label) % 4) + blob(b'face')
        rows += key + 2*blob(model())
    return (b'CPKM' + word(2) + word(16) + word(0) + b'FORM' + blob(rows) +
            b'FFAC' + blob(faces) + b''.join(word(i)+blob(b'kept') for i in range(14)))


class Reveals(unittest.TestCase):
    def test_one_shot(self):
        slots = [(4, None)]*17
        parsed = {7: dict(bones={'hip': 1}, frames=90, loop=False)}
        info = {}
        _, after, used = reveals.attach(parsed, slots, [0,12,8,16,17], info, 'roar')
        self.assertEqual(used, [0,12,8,16,17,7])
        self.assertEqual(after[14], (4, [7]))
        self.assertEqual(info['index'], 5)
        with self.assertRaises(ValueError):
            reveals.attach(parsed, slots, used, info, 'again')
        parsed[7]['loop'] = True
        with self.assertRaises(ValueError):
            reveals.attach(parsed, [(4,None)]*17, [], {}, 'loop')

    def test_keep_other_actions(self):
        motion = dict(index=5, frames=85, bones=40)
        other = bytearray(model(5))
        other[96+208*3] = 9
        for invalid in (other, model(4), model(), model(5)[:-1]):
            with self.assertRaises(ValueError):
                reveals.validate(model(), invalid, motion)
        reveals.validate(model(), model(5), motion)

    def test_alternate_form_and_both_colours(self):
        data = pack([(41,1,'Mega A'), (41,2,'Mega A'), (50,2,'Mega A'), (77,1,'Other')])
        entries = [dict(name='MEGA A', n=13, form=2, holder=50, group='za', key='13-2')]
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            folder = root/'13-2'
            folder.mkdir()
            (folder/'motion.json').write_text(json.dumps(dict(index=5, frames=90, bones=32)))
            for filename in reveals.COLOURS:
                (folder/filename).write_bytes(model(5))
            src, dest = root/'base', root/'new'
            src.write_bytes(data)
            audit = reveals.rebuild(src, dest, entries, root)
            self.assertEqual([row['species'] for row in audit], [50])
            self.assertEqual(src.read_bytes(), data)
            key = struct.pack('>HH', 50, 2)
            self.assertEqual(dest.read_bytes(),
                             data.replace(key+2*blob(model()), key+2*blob(model(5))))
            entries[0]['holder'] = 77
            with self.assertRaises(ValueError):
                reveals.rebuild(src, root/'wrong-holder', entries, root)
            entries[0]['form'] = 3
            with self.assertRaises(ValueError):
                reveals.rebuild(src, root/'missing', entries, root)
        with self.assertRaises(ValueError):
            reveals.chunks(data[:-1])
