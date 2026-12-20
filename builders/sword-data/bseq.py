"""Pokemon Sword/Shield battle scripts (.bseq, magic 'SESD' version 4) -- reader.

Layout (worked out 2026-12-15 from the owner's romfs; identical in all 1,551 files of battle/waza/sequence):
  0x00 'SESD'  u32 version (4)  u32 0  u32 total frames (30 fps)  u32 NPAIR (32)  u32 NTYPE (385)
  0x18 NTYPE x [u64 command hash][u32 param bytes]      -- the command table (same in every file)
  then records until u32 0xFFFFFFFF:
       [u32 start frame][u32 end frame][u32 group]
       NPAIR x [u64 key hash][u32 value]                -- per-record options (same 32 keys, same order)
       [u64 command hash][params: size from the command table]
"""
import struct

class Record:
    __slots__ = ('off', 'start', 'end', 'group', 'opts', 'cmd', 'idx', 'params')

    def __init__(self, **k):
        for a, b in k.items():
            setattr(self, a, b)


class Bseq:
    def __init__(self, data, name=''):
        self.name = name
        self.data = d = data
        mg, ver, z, frames, npair, ntype = struct.unpack_from('<4sIIIII', d, 0)
        if mg != b'SESD' or ver != 4:
            raise ValueError('not SESD v4: %r %d' % (mg, ver))
        self.frames, self.npair, self.ntype = frames, npair, ntype
        self.types = [struct.unpack_from('<QI', d, 0x18 + 12 * i) for i in range(ntype)]
        self.index = {h: (i, s) for i, (h, s) in enumerate(self.types)}
        p = 0x18 + 12 * ntype
        self.records = []
        self.optkeys = None
        while True:
            if struct.unpack_from('<I', d, p)[0] == 0xFFFFFFFF:
                p += 4
                break
            st, en, gr = struct.unpack_from('<III', d, p)
            q = p + 12
            opts = []
            for k in range(npair):
                h, v = struct.unpack_from('<QI', d, q + 12 * k)
                opts.append((h, v))
            q += 12 * npair
            keys = tuple(h for h, v in opts)
            if self.optkeys is None:
                self.optkeys = keys
            elif keys != self.optkeys:
                raise ValueError('%s: option keys differ at 0x%x' % (name, p))
            ch = struct.unpack_from('<Q', d, q)[0]
            if ch not in self.index:
                raise ValueError('%s: unknown command hash %016x at 0x%x' % (name, ch, q))
            i, size = self.index[ch]
            q += 8
            self.records.append(Record(off=p, start=st, end=en, group=gr,
                                       opts=tuple(v for h, v in opts), cmd=ch, idx=i,
                                       params=d[q:q + size]))
            p = q + size
        self.tail = len(d) - p

