"""The 3DS games' battle cut-scene scripts (Sun, Moon, Ultra Sun, Ultra Moon: GARC /a/0/8/8, magic 'SESD'), read for
the Mega Evolution and Primal Reversion effects (megafx.py).

A script: 16 bytes 'SESD', u32 3, u32 0, u32 its length in frames (30 a second), then records, each
  u32 first frame, u32 last frame, u32 group, u16 flag, u16 command, then the command's parameters (a fixed size for each
  command, SIZES), and FFFFFFFF at the end.
A group ties the records of one thing together: a model shown (45) and its motion, place, size, turn and colours; a
particle effect (32) and its place and size; a sound (60, 68) and its fades. The sizes were worked out from all 1,237
scripts of Ultra Sun (they parse 1,095 of them to their ends, the three this effect reads among them).

What megafx.py takes from them (the meanings were read from the three scripts and the 3DS's pictures; the parameter
words are listed with each):
  45  a model of the battle effect archive (/a/0/8/7) shown from first to last frame: [entry, 0, kind, ?]
  58  its motion (an entry of the same archive) from that frame: [entry, ?, 0]
  49  where it stands: [whose, node, x, y, z (cm), 100, follows, ...]: node 0 the Pokemon's feet, others its body
  4b  its size (x, y, z), reached by the record's last frame from what it was at its first
  4c  its turn (degrees x, y, z), the same way
  56  a material's constant colour, by the material's name: [name (32 bytes), constant, r, g, b, a], the same way
  7b  the backdrop: its colour (r, g, b, a), the same way (a 0: none)
  7c  [stage shown, ?]: the battle's stage hidden (0) or shown (1) behind the backdrop
  16  the Pokemon's colour: [0, 0, 0, 0, amount, r, g, b, on]: 1 white (whitening), 1 0 0 0 black (its silhouette);
      on 0 fades it back to its own colours by the last frame
  0a  [which, shown]: the Pokemon (0) hidden or shown
  ac  its model changes into the new form
  0e  [0, motion, 0]: the Pokemon plays one of its motions (7: its roar)
  22  the camera: [whose, node, eye x, y, z, at x, y, z, field of view (0: as it is), 100, ?, ?, ?, cut, ease] (cm, in
      the Pokemon's own frame: z ahead of it); a cut at the first frame or a move to it by the last
  28  the camera shakes: [from, to, speed, ?] over the frames
  60  a sound with its own controls, 68 a sound once, 61 a fade, 69 a stop, 6b 6e its place, 6f the Pokemon's cry
  32  a particle effect (35, 36, 39, 3a, 3d its place, size and attachment; 33 its end): PARTICLES' part of the job
"""
import struct

SIZES = {0x00: 0, 0x01: 28, 0x02: 44, 0x03: 4, 0x04: 0, 0x05: 20, 0x06: 24, 0x07: 16, 0x08: 8, 0x09: 8, 0x0a: 8, 0x0b: 4,
         0x0c: 4, 0x0d: 8, 0x0e: 12, 0x0f: 16, 0x11: 8, 0x12: 8, 0x13: 8, 0x14: 16, 0x15: 8, 0x16: 36, 0x17: 8, 0x18: 28,
         0x19: 4, 0x1a: 28, 0x1b: 68, 0x1c: 12, 0x1d: 4, 0x1e: 24, 0x1f: 12, 0x21: 36, 0x22: 60, 0x23: 44, 0x24: 4,
         0x25: 16, 0x27: 8, 0x28: 16, 0x29: 44, 0x2a: 24, 0x2b: 20, 0x2c: 20, 0x2d: 4, 0x2e: 4, 0x2f: 12, 0x30: 4,
         0x32: 20, 0x33: 0, 0x34: 0, 0x35: 16, 0x36: 44, 0x37: 24, 0x38: 12, 0x39: 16, 0x3a: 16, 0x3b: 16, 0x3d: 72,
         0x3e: 32, 0x3f: 20, 0x40: 4, 0x43: 20, 0x45: 16, 0x46: 8, 0x47: 0, 0x48: 16, 0x49: 44, 0x4a: 24, 0x4b: 16,
         0x4c: 16, 0x4d: 16, 0x4f: 4, 0x50: 32, 0x51: 32, 0x52: 20, 0x54: 4, 0x55: 4, 0x56: 52, 0x57: 16, 0x58: 12,
         0x5a: 8, 0x5b: 40, 0x5c: 28, 0x5e: 20, 0x60: 28, 0x61: 8, 0x62: 8, 0x63: 8, 0x64: 8, 0x65: 4, 0x67: 24,
         0x68: 24, 0x69: 4, 0x6a: 16, 0x6b: 24, 0x6c: 4, 0x6d: 20, 0x6e: 20, 0x6f: 16, 0x70: 148, 0x71: 4, 0x72: 4,
         0x74: 12, 0x75: 4, 0x76: 4, 0x77: 4, 0x78: 8, 0x7a: 20, 0x7b: 16, 0x7c: 8, 0x7d: 4, 0x7e: 16, 0x7f: 12,
         0x80: 4, 0x81: 12, 0x82: 12, 0x85: 80, 0x86: 72, 0x87: 16, 0x88: 28, 0x89: 24, 0x8a: 16, 0x8b: 16, 0x8d: 24,
         0x8e: 24, 0x8f: 24, 0x90: 28, 0x91: 24, 0x92: 80, 0x93: 0, 0x94: 20, 0x95: 4, 0x96: 12, 0x98: 20, 0x99: 8,
         0x9a: 12, 0x9b: 8, 0x9c: 4, 0x9d: 4, 0x9e: 8, 0x9f: 12, 0xa1: 12, 0xa6: 8, 0xa7: 8, 0xa8: 0, 0xa9: 4,
         0xaa: 0, 0xab: 0, 0xac: 8, 0xad: 8, 0xae: 8, 0xaf: 8, 0xb0: 48, 0xb1: 4, 0xb2: 8, 0xb3: 4, 0xb4: 4, 0xb5: 4,
         0xb6: 4, 0xb7: 4, 0xba: 4, 0xbb: 4, 0xbc: 0, 0xbe: 20, 0xbf: 0}
SCRIPTS = '/a/0/8/8'


class Record:
    __slots__ = ('first', 'last', 'group', 'flag', 'command', 'params', 'at')

    def __init__(self, first, last, group, flag, command, params, at):
        self.first, self.last, self.group, self.flag, self.command, self.params, self.at = \
            first, last, group, flag, command, params, at

    def i(self, k):
        return struct.unpack_from('<i', self.params, 4 * k)[0]

    def f(self, k):
        return struct.unpack_from('<f', self.params, 4 * k)[0]

    def name(self):   # (56: the material's name, the first 32 bytes)
        return self.params[:32].split(b'\0')[0].decode('ascii', 'replace')

    def __repr__(self):
        return 'f%d-%d g%d %02x' % (self.first, self.last, self.group, self.command)


def parse(d):
    """A script -> (length in frames, [Record]); ValueError for a script it can't read to its end."""
    if d[:4] != b'SESD':
        raise ValueError('not a SESD script')
    if d[-4:] == b'\xff\xff\xff\xff':
        d = d[:-4]
    total = struct.unpack_from('<I', d, 12)[0]
    o, out = 0x10, []
    while o + 16 <= len(d):
        first, last, group, flag, command = struct.unpack_from('<IIIHH', d, o)
        if command not in SIZES:
            raise ValueError('unknown command %02x at %x' % (command, o))
        n = SIZES[command]
        out.append(Record(first, last, group, flag, command, d[o + 16:o + 16 + n], o))
        o += 16 + n
    if o != len(d):
        raise ValueError('script ends at %x of %x' % (o, len(d)))
    return total, out


def script(rom, number):
    """Script `number` of the ROM's battle scripts."""
    return parse(rom.garc(SCRIPTS).get_entry(number))
