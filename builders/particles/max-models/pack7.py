"""pack7.py IN.bin OUT.bin [--no-world] [--no-rim]: dynamax-ptcl-pack-7 from pack 6 (GMAXMOVES), two data fixes:
1. WORLD (DMPL tracks): EFFECTS read every c98 with no anchor before it as an offset in the camera's space (kind 8).
   That is right for the screen sets (zoom lines 100-400 ahead, Snooze's fade 50 ahead, the muzzle flashes, Sand
   Blast's cam_kem01), but not for the sets placed in the battlefield's own frame: Vine Lash's hit at (0 0 -3000) x10,
   One Blow's fist at (500 2300 1000).. and its charge 'temae' (near) (800 1750 3000) / 'oku' (far) (0 1750 -3500),
   Fireball's sky fire at (-1000 1600 1500), Drum Solo's ground at (0 0 -1660): Sword mirrors those by side (z negated
   for side 2), which a camera-space offset would not need, and several lie behind the camera or at its eye (the
   flat green and magenta screens of Vine Lash 169-196). Rule: an offset is the camera's when 25 <= z <= 500 and
   |x|, |y| <= 300; any other is the battlefield's: Sword's side-1 world (user at +z 700, target at -z 700, the
   EFFECTS preview's places), here written as the TARGET's ground frame (kind 5, who 1, point 0: z toward the user,
   the axes of Sword's world for side 1, so the sets' turns hold) with the offset + 700 on z. Move keys only
   (max-*, gmax-*).
2. RIM (MPTC records): Sword's custom program 'fresnel_dorm' (Snooze's dome and bubble: eg772_0861_df_dorm /
   df_bom, eg772_0892_df_dorm / df_bom02, eg772_df_dorm / df_bom) makes the dome clear where it faces the camera and
   solid at its rim: a = sat(A0 (1 - smoothstep(|N.V|; lo, hi))^1 x 0.5) with lo 0, hi 1 (its param 1.0, 0.5). The
   player's fresnel is a = A0 x smoothstep((|N.V| - lo) / (hi - lo)); with lo and hi swapped it is 1 - smoothstep, so
   fresnel_on = 1 and lo/hi swapped; the 0.5 is not a field of the record (alpha is drawn x 1, so these domes are
   twice as solid at the rim as Sword's).
Read only on IN; prints every change. Tracks are 0x1C bytes apart (dmxpack.py's struct), which the player read as 0x20
before build 15 (GMAXMOVES round 2: every set's second and later tracks were misread)."""
import sys, struct, re
args = [a for a in sys.argv[1:] if not a.startswith('--')]
d = bytearray(open(args[0], 'rb').read())
assert d[:4] == b'DMXK'
nk, ko, nt, to, po, ps = struct.unpack_from('>6I', d, 8)
nworld = ncam = 0
# (round 2: Sword's move world has its origin at the TARGET's feet, z toward the user, as Sword's own camera keys
#  (dmh_camera) and the ground tracks: Chi Strike's hand ends at (0 5 5) on the target; One Blow's fist circles the user
#  at z ~1400. The preview's centred world (+700) was a guess: ZSHIFT 0; --z700 restores it)
ZSHIFT = 700.0 if '--z700' in sys.argv else 0.0
if '--no-world' not in sys.argv:
    assert d[po:po + 4] == b'DMPL' and struct.unpack_from('>I', d, po + 4)[0] == 2
    npk, pko = struct.unpack_from('>II', d, po + 8)
    for i in range(npk):
        k = po + pko + 0x30 * i
        key = bytes(d[k:k + 32]).split(b'\0')[0].decode()
        ns, so = struct.unpack_from('>II', d, k + 32)
        move = key.startswith(('max-', 'gmax-'))
        for j in range(ns):
            s = po + so + 0x50 * j
            pk = bytes(d[s:s + 48]).split(b'\0')[0].decode()
            ntr = d[s + 0x38]
            tro, = struct.unpack_from(">I", d, s + 0x3C)
            for t in range(ntr):
                tr = po + tro + 0x1C * t   # (the packer's '>hhBBBBfffhBBB3x': 0x1C a track, not the 0x20 its docstring says)
                if d[tr + 4] != 8: continue
                x, y, z = struct.unpack_from('>fff', d, tr + 8)
                if 25 <= z <= 500 and abs(x) <= 300 and abs(y) <= 300:
                    ncam += 1; continue
                if not move:
                    print('left (not a move):', key, pk, (x, y, z)); continue
                d[tr + 4] = 5; d[tr + 5] = 0; d[tr + 6] = 1; d[tr + 7] = 0
                struct.pack_into('>fff', d, tr + 8, x, y, z + ZSHIFT)
                nworld += 1
                print('world:', key, pk, 'frame', struct.unpack_from('>h', d, tr)[0], (x, y, z), '-> target ground', (x, y, z + ZSHIFT))
    print(nworld, 'tracks to the battlefield,', ncam, 'kept in the camera')
# 3. FAINT SMOKE: pack 6 gave the faint's third eg_down_finish_exp01 burst its full life again (end 117 -> 218); from
#    eg_down_cam_04's cut (117) that shot then looks from inside the burst (Sword's erosion program, which thins the
#    smoke, is not drawn): a yellow wall to ~148. Back to GAME's cut at 117 (pack 5's value).
if '--no-faint' not in sys.argv:
    npk, pko = struct.unpack_from('>II', d, po + 8)
    nf = 0
    for i in range(npk):
        k = po + pko + 0x30 * i
        key = bytes(d[k:k + 32]).split(b'\0')[0].decode()
        if key != 'return-faint': continue
        ns, so = struct.unpack_from('>II', d, k + 32)
        for j in range(ns):
            s0 = po + so + 0x50 * j
            pk = bytes(d[s0:s0 + 48]).split(b'\0')[0].decode()
            st, en = struct.unpack_from('>hh', d, s0 + 0x30)
            if pk == 'eg_down_finish_exp01' and en == 218:
                struct.pack_into('>h', d, s0 + 0x32, 117); nf += 1
                print('faint:', pk, 'start', st, 'end 218 -> 117')
    print(nf, 'faint sets')
RIM = {('eg772_0861_df_dorm', 'fresnel_dorm'), ('eg772_0861_df_bom', 'fresnel_dorm'), ('eg772_0892_df_bom02', 'fresnel_dorm'),
       ('eg772_0892_df_dorm', 'fresnel_dorm'), ('eg772_df_bom', 'fresnel_dorm'), ('eg772_df_dorm', 'fresnel_dorm')}
n = 0
if '--no-rim' not in sys.argv:
    for mo in re.finditer(b'MPTC', bytes(d)):
        o = mo.start()
        B = lambda x: struct.unpack_from('>I', d, o + x)[0]
        if B(4) != 2: continue
        nset, soff, eoff, rs = B(8), B(12), B(20), B(40)
        if rs != 0xBE0 or nset > 4096: continue
        for i in range(nset):
            s = o + soff + 0x40 * i
            name = bytes(d[s:s + 48]).split(b'\0')[0].decode('latin1')
            fe, ne = struct.unpack_from('>HH', d, s + 0x30)
            for k in range(fe, fe + ne):
                r = o + eoff + rs * k
                en = bytes(d[r:r + 32]).split(b'\0')[0].decode('latin1')
                if (name, en) not in RIM or d[r + 0x9E]: continue
                lo, hi = struct.unpack_from('>ff', d, r + 0x2CC)
                d[r + 0x9E] = 1
                struct.pack_into('>ff', d, r + 0x2CC, hi, lo)
                n += 1
    print(n, 'rim records')
open(args[1], 'wb').write(d)
