"""Minimal BCSAR (CTR sound archive) reader: names, sound info, files."""
import struct
class Bcsar:
    def __init__(self, d):
        self.d = d
        assert d[:4] == b'CSAR' and d[4:6] == b'\xff\xfe'
        hs, ver, fsz, nb = struct.unpack_from('<HIIH', d, 6)
        self.ver = ver
        self.blocks = {}
        for i in range(nb):
            bid, _, off, size = struct.unpack_from('<HHII', d, 0x14 + 12 * i)
            self.blocks[bid] = (off, size)
        self.strings = []; self.name = {}; self.id = {}
        if self.blocks.get(0x2000, (0xFFFFFFFF,))[0] != 0xFFFFFFFF: self._strg()
        self._info()
    def ref(self, at):
        tid, _, off = struct.unpack_from('<HHi', self.d, at)
        return tid, off
    def _strg(self):
        d = self.d; b = self.blocks[0x2000][0] + 8
        _, toff = self.ref(b); _, loff = self.ref(b + 8)
        t = b + toff
        n = struct.unpack_from('<I', d, t)[0]
        self.strings = []
        for i in range(n):
            tid, off = self.ref(t + 4 + 12 * i); size = struct.unpack_from('<I', d, t + 4 + 12 * i + 8)[0]
            self.strings.append(d[t + off:t + off + size - 1].decode('ascii', 'replace'))
        l = b + loff
        root, cnt = struct.unpack_from('<II', d, l)
        self.name = {}   # item id -> name
        for i in range(cnt):
            flags, bit, left, right, sidx, item = struct.unpack_from('<HHIIII', d, l + 8 + 20 * i)
            if flags & 1 and sidx < n:
                self.name[item] = self.strings[sidx]
        self.id = {v: k for k, v in self.name.items()}
    def table(self, at):
        n = struct.unpack_from('<I', self.d, at)[0]
        return [(self.ref(at + 4 + 8 * i)) for i in range(n)]
    def _info(self):
        d = self.d; b = self.blocks[0x2001][0] + 8
        self.info_base = b
        self.tabs = {}
        for i in range(8):
            tid, off = self.ref(b + 8 * i)
            self.tabs[tid] = b + off
        # sounds
        self.sounds = []
        t = self.tabs[0x2100]
        for tid, off in self.table(t):
            e = t + off
            file_id, player, vol = struct.unpack_from('<IIB', d, e)
            dtid, doff = self.ref(e + 12)
            flags = struct.unpack_from('<I', d, e + 20)[0]
            s = dict(file=file_id, player=player, vol=vol, kind=dtid, at=e, detail=e + doff, flags=flags)
            if dtid == 0x2202:
                s['wave_index'], s['tracks'] = struct.unpack_from('<II', d, e + doff)
            elif dtid == 0x2203:
                btid, boff = self.ref(e + doff)
                s['tracks'] = struct.unpack_from('<I', d, e + doff + 8)[0]
                bt = e + doff + boff
                nb = struct.unpack_from('<I', d, bt)[0]
                s['banks'] = list(struct.unpack_from('<%dI' % nb, d, bt + 4))
                sflags = struct.unpack_from('<I', d, e + doff + 12)[0]
                p = e + doff + 16
                if sflags & 1: s['start'] = struct.unpack_from('<I', d, p)[0]; p += 4
                if sflags & 2: s['prio'] = struct.unpack_from('<I', d, p)[0]; p += 4
            elif dtid == 0x2201:
                pass
            self.sounds.append(s)
        # banks
        self.banks = []
        t = self.tabs[0x2101]
        for tid, off in self.table(t):
            e = t + off
            file_id = struct.unpack_from('<I', d, e)[0]
            wtid, woff = self.ref(e + 4)
            wt = e + woff
            nw = struct.unpack_from('<I', d, wt)[0]
            self.banks.append(dict(file=file_id, wars=list(struct.unpack_from('<%dI' % nw, d, wt + 4))))
        # wave archives
        self.wars = []
        t = self.tabs[0x2103]
        for tid, off in self.table(t):
            e = t + off
            self.wars.append(dict(file=struct.unpack_from('<I', d, e)[0]))
        # groups
        self.groups = []
        t = self.tabs[0x2105]
        for tid, off in self.table(t):
            e = t + off
            self.groups.append(dict(file=struct.unpack_from('<I', d, e)[0]))
        # files
        self.files = []
        t = self.tabs[0x2106]
        fbase = self.blocks[0x2002][0] + 8
        for tid, off in self.table(t):
            e = t + off
            ftid, foff = self.ref(e)
            f = e + foff
            if ftid == 0x220C:
                rtid, roff = self.ref(f); size = struct.unpack_from('<I', d, f + 8)[0]
                self.files.append(dict(kind='int', off=(fbase + roff) if roff != -1 and rtid == 0x1F00 else None, size=size))
            elif ftid == 0x220D:
                end = d.index(b'\0', f)
                self.files.append(dict(kind='ext', path=d[f:end].decode('ascii', 'replace')))
            else:
                self.files.append(dict(kind='?%x' % ftid))
    def file_data(self, i):
        f = self.files[i]
        if f['kind'] == 'int' and f['off'] is not None:
            return self.d[f['off']:f['off'] + f['size']]
        return None

    def sound_groups(self):
        d = self.d; t = self.tabs[0x2104]; out = []
        for tid, off in self.table(t):
            e = t + off
            start, end = struct.unpack_from('<II', d, e)
            out.append((start, end))
        return out
