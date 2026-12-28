"""The finished files read back as the game reads them: kind and version, its limits, and a size that fits what is counted in the file."""
import struct

from tools.common import require

BATTLE = 3_407_872                 # bytes the game has room for
MOTIONS, SLOTS = 10, 17            # of XD's heroes: the motions, and the places in the list that says which one is played when
CLIPS, THROW, TICKS = 52, 450, 20_000      # of the fingers: the dances and the Dynamax throw, the ticks of that throw, the most all may have together


class Table:
    """numbers of four bytes, one after the other"""

    def __init__(self, path, kind, version):
        self.name, self.data, self.at = path.name, path.read_bytes(), 8
        self.fits(self.data[:8] == kind + struct.pack('<i', version))

    def fits(self, right):
        require(right, f'{self.name} is not as the game reads it')

    def whole(self):
        self.fits(self.at + 4 <= len(self.data))
        self.at += 4
        return struct.unpack_from('<i', self.data, self.at - 4)[0]

    def skip(self, numbers):
        self.at += 4 * numbers

    def count(self, least, most, numbers):
        """how many of something are in the file, each of so many numbers, which follow right after"""
        count = self.whole()
        self.fits(least <= count <= most)
        self.skip(count * numbers)

    def end(self):
        self.fits(self.at == len(self.data))


def hands(path):
    table = Table(path, b'MDHN', 1)
    clips, ticks, after, last = table.whole(), table.whole(), 0, 0
    table.fits(clips == CLIPS and ticks <= TICKS)
    for _ in range(clips):
        first, last = table.whole(), table.whole()
        table.fits(first == after and last > 0)
        after += last
    table.fits(after == ticks and last == THROW)
    table.skip(2 * 15 * 2 * ticks + 4 * THROW + 3)
    table.end()


def dance(path, joints):
    table = Table(path, b'MDNC', 8)
    table.fits(table.whole() == joints <= 400)
    rig = table.whole()
    table.fits(0 < rig <= 96)
    table.skip(6 + 2 * 10 + 41 * joints + 12 * rig + 4 * 7)
    strips = table.whole()
    table.fits(0 <= strips <= 160)
    for _ in range(strips):
        table.fits(0 <= table.whole() < joints)
        points = table.whole()
        table.fits(0 < points <= 12)
        table.skip(3 + 20 * points + 8)
    table.count(0, 8, 12 + 8 * 16)
    table.skip(2 * 5 + 2 * 5 + 2 * 3)
    table.end()


def fingers(path, joints):
    table = Table(path, b'MDFG', 1)
    table.fits(table.whole() == joints)
    table.skip(2 * (2 + 9 + 15 * 9 + 5 + 5 * 60 + 9 + 3))
    table.count(0, 30, 3)
    table.count(0, 16, 1)
    table.skip(1 + 4 + 8 * 16 + 6 + 16 * 32)
    table.end()


def cloth(path, joints):
    table = Table(path, b'MCLO', 5)
    table.fits(table.whole() == joints)
    strips, points, links, others = (table.whole() for _ in range(4))
    table.fits(1 < strips <= 64 and points <= 240 and links <= 96 and 0 < others <= 48)
    table.skip(4 + 15 * strips + 4 * others + 7 * 21 + 72 * points + 59 * links)
    table.end()


def battle(path, joints):
    import hsd_read
    data = path.read_bytes()
    require(len(data) <= BATTLE, f'{path.name} has {len(data)} bytes, the game takes {BATTLE}')
    pack, model, faults = hsd_read.read_pkx(data, meshes=False)
    require(len(model.joints) == joints and len(model.animations) == MOTIONS and len(pack.sections) == SLOTS and not faults,
            f'{path.name} has {len(model.joints)} joints of {joints} and {len(model.animations)} motions of {MOTIONS}. {" ".join(faults)}')


def check(folder, joints, gown):
    """joints: how many the model has in the game; gown: does it wear a skirt or coat that is laid over the legs?"""
    wanted = {'battle.pkx': battle, 'dance.bin': dance, 'fingers.bin': fingers, **({'cloth.bin': cloth} if gown else {})}
    found = sorted(path.name for path in folder.iterdir())
    require(found == sorted(wanted), f'{", ".join(found) or "nothing"} came out in place of {", ".join(wanted)}')
    for name, read in wanted.items():
        read(folder / name, joints)
