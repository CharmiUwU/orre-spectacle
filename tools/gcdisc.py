"""Read-only access to a GameCube disc image (FST) and the FSYS archives inside it."""
from __future__ import annotations

import struct


def be16(b, o):
    return (b[o] << 8) | b[o + 1]


def be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


class Disc:
    def __init__(self, path: str):
        self.path = path
        self.f = open(path, "rb")
        hdr = self._read(0, 0x440)
        self.game_id = hdr[0:6].decode("ascii", "replace")
        self.revision = hdr[7]
        self.dol_offset = be32(hdr, 0x420)
        fst_off, fst_size = be32(hdr, 0x424), be32(hdr, 0x428)
        fst = self._read(fst_off, fst_size)
        n = be32(fst, 8)
        strtab = n * 12
        self.files: dict[str, tuple[int, int]] = {}

        def name_at(o):
            e = fst.index(b"\0", strtab + o)
            return fst[strtab + o:e].decode("latin-1")

        # walk the FST
        stack = [(n, "")]
        i = 1
        while i < n:
            while stack and i >= stack[-1][0]:
                stack.pop()
            prefix = stack[-1][1] if stack else ""
            w0 = be32(fst, i * 12)
            is_dir = w0 >> 24
            nm = name_at(w0 & 0xFFFFFF)
            a, b = be32(fst, i * 12 + 4), be32(fst, i * 12 + 8)
            if is_dir:
                stack.append((b, prefix + nm + "/"))
            else:
                self.files[prefix + nm] = (a, b)
            i += 1

    def _read(self, off, size):
        self.f.seek(off)
        return self.f.read(size)

    def read(self, name: str) -> bytes:
        off, size = self.files[name]
        return self._read(off, size)

    def read_dol(self) -> bytes:
        hdr = self._read(self.dol_offset, 0x100)
        end = 0
        for k in range(18):
            o, s = be32(hdr, k * 4), be32(hdr, 0x90 + k * 4)
            end = max(end, o + s)
        return self._read(self.dol_offset, end)


def lzss_unpack(data: bytes) -> bytes:
    if data[:4] != b"LZSS":
        raise ValueError("not LZSS")
    total = be32(data, 4)
    out = bytearray(total)
    win = bytearray(0x1000)
    wpos, flags, dpos, i, n = 0xFEE, 0, 0, 16, len(data)
    while dpos < total:
        flags >>= 1
        if not flags & 0x100:
            if i >= n:
                break
            flags = data[i] | 0xFF00
            i += 1
        if flags & 1:
            if i >= n:
                break
            c = data[i]
            i += 1
            out[dpos] = c
            dpos += 1
            win[wpos] = c
            wpos = (wpos + 1) & 0xFFF
        else:
            if i + 1 >= n:
                break
            lo, hi = data[i], data[i + 1]
            i += 2
            off = lo | ((hi & 0xF0) << 4)
            ln = (hi & 0xF) + 3
            for k in range(ln):
                if dpos >= total:
                    break
                c = win[(off + k) & 0xFFF]
                out[dpos] = c
                dpos += 1
                win[wpos] = c
                wpos = (wpos + 1) & 0xFFF
    if dpos != total:
        raise ValueError("LZSS truncated")
    return bytes(out)


class FsysEntry:
    __slots__ = ("index", "id", "type", "name", "full_name", "offset", "size", "packed_size", "packed")


class Fsys:
    def __init__(self, data: bytes):
        if data[:4] != b"FSYS":
            raise ValueError("not FSYS")
        self.data = data
        info = be32(data, 0x18)
        self.count = be32(data, 0x0C)
        table = be32(data, info)
        self.entries: list[FsysEntry] = []
        for i in range(self.count):
            e = be32(data, table + 4 * i)
            h = e
            en = FsysEntry()
            en.index = i
            en.id = be32(data, h) >> 16
            en.offset = be32(data, h + 4)
            en.size = be32(data, h + 8)
            en.packed = bool(be32(data, h + 0x0C) & 0x80000000)
            en.packed_size = be32(data, h + 0x14)
            en.type = be32(data, h + 0x20)
            no, fo = be32(data, h + 0x24), be32(data, h + 0x1C)
            en.name = _cstr(data, no) if no < len(data) else ""
            en.full_name = _cstr(data, fo) if fo and fo < len(data) else ""
            self.entries.append(en)

    def extract(self, e: FsysEntry) -> bytes:
        stored = e.packed_size if e.packed else e.size
        raw = self.data[e.offset:e.offset + stored]
        return lzss_unpack(raw) if e.packed else raw


def _cstr(b, o):
    e = b.find(b"\0", o)
    return b[o:e].decode("latin-1", "replace")


def member_label(e: FsysEntry) -> str:
    """Best human name for an fsys member: its name, else its file name, else its id."""
    for cand in (e.name, e.full_name):
        if cand and cand != "(null)":
            return cand
    return f"id{e.id:04x}"


class Dol:
    """main.dol with address -> bytes access."""

    def __init__(self, data: bytes):
        self.data = data
        self.sections = []
        for k in range(18):
            off, addr, size = be32(data, k * 4), be32(data, 0x48 + k * 4), be32(data, 0x90 + k * 4)
            if size:
                self.sections.append((addr, size, off))

    def read(self, address: int, size: int) -> bytes:
        for addr, sz, off in self.sections:
            if addr <= address and address + size <= addr + sz:
                o = off + address - addr
                return self.data[o:o + size]
        raise KeyError(f"{address:#x}+{size:#x} is not in main.dol")

    def sha1(self) -> str:
        import hashlib
        return hashlib.sha1(self.data).hexdigest()
