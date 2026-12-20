"""Scarlet/Violet, Legends: Arceus and Legends: Z-A's file system: data.trpfd (which pack each file is in, by FNV-1a 64
hash of its path) and data.trpfs ("ONEPACK": the packs, each a FlatBuffer of files, Oodle-compressed ones through
tools/ooz-build/ooz_dec, built here from ooz's source)."""
import os, struct, subprocess, tempfile
from fb import T
from gfpak import fnv1a64

OOZ = os.environ["OOZ_DEC"]

class FS:
    def __init__(self, arc):
        fd = open(os.path.join(arc, 'data.trpfd'), 'rb').read()
        r = T.root(fd)
        self.pack_names = r.vstrs(1)
        hashes = r.vsc(0, 'Q')
        infos = r.vtables(2)
        self.file_pack = {h: infos[k].sc(0, 'Q') for k, h in enumerate(hashes)}
        self.pack_sizes = [t.sc(0, 'Q') for t in r.vtables(3)]
        self.f = open(os.path.join(arc, 'data.trpfs'), 'rb')
        head = self.f.read(16)
        assert head[:8] == b'ONEPACK\0'
        foot, = struct.unpack_from('<Q', head, 8)
        self.f.seek(foot); tail = self.f.read()
        t = T.root(tail)
        self.pack_offsets = dict(zip(t.vsc(0, 'Q'), t.vsc(1, 'Q')))
        self.cache = {}

    def _pack(self, k):
        if k in self.cache: return self.cache[k]
        off = self.pack_offsets[fnv1a64(self.pack_names[k])]
        self.f.seek(off); data = self.f.read(self.pack_sizes[k])
        r = T.root(data)
        files = {h: t for h, t in zip(r.vsc(0, 'Q'), r.vtables(1))}
        if len(self.cache) > 64: self.cache.clear()
        self.cache[k] = files
        return files

    def has(self, path):
        return fnv1a64(path) in self.file_pack

    def read(self, path):
        h = fnv1a64(path)
        k = self.file_pack.get(h)
        if k is None: return None
        t = self._pack(k).get(h)
        if t is None: return None
        kind, size, data = t.sc(1, 'b'), t.sc(3, 'Q'), t.vbytes(4)
        if kind in (-1, 0) or size == len(data): return bytes(data)
        with tempfile.TemporaryDirectory() as d:
            a, b = os.path.join(d, 'in'), os.path.join(d, 'out')
            open(a, 'wb').write(data)
            subprocess.run([OOZ, a, b, str(size)], check=True, stderr=subprocess.DEVNULL)
            return open(b, 'rb').read()
