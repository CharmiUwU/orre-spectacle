"""RIFF WAVE in Microsoft ADPCM (format 2), as Sword/Shield's cries are, to 16-bit PCM WAVE."""
import struct

ADAPT = [230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230]

def to_pcm_wav(data):
    assert data[:4] == b'RIFF' and data[8:12] == b'WAVE'
    p, fmt, chunks = 12, None, {}
    while p + 8 <= len(data):
        cid, n = data[p:p + 4], struct.unpack_from('<I', data, p + 4)[0]
        chunks[cid] = data[p + 8:p + 8 + n]; p += 8 + n + (n & 1)
    f = chunks[b'fmt ']
    tag, ch, rate, _bps, align, _bits = struct.unpack_from('<HHIIHH', f, 0)
    assert tag == 2, tag
    spb, ncoef = struct.unpack_from('<HH', f, 18)
    coefs = [struct.unpack_from('<hh', f, 22 + 4 * k) for k in range(min(ncoef, (len(f) - 22) // 4))]
    coefs = coefs or [(256, 0), (512, -256), (0, 0), (192, 64), (240, 0), (460, -208), (392, -232)]
    raw = chunks[b'data']
    out = []
    for b0 in range(0, len(raw) - align + 1, align):
        blk = raw[b0:b0 + align]
        q = 0
        pred = list(blk[q:q + ch]); q += ch
        delta = list(struct.unpack_from('<%dh' % ch, blk, q)); q += 2 * ch
        s1 = list(struct.unpack_from('<%dh' % ch, blk, q)); q += 2 * ch
        s2 = list(struct.unpack_from('<%dh' % ch, blk, q)); q += 2 * ch
        frames = [list(s2), list(s1)]
        nib = []
        for byte in blk[q:]:
            nib += [byte >> 4, byte & 15]
        cur = [[s2[c], s1[c]] for c in range(ch)]
        for i, n in enumerate(nib[:(spb - 2) * ch]):
            c = i % ch
            c1, c2 = coefs[pred[c]] if pred[c] < len(coefs) else coefs[0]
            sn = n - 16 if n & 8 else n
            v = (cur[c][1] * c1 + cur[c][0] * c2) // 256 + sn * delta[c]
            v = max(-32768, min(32767, v))
            cur[c] = [cur[c][1], v]
            delta[c] = max(16, ADAPT[n] * delta[c] // 256)
            if c == ch - 1:
                frames.append([cur[k][1] for k in range(ch)])
            elif ch == 1:
                pass
        for fr in frames:
            out.extend(fr)
    pcm = struct.pack('<%dh' % len(out), *out)
    hdr = b'RIFF' + struct.pack('<I', 36 + len(pcm)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, ch, rate, rate * 2 * ch, 2 * ch, 16)
    return hdr + b'data' + struct.pack('<I', len(pcm)) + pcm, len(out) / ch / rate
