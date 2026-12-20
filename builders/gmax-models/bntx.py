"""BNTX (Switch texture container): each texture's first mip, decoded to RGBA8 by tools/texdec (bcdec, built here)."""
import os, struct, subprocess, tempfile, zlib

TEXDEC = os.environ["TEXDEC"]
FORMATS = {0x02: 'r8', 0x09: 'rg8', 0x1A: 'bc1', 0x1B: 'bc2', 0x1C: 'bc3', 0x1D: 'bc4', 0x1E: 'bc5', 0x20: 'bc7', 0x0B: 'rgba8'}

def textures(data):
    """[{name, format, width, height, srgb, bhl, mip0 bytes}]"""
    out = []
    at = 0
    while True:
        at = data.find(b'BRTI', at)
        if at < 0: break
        s = at
        mips, = struct.unpack_from('<H', data, s + 0x16)
        fmt, = struct.unpack_from('<I', data, s + 0x1C)
        w, h = struct.unpack_from('<ii', data, s + 0x24)
        layout, = struct.unpack_from('<i', data, s + 0x34)
        size, = struct.unpack_from('<I', data, s + 0x50)
        name_ptr, = struct.unpack_from('<Q', data, s + 0x60)
        ptrs, = struct.unpack_from('<Q', data, s + 0x70)
        n, = struct.unpack_from('<H', data, name_ptr)
        name = data[name_ptr + 2:name_ptr + 2 + n].decode('ascii', 'replace')
        offs = struct.unpack_from('<%dQ' % max(1, mips), data, ptrs)
        end = offs[1] if mips > 1 else offs[0] + size
        out.append({'name': name, 'format': FORMATS.get(fmt >> 8, 'unknown_%x' % fmt), 'srgb': (fmt & 0xFF) == 6,
                    'width': w, 'height': h, 'bhl': layout & 7, 'mip0': data[offs[0]:end]})
        at += 4
    return out

def decode(tex, max_size=None):
    """(width, height, RGBA bytes), box-filtered down by powers of two to max_size"""
    w, h = tex['width'], tex['height']
    ow, oh = w, h
    while max_size and max(ow, oh) > max_size and ow % 2 == 0 and oh % 2 == 0:
        ow //= 2; oh //= 2
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, 'in'), os.path.join(d, 'out')
        open(src, 'wb').write(tex['mip0'])
        subprocess.run([TEXDEC, tex['format'], str(w), str(h), str(tex['bhl']), src, dst, str(ow), str(oh)], check=True)
        return ow, oh, open(dst, 'rb').read()

def png(w, h, rgba, path):
    raw = b''.join(b'\0' + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))
    c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
                           + c(b'IDAT', zlib.compress(raw, 6)) + c(b'IEND', b''))
