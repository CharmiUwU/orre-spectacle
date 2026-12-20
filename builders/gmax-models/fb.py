"""Minimal FlatBuffers reader (no schema): tables, fields by index, vectors, strings, scalars."""
import struct

class T:
    __slots__ = ('b', 'pos', 'vt', 'vlen')
    def __init__(self, b, pos):
        self.b = b; self.pos = pos
        self.vt = pos - struct.unpack_from('<i', b, pos)[0]
        self.vlen = struct.unpack_from('<H', b, self.vt)[0]
    @staticmethod
    def root(b, off=0):
        return T(b, off + struct.unpack_from('<I', b, off)[0])
    def nfields(self): return (self.vlen - 4) // 2
    def off(self, i):
        if 4 + 2 * i >= self.vlen: return 0
        return struct.unpack_from('<H', self.b, self.vt + 4 + 2 * i)[0]
    def has(self, i): return self.off(i) != 0
    def sc(self, i, fmt, default=0):
        o = self.off(i)
        return default if not o else struct.unpack_from('<' + fmt, self.b, self.pos + o)[0]
    def scs(self, i, fmt, default=None):
        o = self.off(i)
        return default if not o else struct.unpack_from('<' + fmt, self.b, self.pos + o)
    def _ind(self, i):
        o = self.off(i)
        if not o: return None
        p = self.pos + o
        return p + struct.unpack_from('<I', self.b, p)[0]
    def table(self, i):
        p = self._ind(i); return None if p is None else T(self.b, p)
    def struct_at(self, i):
        o = self.off(i); return None if not o else self.pos + o
    def str(self, i):
        p = self._ind(i)
        if p is None: return None
        n = struct.unpack_from('<I', self.b, p)[0]
        return self.b[p + 4:p + 4 + n].decode('utf-8', 'replace')
    def vec(self, i):
        """(count, data start) of a vector field"""
        p = self._ind(i)
        if p is None: return 0, 0
        return struct.unpack_from('<I', self.b, p)[0], p + 4
    def vtables(self, i):
        n, p = self.vec(i)
        return [T(self.b, p + 4 * k + struct.unpack_from('<I', self.b, p + 4 * k)[0]) for k in range(n)]
    def vstrs(self, i):
        n, p = self.vec(i); out = []
        for k in range(n):
            q = p + 4 * k + struct.unpack_from('<I', self.b, p + 4 * k)[0]
            m = struct.unpack_from('<I', self.b, q)[0]; out.append(self.b[q + 4:q + 4 + m].decode('utf-8', 'replace'))
        return out
    def vsc(self, i, fmt):
        n, p = self.vec(i)
        return list(struct.unpack_from('<%d%s' % (n, fmt), self.b, p)) if n else []
    def vbytes(self, i):
        n, p = self.vec(i); return self.b[p:p + n]
    def dump(self, depth=0, maxd=2):
        """guess each field's kind, for exploring"""
        out = []
        for i in range(self.nfields()):
            o = self.off(i)
            if not o: out.append((i, None)); continue
            p = self.pos + o
            if p + 4 > len(self.b): out.append((i, {'u8': self.b[p]})); continue
            u32 = struct.unpack_from('<I', self.b, p)[0]
            guess = {'u32': u32, 'f32': round(struct.unpack_from('<f', self.b, p)[0], 4), 'u16': struct.unpack_from('<H', self.b, p)[0]}
            try:
                q = p + u32
                if q + 4 <= len(self.b):
                    n = struct.unpack_from('<I', self.b, q)[0]
                    s = self.b[q + 4:q + 4 + min(n, 60)]
                    if 0 < n < 400 and all(32 <= c < 127 for c in s): guess['str'] = s.decode()
                    else: guess['vec/tab n'] = n
            except Exception: pass
            out.append((i, guess))
        return out
