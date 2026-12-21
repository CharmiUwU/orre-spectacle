"""Cross-check the 11g Preview 2 indices used by both campaigns."""
import struct


def need(test, why):
    if not test:
        raise ValueError(why + '. Verify the complete 11g Preview 2 kit.')


def read(f, n):
    data = f.read(n)
    need(len(data) == n, 'Incomplete ' + f.name)
    return data


def venues(file):
    names = []
    with file.open('rb') as f:
        need(read(f, 12) == b'XDSTAGE1' + struct.pack('>I', 53), 'Expected 53 stadiums')
        for i in range(53):
            row = read(f, 96)
            size, rel = struct.unpack_from('>II', row, 56)
            need(32 <= size <= 16 << 20 and rel <= 1 << 20, f'Bad stadium size at {i}')
            start = f.tell()
            length, data, offsets, pubs, exts = struct.unpack('>5I', read(f, 20))
            symbols = 32 + data + 4*offsets + 8*(pubs + exts)
            need(length == size and pubs and symbols < size, f'Bad archive at stadium {i}')
            f.seek(start + symbols)
            need(b'scene_data\0' in read(f, size-symbols), f'No scene at stadium {i}')
            names.append(row[:48].split(b'\0')[0].decode('utf-8'))
            f.seek(start + ((size+31) & ~31) + ((rel+31) & ~31))
        need(len(set(names)) == 53 and f.tell() == file.stat().st_size, 'Incomplete stadium index')
    return names


def trainers(file):
    with file.open('rb') as f:
        need(struct.unpack('<4s5I', read(f, 24)) == (b'ZDNC', 3, 51, 516, 1000, 2), 'Unexpected trainer bank')
        for count in (85, 63):
            n, cm, wrist, elbow = struct.unpack('<IfII', read(f,16))
            need(n == count and 0 < cm < .5 and max(wrist,elbow) < n, 'Unknown trainer rig')
            parents = struct.unpack(f'<{n}i', read(f,n*4))
            need(parents[0] == -1 and all(0 <= parents[j] < j for j in range(1,n)), 'Bad joint order')
        need(parents[-1] == 0 and max(wrist,elbow) < 62, 'Wes rig has changed')
        for i in range(51):
            move, script, clip, poses, ticks = struct.unpack('<5I', read(f,20))
            need(0 < poses <= 516 and (i >= 35 or poses < ticks <= 1000), f'Bad trainer clip {i}')
            if i < 18:
                need(move == 0 and script == 929+i, f'Missing type dance {i}')
            else:
                need(658 <= move <= 728 and 966 <= script <= 1010, f'Missing signature clip {i}')
            f.seek((28*ticks if i < 35 else 0) + 48*poses*(85+63), 1)
        need(f.tell() == file.stat().st_size, 'Incorrect trainer track lengths')


def index(file, magic, column):
    with file.open('rb') as f:
        tag, version, rows, offset = struct.unpack('>4sIII',read(f,16))
        need(tag == magic and version == 1 and 0 < rows <= 8192, f'Invalid {file.name}')
        f.seek(offset)
        return {column(read(f,64)) for _ in range(rows)}


def library(kit):
    mods = kit/'mods'
    arenas = venues(mods/'stadiums/stadiums-6.bin')
    trainers(mods/'z/trainer-z3.bin')
    fx = index(mods/'effects/moves-ptcl-13.bin', b'DMXK', lambda r:r[:32].split(b'\0')[0].decode('ascii'))
    z = index(mods/'effects/zfx-ordinary-4.bin', b'ZFX1', lambda r:int.from_bytes(r[:4],'big'))
    need(len(z) == 114 and len(fx) == 583, 'Incomplete effects')
    maximum = {k for k in fx if k.startswith(('max-','gmax-')) and k.count('-') == 1}
    need(len(maximum) == 52 and 'max-guard' in maximum, 'Missing Max attacks')
    keys = set()
    with (mods/'ordinary/moves-table-13.bin').open('rb') as f:
        tag, version, rows, _ = struct.unpack('>4sIII',read(f,16))
        need((tag,version,rows) == (b'MVFX',2,514), 'Expected 514 ordinary animations')
        for i in range(rows):
            row = read(f,32)
            n, = struct.unpack_from('>H',row)
            frames, hit = struct.unpack_from('>HH',row,20)
            key = f'move-{n}'
            need(355 <= n%10000 <= 920 and n not in keys and row[4:20].rstrip(b'\0') == key.encode(), f'Bad move {n}')
            need(0 < frames <= 3600 and hit <= frames and row[26] <= 3 and row[30] <= 1 and
                 1 <= row[27] <= 7, f'Bad playback timing for {key}')
            need(n+20000 in z if row[27] == 3 else key in fx, f'Missing effect for {key}')
            keys.add(n)
        hides, = struct.unpack('>I', read(f,4))
        end = f.tell() + 8*hides
        need(hides < 100000 and end == f.seek(0,2), 'Bad visibility table')
    need(len({n%10000 for n in keys}) == 494, 'Missing move variants')
    print('Verified 53 stadiums, both trainer rigs, 51 clips, 52 Max keys and 514 animations for 494 moves.')
    return arenas
