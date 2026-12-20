from pathlib import Path
def _exefs_code(path: Path) -> bytes:
    """The program (.code) of a decrypted cartridge dump (NCSD, partition 0), read in place; uncompressed only."""
    import struct
    with open(path, "rb") as f:
        h = f.read(0x200)
        if h[0x100:0x104] != b"NCSD":
            raise ValueError("not a cartridge dump (NCSD)")
        base = struct.unpack_from("<I", h, 0x120)[0] * 0x200
        f.seek(base)
        n = f.read(0x400)
        if n[0x100:0x104] != b"NCCH" or not n[0x18F] & 4:
            raise ValueError("partition 0 is not a decrypted NCCH")
        if n[0x200 + 0xD] & 1:
            raise ValueError("the program is compressed (not the Ultra Sun build this table was read from)")
        eo = struct.unpack_from("<I", n, 0x1A0)[0] * 0x200
        f.seek(base + eo)
        eh = f.read(0x200)
        for k in range(10):
            name, off, size = struct.unpack_from("<8sII", eh, 16 * k)
            if name.rstrip(b"\0") == b".code":
                f.seek(base + eo + 0x200 + off)
                return f.read(size)
    raise ValueError("no .code in the exefs")

