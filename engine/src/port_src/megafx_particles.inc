/* ---- version 5: the 3DS's particles (megafx_core.inc includes this) ----
 * The particles of the 3DS's scripts (its eft emitter sets, GARC /a/0/8/7), baked by the PARTICLES job into an 'MPTC'
 * file (megafx2/particles/SPEC.md) that scripts/3ds2pkx/megafx.py puts in the effect file (header +0x34). Each emitter
 * set the script starts (32) is a "particle run" of the timeline: events MFX_EV_PSET (start, its frames: a the run, b
 * the mode, c the node, v[0] the set), MFX_EV_PPLACE (35/36: its place, cm in the Pokemon's frame, or the camera's
 * for mode 1), MFX_EV_PSCALE (39: its size, reached over the record's frames), MFX_EV_PTURN (3a: degrees, x then y
 * then z), MFX_EV_PSTOP (33: no more particles; those alive live on). The particles live in 30ths of a second as the
 * 3DS's (megafx2/particles/tools/play.py, the reference player this follows line by line); each is one quad, drawn
 * with the 3DS's colours, blend and depth test after the effect's parts. Their memory is the host's
 * (colo_megafx_work: host/gen6_mega.inc), not the game's heap. */
enum { MFX_EV_PSET = 12, MFX_EV_PPLACE, MFX_EV_PSCALE, MFX_EV_PTURN, MFX_EV_PSTOP };
#ifdef MFX_Z
/* XD's Z scripts can have many short one-shot sets. Each distinct timeline id
 * keeps its clock, including past its stop, until the sequence is released. */
#define MFX_PRUNS 64
#define MFX_PEMIT 32
#define MFX_POOL 3072
#define MFX_PARTICLE_RUNS (MFX_RUNS + 1)
#else
#define MFX_PARTICLE_RUNS MFX_RUNS
#define MFX_PRUNS 16          /* particle runs of one effect at once (the scripts start 13 at most) */
#define MFX_PEMIT 12          /* emitters of a set (11 at most) */
#define MFX_POOL 1024         /* particles alive at once (the scripts reach 217 for one effect) */
#endif
#define MPTC 0x4D505443u

typedef struct {
    s32 time, next;           /* its frame (30ths), the next it emits on */
    f32 acc, fade;            /* particles owed; alpha left after a stop */
    u32 dirn, rng;            /* equal-step shapes' count; its random numbers */
} MfxEm;
typedef struct {
    u8 on, emitting, set, pad;
    s32 steps;                /* 30ths stepped */
    MfxEm em[MFX_PEMIT];
} MfxPRun;
typedef struct {
    f32 pos[3], vel[3], rot[3], rotv[3];
    f32 size_r, phase;
    f32 uv[2][5];             /* per texture slot: scroll u, v, scale u, v, turn */
    s16 age, life;
    u8 alive, run, prun, em;
    u8 pick[2], cell[2];
} MfxP;
typedef struct {
    MfxPRun prun[MFX_PARTICLE_RUNS][MFX_PRUNS];
    MfxP pool[MFX_POOL];
} MfxPWork;

extern u8* colo_megafx_work(u32 size);   /* host/gen6_mega.inc: zeroed memory of the port's own, kept */

static u8* mfx_ptc(u8* file)
{
    u8* p;
    if (MU32(file, 4) < 5 || !MU32(file, 0x34)) return 0;
    p = file + MU32(file, 0x34);
    return MU32(p, 0) == MPTC && MU32(p, 4) == 1 ? p : 0;
}
static MfxPWork* mfx_pwork(void) { return (MfxPWork*)colo_megafx_work(sizeof(MfxPWork)); }
static u8* mfx_pset(u8* ptc, u32 set) { return ptc + MU32(ptc, 0x0C) + 0x40 * set; }
static u8* mfx_pemitter(u8* ptc, u8* set, u32 k) { return ptc + MU32(ptc, 0x14) + 0x400 * (MU16(set, 4) + k); }

/* ---- small maths ---- */
static f32 mfx_rand(MfxEm* m) { m->rng = m->rng * 1664525u + 1013904223u; return (f32)(m->rng >> 8) * (1.0f / 16777216.0f); }
static f32 mfx_rand2(MfxEm* m) { return mfx_rand(m) * 2.0f - 1.0f; }
static s32 mfx_randn(MfxEm* m, s32 n) { s32 k = n > 0 ? (s32)(mfx_rand(m) * (f32)n) : 0; return k >= n ? n - 1 : k; }
static f32 mfx_len(const f32* v) { return mfx_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static void mfx_norm(f32* v)
{
    f32 l = mfx_len(v);
    if (l > 1e-9f) { v[0] /= l; v[1] /= l; v[2] /= l; } else { v[0] = v[1] = v[2] = 0.0f; }
}
static void mfx_cross(const f32* a, const f32* b, f32* o)
{
    f32 t[3];
    t[0] = a[1] * b[2] - a[2] * b[1]; t[1] = a[2] * b[0] - a[0] * b[2]; t[2] = a[0] * b[1] - a[1] * b[0];
    o[0] = t[0]; o[1] = t[1]; o[2] = t[2];
}
/* v turned about a unit axis by an angle given by its cosine and sine */
static void mfx_turn_axis(f32* v, const f32* axis, f32 c, f32 s)
{
    f32 x[3], d = axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2];
    u32 k;
    mfx_cross(axis, v, x);
    for (k = 0; k < 3; k++) v[k] = v[k] * c + x[k] * s + axis[k] * d * (1.0f - c);
}
/* +Y turned to the unit d (n with it) */
static void mfx_y_to(f32* n, const f32* d)
{
    f32 axis[3], up[3] = { 0.0f, 1.0f, 0.0f };
    if (d[1] > 0.999f) return;
    if (d[1] < -0.999f) { n[1] = -n[1]; n[2] = -n[2]; return; }
    mfx_cross(up, d, axis);
    mfx_norm(axis);
    mfx_turn_axis(n, axis, d[1], mfx_sqrt(1.0f - d[1] * d[1]));
}
/* 3x3 turn, x then y then z (R = Rz Ry Rx) */
static void mfx_rot_xyz(const f32* r, f32 m[3][3])
{
    f32 sx, cx, sy, cy, sz, cz;
    mfx_sincos(r[0], &sx, &cx); mfx_sincos(r[1], &sy, &cy); mfx_sincos(r[2], &sz, &cz);
    m[0][0] = cy * cz; m[0][1] = sx * sy * cz - cx * sz; m[0][2] = cx * sy * cz + sx * sz;
    m[1][0] = cy * sz; m[1][1] = sx * sy * sz + cx * cz; m[1][2] = cx * sy * sz - sx * cz;
    m[2][0] = -sy;     m[2][1] = sx * cy;                m[2][2] = cx * cy;
}
static void mfx_apply3(f32 m[3][3], const f32* v, f32* o)
{
    f32 t[3];
    u32 k;
    for (k = 0; k < 3; k++) t[k] = m[k][0] * v[0] + m[k][1] * v[1] + m[k][2] * v[2];
    o[0] = t[0]; o[1] = t[1]; o[2] = t[2];
}
static void mfx_mul3(f32 a[3][3], f32 b[3][3], f32 o[3][3])
{
    f32 t[3][3];
    u32 i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) o[i][j] = t[i][j];
}
static f32 mfx_cbrt(f32 x)
{
    f32 y = x > 1.0f ? x : 1.0f;
    u32 k;
    if (x <= 0.0f) return 0.0f;
    for (k = 0; k < 20; k++) y = y - (y * y * y - x) / (3.0f * y * y);
    return y;
}

/* an emitter's key-frame curve on a target (SPEC 2: only 1538 has them), or its own value */
static f32 mfx_pkey(u8* ptc, u8* e, const MfxEm* m, u32 target, f32 dflt)
{
    u32 n = MU32(e, 0x1E8), i, k;
    u8* c = MU32(e, 0x1EC) ? ptc + MU32(e, 0x1EC) : 0;
    for (i = 0; c && i < n; i++) {
        u32 nk = MU32(c, 12);
        if (MU32(c, 0) == target && nk) {
            u8* ks = c + 16;
            f32 t = (f32)m->time, last = MF32(ks, 8 * (nk - 1));
            if (MU32(c, 8) && last > 0.0f) { s32 q = (s32)(t / last); t -= (f32)q * last; }
            if (t <= MF32(ks, 0)) return MF32(ks, 4);
            for (k = 0; k + 1 < nk; k++) {
                f32 f0 = MF32(ks, 8 * k), v0 = MF32(ks, 8 * k + 4), f1 = MF32(ks, 8 * k + 8), v1 = MF32(ks, 8 * k + 12);
                if (t <= f1) {
                    f32 u = f1 > f0 ? (t - f0) / (f1 - f0) : 1.0f;
                    if (MU32(c, 4) == 1) u = u * u * (3.0f - 2.0f * u);
                    return v0 + (v1 - v0) * u;
                }
            }
            return MF32(ks, 8 * (nk - 1) + 4);
        }
        c += 16 + 8 * nk;
    }
    return dflt;
}

/* ---- simulation (play.py Emitter) ---- */
static void mfx_birth(u8* e, MfxEm* m, f32* p, f32* n)
{
    u32 vt = MU8(e, 0x23), k;
    f32 start = MF32(e, 0x98), sweep = MF32(e, 0x9C), cal = MF32(e, 0xA0), s, c, a, y, r, kk = 1.0f;
    s32 haven = 1;
    if (MU8(e, 0x29) & 4) start = mfx_rand(m) * 6.2831853f;
    p[0] = p[1] = p[2] = 0.0f;
    if (vt == 0) haven = 0;
    else if (vt >= 1 && vt <= 3) {
        if (vt == 2) {
            s32 cnt = (s32)(MF32(e, 0x40) + 0.5f);
            if (cnt < 1) cnt = 1;
            a = start + sweep * (f32)(m->dirn % (u32)cnt) / (f32)cnt;
            m->dirn++;
        } else a = start + mfx_rand(m) * sweep;
        if (vt == 3) kk = mfx_sqrt(cal * cal + mfx_rand(m) * (1.0f - cal * cal));
        mfx_sincos(a, &s, &c);
        n[0] = s; n[1] = 0.0f; n[2] = c;
        p[0] = s * MF32(e, 0x8C) * kk; p[2] = c * MF32(e, 0x94) * kk;
    } else if (vt >= 4 && vt <= 7) {
        if (vt == 5 || vt == 6) {
            u32 cnt = vt == 5 ? 8 : 64, j = m->dirn % cnt;
            m->dirn++;
            y = 1.0f - 2.0f * ((f32)j + 0.5f) / (f32)cnt;
            r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
            mfx_sincos((f32)j * 2.399963229728653f, &s, &c);
            n[0] = r * s; n[1] = y; n[2] = r * c;
        } else {
            f32 cl, sl, d[3];
            mfx_sincos(MF32(e, 0xA4), &sl, &cl);
            y = cl + mfx_rand(m) * (1.0f - cl);
            r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
            mfx_sincos(start + mfx_rand(m) * sweep, &s, &c);
            n[0] = r * s; n[1] = y; n[2] = r * c;
            d[0] = MF32(e, 0xA8); d[1] = MF32(e, 0xAC); d[2] = MF32(e, 0xB0);
            mfx_y_to(n, d);
        }
        if (vt == 7 && cal < 1.0f) kk = mfx_cbrt(cal + mfx_rand(m) * (1.0f - cal));
        for (k = 0; k < 3; k++) p[k] = n[k] * MF32(e, 0x8C + 4 * k) * kk;
    } else if (vt == 8 || vt == 9) {
        mfx_sincos(start + mfx_rand(m) * sweep, &s, &c);
        n[0] = s; n[1] = 0.0f; n[2] = c;
        kk = vt == 8 ? 1.0f : mfx_sqrt(mfx_rand(m));
        p[0] = s * MF32(e, 0x8C) * kk; p[1] = mfx_rand2(m) * MF32(e, 0x90); p[2] = c * MF32(e, 0x94) * kk;
    } else if (vt == 10 || vt == 11) {
        for (k = 0; k < 3; k++) p[k] = mfx_rand2(m) * MF32(e, 0x8C + 4 * k);
        haven = 0;
    } else if (vt == 12 || vt == 13) {
        p[0] = mfx_rand2(m) * MF32(e, 0x8C);
        haven = 0;
    } else {
        p[0] = mfx_rand2(m) * MF32(e, 0x8C); p[2] = mfx_rand2(m) * MF32(e, 0x94);
        haven = 0;
    }
    for (k = 0; k < 3; k++) p[k] *= MF32(e, 0xB4 + 4 * k);
    if (!haven) {
        if (mfx_len(p) > 1e-6f) { n[0] = p[0]; n[1] = p[1]; n[2] = p[2]; mfx_norm(n); }
        else {
            y = mfx_rand2(m);
            r = mfx_sqrt(1.0f - y * y);
            mfx_sincos(mfx_rand(m) * 6.2831853f, &s, &c);
            n[0] = r * c; n[1] = y; n[2] = r * s;
        }
    }
}

static void mfx_emit(u8* ptc, u8* e, MfxEm* m, MfxP* pool, u32 run, u32 prun, u32 em)
{
    MfxP* p = 0;
    f32 pos[3], n[3], vel[3], dv, s, c;
    u32 i, k, t;
    static const u8 mask[5][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 1 } };
    u32 rt = MU8(e, 0x21);
    for (i = 0; i < MFX_POOL; i++) if (!pool[i].alive) { p = &pool[i]; break; }
    if (!p) return;
    mfx_birth(e, m, pos, n);
    dv = mfx_pkey(ptc, e, m, 15, 1.0f) * MF32(e, 0xC0);
    for (k = 0; k < 3; k++) vel[k] = n[k] * dv;
    dv = mfx_pkey(ptc, e, m, 16, MF32(e, 0xC4));
    if (dv != 0.0f) {
        f32 d[3];
        d[0] = MF32(e, 0xC8); d[1] = MF32(e, 0xCC); d[2] = MF32(e, 0xD0);
        if (mfx_len(d) > 1e-6f) mfx_norm(d); else { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }
        if (MF32(e, 0xD4) > 0.0f) {   /* a cone round it (degrees) */
            f32 ca, sa, y, r, cn[3];
            mfx_sincos(MF32(e, 0xD4) * 0.017453293f, &sa, &ca);
            y = ca + mfx_rand(m) * (1.0f - ca);
            r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
            mfx_sincos(mfx_rand(m) * 6.2831853f, &s, &c);
            cn[0] = r * s; cn[1] = y; cn[2] = r * c;
            mfx_y_to(cn, d);
            d[0] = cn[0]; d[1] = cn[1]; d[2] = cn[2];
        }
        for (k = 0; k < 3; k++) vel[k] += d[k] * dv;
    }
    if (MF32(e, 0xD8) != 0.0f) { f32 q = 1.0f - mfx_rand(m) * MF32(e, 0xD8); for (k = 0; k < 3; k++) vel[k] *= q; }
    for (k = 0; k < 3; k++) vel[k] += mfx_rand2(m) * MF32(e, 0xDC + 4 * k);
    if (MF32(e, 0xE8) != 0.0f) {
        f32 xz[3];
        xz[0] = pos[0]; xz[1] = 0.0f; xz[2] = pos[2];
        mfx_norm(xz);
        for (k = 0; k < 3; k++) vel[k] += xz[k] * MF32(e, 0xE8);
    }
    if (MF32(e, 0x1E4) != 0.0f) { f32 q = 1.0f + mfx_rand2(m) * MF32(e, 0x1E4); for (k = 0; k < 3; k++) vel[k] *= q; }
    if (MF32(e, 0xEC) != 0.0f) {
        f32 y = mfx_rand2(m), r = mfx_sqrt(1.0f - y * y), q;
        mfx_sincos(mfx_rand(m) * 6.2831853f, &s, &c);
        q = MF32(e, 0xEC) * mfx_rand(m);
        pos[0] += r * c * q; pos[1] += y * q; pos[2] += r * s * q;
    }
    for (k = 0; k < 3; k++) { p->pos[k] = pos[k]; p->vel[k] = vel[k]; }
    p->age = 0;
    {
        s32 life = (s32)mfx_pkey(ptc, e, m, 1, (f32)(s32)MU32(e, 0x44));
        life -= (s32)MU32(e, 0x48) > 0 ? mfx_randn(m, (s32)MU32(e, 0x48)) : 0;
        p->life = (s16)(life < 1 ? 1 : life > 30000 ? 30000 : life);
    }
    if (rt > 4) rt = 0;
    for (k = 0; k < 3; k++) {
        p->rot[k] = mask[rt][k] ? MF32(e, 0x200 + 4 * k) + mfx_rand(m) * MF32(e, 0x20C + 4 * k) : 0.0f;
        p->rotv[k] = mask[rt][k] ? MF32(e, 0x218 + 4 * k) + mfx_rand(m) * MF32(e, 0x224 + 4 * k) : 0.0f;
    }
    p->size_r = 1.0f - mfx_rand(m) * MF32(e, 0x108);
    p->pick[0] = (u8)mfx_randn(m, 3); p->pick[1] = (u8)mfx_randn(m, 3);
    for (t = 0; t < 2; t++) {
        u8* sl = e + 0x240 + 0x40 * t;
        u32 cells = (u32)MU8(sl, 0) * MU8(sl, 1);
        p->cell[t] = (u8)mfx_randn(m, (s32)(cells ? cells : 1));
    }
    for (t = 0; t < 2; t++) {
        u8* u = e + 0x348 + 0x30 * t;
        p->uv[t][0] = MF32(u, 0) + mfx_rand2(m) * MF32(u, 8);
        p->uv[t][1] = MF32(u, 4) + mfx_rand2(m) * MF32(u, 12);
        p->uv[t][2] = MF32(u, 16) + mfx_rand2(m) * MF32(u, 24);
        p->uv[t][3] = MF32(u, 20) + mfx_rand2(m) * MF32(u, 28);
        p->uv[t][4] = MF32(u, 32) + mfx_rand2(m) * MF32(u, 36);
    }
    p->phase = (MU32(e, 0x3DC) & 1) ? mfx_rand(m) : 0.0f;
    p->run = (u8)run; p->prun = (u8)prun; p->em = (u8)em;
    p->alive = 1;
}

/* one 30th of a second of an emitter and its particles */
static void mfx_pstep(u8* ptc, u8* e, MfxEm* m, MfxP* pool, u32 run, u32 prun, u32 em, u32 emitting)
{
    u32 i, k;
    if (emitting && m->time >= m->next && m->time <= (s32)MU32(e, 0x34) && m->time >= (s32)MU32(e, 0x30)) {
        s32 n, step = (s32)MU32(e, 0x38);
        m->acc += mfx_pkey(ptc, e, m, 0, MF32(e, 0x40));
        n = (s32)m->acc;
        m->acc -= (f32)n;
        while (n-- > 0) mfx_emit(ptc, e, m, pool, run, prun, em);
        step += (s32)MU32(e, 0x3C) > 0 ? mfx_randn(m, (s32)MU32(e, 0x3C)) : 0;
        m->next = step ? m->time + (step + (MU32(e, 0x38) == 0 ? 1 : 0) > 1 ? step + (MU32(e, 0x38) == 0 ? 1 : 0) : 1) : m->time + 1;
    }
    if (!emitting && MF32(e, 0x4C) > 0.0f) { m->fade -= MF32(e, 0x4C); if (m->fade < 0.0f) m->fade = 0.0f; }
    for (i = 0; i < MFX_POOL; i++) {
        MfxP* p = &pool[i];
        u32 field = MU32(e, 0x1F0);
        if (!p->alive || p->run != run || p->prun != prun || p->em != em) continue;
        if (++p->age >= p->life) { p->alive = 0; continue; }
        for (k = 0; k < 3; k++) { p->vel[k] += MF32(e, 0xF0 + 4 * k); p->vel[k] *= MF32(e, 0xFC); }
        if ((field & 1) && (s32)MU32(e, 0x3A8) > 0 && p->age % (s32)MU32(e, 0x3A8) == 0)
            for (k = 0; k < 3; k++) p->vel[k] += mfx_rand2(m) * MF32(e, 0x3AC + 4 * k);
        for (k = 0; k < 3; k++) p->pos[k] += p->vel[k];
        if (field & 4) {
            f32 ax[3] = { 0.0f, 0.0f, 0.0f }, s, c, out = MF32(e, 0x3C0);
            u32 a = MU32(e, 0x3BC);
            ax[a < 3 ? a : 1] = 1.0f;
            mfx_sincos(MF32(e, 0x3B8), &s, &c);
            mfx_turn_axis(p->pos, ax, c, s);
            if (out != 0.0f) {
                f32 xz[3];
                xz[0] = p->pos[0]; xz[1] = 0.0f; xz[2] = p->pos[2];
                mfx_norm(xz);
                for (k = 0; k < 3; k++) p->pos[k] += xz[k] * out;
            }
        }
        if (field & 0x10)
            for (k = 0; k < 3; k++) p->pos[k] += (MF32(e, 0x3C4 + 4 * k) - p->pos[k]) * MF32(e, 0x3D0);
        for (k = 0; k < 3; k++) { p->rot[k] += p->rotv[k]; p->rotv[k] *= MF32(e, 0x230); }
    }
    m->time++;
}

/* a run's particle runs, stepped to its frame: started, stopped and ended as the script has them */
static void mfx_particles_update(u8* file, MfxRun* r, u32 run)
{
    u8* ptc = mfx_ptc(file);
    MfxPWork* w;
    u32 i, ne, k;
    if (!ptc || !r->tl || !(w = mfx_pwork())) return;
    ne = MU16(r->tl, 2);
    for (i = 0; i < ne; i++) {
        u8* ev = mfx_event(file, r->tl, i);
        u32 id = MU8(ev, 5);
        s32 first = MU16(ev, 0), last = MU16(ev, 2), want;
        MfxPRun* pr;
        u8* set;
        if (MU8(ev, 4) != MFX_EV_PSET || id >= MFX_PRUNS) continue;
        pr = &w->prun[run][id];
        if (r->frame < first) continue;
        if (r->frame > last + 1) {
            if (pr->on) {
                for (k = 0; k < MFX_POOL; k++) if (w->pool[k].alive && w->pool[k].run == run && w->pool[k].prun == id) w->pool[k].alive = 0;
                pr->on = 0;
            }
            continue;
        }
        if (!pr->on && !pr->steps) {
            u32 s = (u32)MF32(ev, MFX_EV_V);
            if (s >= MU32(ptc, 8)) continue;
            pr->on = 1; pr->emitting = 1; pr->set = (u8)s; pr->steps = 0;
            for (k = 0; k < MFX_PEMIT; k++) {
                MfxEm* m = &pr->em[k];
                m->time = 0; m->acc = 0.0f; m->fade = 1.0f; m->dirn = 0;
                m->rng = 0x9E3779B9u ^ (u32)(first * 31 + id * 977 + k * 7919 + run * 104729);
                m->next = 0;
            }
        }
        if (!pr->on) continue;
        set = mfx_pset(ptc, pr->set);
        want = (r->frame - first) / 2 + 1;   /* (stepped once the frame it starts on: play.py draws then steps) */
        while (pr->steps < want) {
            u32 n = MU16(set, 6), j;
            {   /* (33: no more particles from this frame) */
                u32 q;
                for (q = 0; q < ne; q++) {
                    u8* sv = mfx_event(file, r->tl, q);
                    if (MU8(sv, 4) == MFX_EV_PSTOP && MU8(sv, 5) == id && first + 2 * pr->steps >= (s32)MU16(sv, 0)) pr->emitting = 0;
                }
            }
            for (j = 0; j < n && j < MFX_PEMIT; j++)
                mfx_pstep(ptc, mfx_pemitter(ptc, set, j), &pr->em[j], w->pool, run, id, j, pr->emitting);
            pr->steps++;
        }
    }
}
static void mfx_particles_end(u32 run)
{
    u8* file = colo_megafx_file();
    MfxPWork* w;
    u32 k;
    if (!file || MU32(file, 4) < 5 || !MU32(file, 0x34)) return;   /* (a file without particles: no memory for them) */
    w = mfx_pwork();
    if (!w) return;
    for (k = 0; k < MFX_POOL; k++) if (w->pool[k].run == run) w->pool[k].alive = 0;
    for (k = 0; k < MFX_PRUNS; k++) { w->prun[run][k].on = 0; w->prun[run][k].steps = 0; }
}

/* ---- the look of a particle (play.py particle_look, uv_quad) ---- */
static void mfx_key3(u8* e, u32 keys, u32 sec, u32 n, f32 t, f32* out)
{
    f32 s1 = (f32)(s32)MU32(e, sec) / 100.0f, s2 = (f32)(s32)MU32(e, sec + 4) / 100.0f, u;
    u32 k;
    for (k = 0; k < n; k++) {
        f32 k0 = MF32(e, keys + 4 * k), k1 = MF32(e, keys + 4 * (n + k)), k2 = MF32(e, keys + 4 * (2 * n + k));
        if (t < s1) { u = s1 > 0.0f ? t / s1 : 1.0f; out[k] = k0 + (k1 - k0) * u; }
        else if (t < s2) out[k] = k1;
        else { u = s2 < 1.0f ? (t - s2) / (1.0f - s2) : 1.0f; out[k] = k1 + (k2 - k1) * u; }
    }
}
static void mfx_colour3(u8* e, u32 c, f32 t, f32* out)
{
    f32 s0 = (f32)(s32)MU32(e, 0x1A4 + 12 * c) / 100.0f, s1 = (f32)(s32)MU32(e, 0x1A8 + 12 * c) / 100.0f;
    f32 s2 = (f32)(s32)MU32(e, 0x1AC + 12 * c) / 100.0f, u;
    u32 k, b = 0x144 + 48 * c;
    for (k = 0; k < 3; k++) {
        f32 k0 = MF32(e, b + 4 * k), k1 = MF32(e, b + 16 + 4 * k), k2 = MF32(e, b + 32 + 4 * k);
        if (t <= s0) out[k] = k0;
        else if (t <= s1) { u = (t - s0) / (s1 - s0 > 1e-6f ? s1 - s0 : 1e-6f); out[k] = k0 + (k1 - k0) * u; }
        else if (t <= s2) { u = (t - s1) / (s2 - s1 > 1e-6f ? s2 - s1 : 1e-6f); out[k] = k1 + (k2 - k1) * u; }
        else out[k] = k2;
    }
}
static void mfx_plook(u8* ptc, u8* e, MfxEm* m, MfxP* p, f32* w, f32* h, f32* alpha, f32 cols[2][3])
{
    f32 t = (f32)p->age / (f32)p->life, sk[2], a[1];
    u32 k, c;
    mfx_key3(e, 0x10C, 0x124, 2, t, sk);
    *w = MF32(e, 0x100) * sk[0] * p->size_r * mfx_pkey(ptc, e, m, 17, 1.0f);
    *h = MF32(e, 0x104) * sk[1] * p->size_r * mfx_pkey(ptc, e, m, 18, 1.0f);
    mfx_key3(e, 0x12C, 0x138, 1, t, a);
    if ((MU32(e, 0x1F0) & 0x100) && MF32(e, 0x3D8) > 0.0f) {
        f32 s, cs, q;
        mfx_sincos(6.2831853f * ((f32)p->age * MF32(e, 0x3D8) / 256.0f + p->phase), &s, &cs);
        q = 1.0f - MF32(e, 0x3D4) * (0.5f - 0.5f * cs);
        if (MU32(e, 0x3DC) & 2) a[0] *= q;
        if (MU32(e, 0x3DC) & 4) { *w *= q; *h *= q; }
    }
    for (c = 0; c < 2; c++) {
        u32 ct = MU8(e, 0x140 + c);
        f32 col[3];
        if (ct == 1) for (k = 0; k < 3; k++) col[k] = MF32(e, 0x144 + 48 * c + 16 * p->pick[c] + 4 * k);
        else if (ct == 2) {
            s32 rep = (s32)MU32(e, 0x1BC + 4 * c);
            f32 tt = t;
            if (rep > 1) { tt = t * (f32)rep; tt -= (f32)(s32)tt; }
            mfx_colour3(e, c, tt, col);
        } else for (k = 0; k < 3; k++) col[k] = MF32(e, 0x144 + 48 * c + 4 * k);
        for (k = 0; k < 3; k++) {
            f32 v = col[k] * MF32(e, 0x1C8 + 12 * c + 4 * k) * MF32(e, 0x1C4) * mfx_pkey(ptc, e, m, (c ? 19 : 11) + k, 1.0f);
            cols[c][k] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
        }
    }
    a[0] *= MF32(e, 0x1E0) * mfx_pkey(ptc, e, m, 14, 1.0f) * m->fade;
    *alpha = a[0] < 0.0f ? 0.0f : a[0] > 1.0f ? 1.0f : a[0];
}
static void mfx_puv(u8* e, MfxP* p, u32 slot, f32 uv[4][2])
{
    u8* s = e + 0x240 + 0x40 * slot;
    f32 su = MF32(s, 8), sv = MF32(s, 12), ou, ov, sc[2], scale[2], rot, cs, sn;
    u32 dx = MU8(s, 0) ? MU8(s, 0) : 1, dy = MU8(s, 1) ? MU8(s, 1) : 1, pm = MU8(s, 2), cnt = MU8(s, 3) ? MU8(s, 3) : 1;
    u32 per = MU16(s, 4) ? MU16(s, 4) : 1, cell = 0, an = MU8(s, 7), k;
    static const f32 corner[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
    if (cnt > 16) cnt = 16;
    if (pm == 1) { u32 q = (u32)((f32)p->age / (f32)p->life * (f32)cnt); cell = MU8(s, 0x2C + (q < cnt ? q : cnt - 1)); }
    else if (pm == 2) cell = MU8(s, 0x2C + ((u32)p->age / per) % cnt);
    else if (pm == 4) { u32 q = (u32)p->age / per; cell = MU8(s, 0x2C + (q < cnt ? q : cnt - 1)); }
    else if (pm == 3) { u32 lim = dx * dy; if (cnt > 1 && cnt < lim) lim = cnt; cell = p->cell[slot] % (lim ? lim : 1); }
    ou = (f32)(cell % dx) / (f32)dx; ov = (f32)(cell / dx) / (f32)dy;
    sc[0] = p->uv[slot][0]; sc[1] = p->uv[slot][1];
    scale[0] = p->uv[slot][2]; scale[1] = p->uv[slot][3];
    rot = p->uv[slot][4];
    if (an == 1 || an == 4) { sc[0] += MF32(s, 0x10) * p->age; sc[1] += MF32(s, 0x14) * p->age; }
    if (an == 2 || an == 4) { scale[0] += MF32(s, 0x18) * p->age; scale[1] += MF32(s, 0x1C) * p->age; }
    if (an == 3 || an == 4) rot += MF32(s, 0x20) * p->age;
    mfx_sincos(rot, &sn, &cs);
    for (k = 0; k < 4; k++) {
        f32 u = (corner[k][0] - 0.5f) * su * scale[0], v = (corner[k][1] - 0.5f) * sv * scale[1], x = u * cs - v * sn, y = u * sn + v * cs;
        uv[k][0] = x + 0.5f * su + sc[0] + ou;
        uv[k][1] = y + 0.5f * sv + sc[1] + ov;
    }
}

/* ---- drawing ---- */
static u8 mfx_u8(f32 x) { return (u8)(x <= 0.0f ? 0 : x >= 1.0f ? 255 : (u32)(x * 255.0f + 0.5f)); }

/* an emitter's state: its textures, colours (SPEC 3.6 in GX stages), blend and depth test */
static void mfx_pmaterial(u8* ptc, u8* e, u32 ring)
{
    MfxTexObj obj;
    u32 t, st = 0, ntex = 0, cc = MU16(e, 0x2E), am = MU8(e, 0x28), blend = MU8(e, 0x24);
    u32 swap = (am & 2) ? 3 : 0;
    for (t = 0; t < 2; t++) {
        s16 ti = (s16)MU16(e, 0x2A + 2 * t);
        u8* sl = e + 0x240 + 0x40 * t;
        u8* tex;
        if (ti < 0 || (u32)ti >= MU32(ptc, 0x18)) continue;
        tex = ptc + MU32(ptc, 0x1C) + 16 * (u32)ti;
        GXInitTexObj(&obj, ptc + MU32(tex, 12), MU16(tex, 0), MU16(tex, 2), MU32(tex, 4), MU8(sl, 0x24), MU8(sl, 0x25), 0);
        GXInitTexObjLOD(&obj, MU8(sl, 0x27) ? 0 : 1, MU8(sl, 0x27) ? 0 : 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
        GXLoadTexObj(&obj, ntex);
        GXSetTexCoordGen2(ntex, 1, 4 + t, 60, 0, 125);
        ntex++;
    }
    GXSetNumTexGens((u8)ntex);
    /* stage 0: texture 0's colour and alpha */
    if (ntex >= 1) {
        GXSetTevOrder(st, 0, 0, 4);
        /* The Primal rings are a mirrored quadrant in IA8 intensity.
         * Alpha in both the ring and its animated noise is solid white.
         * Use the ring itself as coverage and keep the moving colour. */
        GXSetTevSwapMode(st, 0, ring ? 3 : swap);
        GXSetTevColorIn(st, 15, 15, 15, 8);
        GXSetTevAlphaIn(st, 7, 7, 7, 4);
    } else {
        GXSetTevOrder(st, 0xFF, 0xFF, 4);
        GXSetTevSwapMode(st, 0, 0);
        GXSetTevKAlphaSel(st, 0);   /* (GX_TEV_KASEL_1) */
        GXSetTevColorIn(st, 15, 15, 15, 12);
        GXSetTevAlphaIn(st, 7, 7, 7, 6);
    }
    GXSetTevDirect(st);
    GXSetTevColorOp(st, 0, 0, 0, 1, 0);
    GXSetTevAlphaOp(st, 0, 0, 0, 1, 0);
    st++;
    /* stage 1: texture 1 with it (tex_combine, tex_alpha_combine: 1 times, 2 plus, 3 minus, 4 mixed by its alpha) */
    if (ntex == 2) {
        u32 tc = MU8(e, 0x26), ta = MU8(e, 0x3E0);
        GXSetTevOrder(st, 1, 1, 4);
        GXSetTevSwapMode(st, 0, swap);
        GXSetTevDirect(st);
        if (tc == 1) GXSetTevColorIn(st, 15, 8, 0, 15);
        else if (tc == 2 || tc == 3) GXSetTevColorIn(st, 8, 15, 15, 0);
        else if (tc == 4) GXSetTevColorIn(st, 0, 8, 9, 15);
        else GXSetTevColorIn(st, 15, 15, 15, 0);
        GXSetTevColorOp(st, tc == 3 ? 1 : 0, 0, 0, 1, 0);
        if (ta == 1) GXSetTevAlphaIn(st, 7, 4, 0, 7);
        else if (ta == 2 || ta == 3) GXSetTevAlphaIn(st, 4, 7, 7, 0);
        else if (ta == 4) GXSetTevAlphaIn(st, 0, 4, 4, 7);
        else GXSetTevAlphaIn(st, 7, 7, 7, 0);
        GXSetTevAlphaOp(st, ta == 3 ? 1 : 0, 0, 0, 1, 0);
        st++;
    }
    /* colour 1 (the second channel) into register 0 for combiners 2 (texel*C0 + (1-texel)*C1) and 3 (texel*C0 + C1) */
    if (cc == 2 || cc == 3) {
        GXSetTevOrder(st, 0xFF, 0xFF, 5);
        GXSetTevSwapMode(st, 0, 0);
        GXSetTevDirect(st);
        if (cc == 2) GXSetTevColorIn(st, 10, 15, 0, 15);
        else GXSetTevColorIn(st, 15, 15, 15, 10);
        GXSetTevColorOp(st, 0, 0, 0, 1, 1);
        GXSetTevAlphaIn(st, 7, 7, 7, 0);
        GXSetTevAlphaOp(st, 0, 0, 0, 1, 0);
        st++;
    }
    /* colour 0 and the particle's alpha (the first channel) */
    GXSetTevOrder(st, 0xFF, 0xFF, 4);
    GXSetTevSwapMode(st, 0, 0);
    GXSetTevDirect(st);
    GXSetTevColorIn(st, 15, 0, 10, cc == 2 || cc == 3 ? 2 : 15);
    GXSetTevColorOp(st, 0, 0, 0, 1, 0);
    if (am & 1) {   /* (the dissolve: texel alpha - (1 - alpha)) */
        GXSetTevKAlphaSel(st, 0);
        GXSetTevAlphaIn(st, 6, 7, 5, 0);
        GXSetTevAlphaOp(st, 1, 0, 0, 1, 0);
    } else {
        GXSetTevAlphaIn(st, 7, 0, 5, 7);
        GXSetTevAlphaOp(st, 0, 0, 0, 1, 0);
    }
    st++;
    if (blend == 2) {   /* (GX subtracts the source as it is: its colour times its alpha first) */
        GXSetTevOrder(st, 0xFF, 0xFF, 0xFF);
        GXSetTevSwapMode(st, 0, 0);
        GXSetTevDirect(st);
        GXSetTevColorIn(st, 15, 0, 1, 15);
        GXSetTevColorOp(st, 0, 0, 0, 1, 0);
        GXSetTevAlphaIn(st, 7, 7, 7, 0);
        GXSetTevAlphaOp(st, 0, 0, 0, 1, 0);
        st++;
    }
    GXSetNumTevStages((u8)st);
    if (blend == 1) GXSetBlendMode(1, 4, 1, 0);
    else if (blend == 2) GXSetBlendMode(3, 1, 1, 0);
    else if (blend == 3) GXSetBlendMode(1, 0, 2, 0);
    else GXSetBlendMode(1, 4, 5, 0);
    if (MU8(e, 0x25)) GXSetZMode(0, 7, 0); else GXSetZMode(1, 3, 0);
    GXSetAlphaCompare(4, 0, 0, 7, 0);
    GXSetZCompLoc(0);
}

static void mfx_pbegin(void)
{
    f32 id[3][4] = { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } };
    GXClearVtxDesc();
    GXSetVtxDesc(9, 1);
    GXSetVtxDesc(11, 1);
    GXSetVtxDesc(12, 1);
    GXSetVtxDesc(13, 1);
    GXSetVtxDesc(14, 1);
    GXSetVtxAttrFmt(7, 9, 1, 4, 0);
    GXSetVtxAttrFmt(7, 11, 1, 5, 0);
    GXSetVtxAttrFmt(7, 12, 1, 5, 0);
    GXSetVtxAttrFmt(7, 13, 1, 4, 0);
    GXSetVtxAttrFmt(7, 14, 1, 4, 0);
    GXSetNumChans(2);
    GXSetChanCtrl(4, 0, 0, 1, 0, 0, 2);
    GXSetChanCtrl(5, 0, 0, 1, 0, 0, 2);
    GXLoadPosMtxImm(id, 0);
    GXSetCurrentMtx(0);
}

/* a set's place, turn (degrees) and size at a frame, from its events */
static void mfx_pplace(u8* file, u8* tl, u32 id, s32 frame, f32* pos, f32* turn, f32* size)
{
    u32 i, ne = MU16(tl, 2), k;
    pos[0] = pos[1] = pos[2] = 0.0f; turn[0] = turn[1] = turn[2] = 0.0f; size[0] = size[1] = size[2] = 1.0f;
    for (i = 0; i < ne; i++) {
        u8* ev = mfx_event(file, tl, i);
        u32 kind = MU8(ev, 4);
        if (MU8(ev, 5) != id || (s32)MU16(ev, 0) > frame) continue;
        if (kind == MFX_EV_PPLACE) for (k = 0; k < 3; k++) pos[k] = MF32(ev, MFX_EV_V + 4 * k);
        else if (kind == MFX_EV_PTURN) for (k = 0; k < 3; k++) turn[k] = MF32(ev, MFX_EV_V + 4 * k) * 0.017453293f;
        else if (kind == MFX_EV_PSCALE) mfx_toward(size, ev, MFX_EV_V, 3, frame);
    }
}

/* a run's particles, drawn with this camera's view (after its parts) */
static void mfx_particles_draw(u8* file, MfxRun* r, u32 run, f32 view[3][4])
{
    u8* ptc = mfx_ptc(file);
    MfxPWork* w;
    u32 i, ne, j, q, began = 0;
    f32 kk = mfx_k(r) * MFX_CM, basis[3][3];
    if (!ptc || !r->tl || !(w = mfx_pwork())) return;
    /* the Pokemon's frame: x its right, y up, z ahead (mfx_offset's) */
    basis[0][0] = r->ahead[2]; basis[0][1] = 0.0f; basis[0][2] = r->ahead[0];
    basis[1][0] = 0.0f;        basis[1][1] = 1.0f; basis[1][2] = 0.0f;
    basis[2][0] = -r->ahead[0]; basis[2][1] = 0.0f; basis[2][2] = r->ahead[2];
    ne = MU16(r->tl, 2);
    for (i = 0; i < ne; i++) {
        u8* ev = mfx_event(file, r->tl, i);
        u32 id = MU8(ev, 5), mode = MU8(ev, 6), node = MU8(ev, 7), n;
        MfxPRun* pr;
        u8* set;
        f32 pos[3], turn[3], size[3], R[3][3], ss, anchor[3], unit;
        s32 cam;
        if (MU8(ev, 4) != MFX_EV_PSET || id >= MFX_PRUNS) continue;
        pr = &w->prun[run][id];
        if (!pr->on) continue;
        set = mfx_pset(ptc, pr->set);
        n = MU16(set, 6);
        cam = mode == 1;
        mfx_pplace(file, r->tl, id, r->frame, pos, turn, size);
        mfx_rot_xyz(turn, R);
        ss = ((size[0] < 0 ? -size[0] : size[0]) + (size[1] < 0 ? -size[1] : size[1]) + (size[2] < 0 ? -size[2] : size[2])) / 3.0f;
        unit = cam ? 1.0f : kk;   /* (the camera's sets in its own space: how big they look is the same at any scale) */
        if (!cam) {
            f32 o[3];
            mfx_offset(r, node, pos, o);
            anchor[0] = view[0][0] * o[0] + view[0][1] * o[1] + view[0][2] * o[2] + view[0][3];
            anchor[1] = view[1][0] * o[0] + view[1][1] * o[1] + view[1][2] * o[2] + view[1][3];
            anchor[2] = view[2][0] * o[0] + view[2][1] * o[1] + view[2][2] * o[2] + view[2][3];
        }
        for (j = 0; j < n && j < MFX_PEMIT; j++) {
            u8* e = mfx_pemitter(ptc, set, j);
            MfxEm* m = &pr->em[j];
            f32 ER[3][3], M[3][3], er[3], VB[3][3];
            u32 bb = MU8(e, 0x20), drawn = 0;
            const u32 under = (r->set == 1 || r->set == 2) && j < 2 &&
                (MU32(set, 0) == 1409 || MU32(set, 0) == 1417); /* under01/zimen and ring_add */
            er[0] = MF32(e, 0x5C); er[1] = MF32(e, 0x60); er[2] = MF32(e, 0x64);
            mfx_rot_xyz(er, ER);
            mfx_mul3(R, ER, M);
            /* the set's axes in view space: VB = view * basis (world sets); the camera's: x, y, -z */
            if (cam) {
                u32 a, b;
                for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) VB[a][b] = a == b ? (a == 2 ? -1.0f : 1.0f) : 0.0f;
            } else {
                u32 a, b;
                for (a = 0; a < 3; a++) for (b = 0; b < 3; b++)
                    VB[a][b] = view[a][0] * basis[0][b] + view[a][1] * basis[1][b] + view[a][2] * basis[2][b];
            }
            for (q = 0; q < MFX_POOL; q++) {
                MfxP* p = &w->pool[q];
                f32 pw, ph, alpha, cols[2][3], lp[3], vp[3], hw, hh, px, py, pts[4][3], uv0[4][2], uv1[4][2];
                u32 k, c;
                static const f32 corner[4][2] = { { -1.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };
                if (!p->alive || p->run != run || p->prun != id || p->em != j) continue;
                mfx_plook(ptc, e, m, p, &pw, &ph, &alpha, cols);
                if (r->set == 0) {
                    /* Keep the lens pulse translucent. The opening light is
                     * now applied per model in mfx_scene. Ease the ground
                     * emitters away under the silhouette, before the stage
                     * returns, so the floor cannot clip to solid white. */
                    if (pr->set == 2) alpha *= 0.16f;
                    if (pr->set == 1 || pr->set == 4)
                        alpha *= (j ? 0.78f : 1.0f) * (1.0f - 0.96f*mfx_ramp(r->frame, 157, 211));
                    if (pr->set == 9 && j < 2) alpha *= 0.78f;
                    if (pr->set == 10) alpha *= 0.72f;
                }
                if (alpha <= 0.004f || pw * ph == 0.0f) continue;
                /* emitter -> set -> the Pokemon's frame (cm) -> view */
                for (k = 0; k < 3; k++) lp[k] = p->pos[k] * MF32(e, 0x50 + 4 * k);
                mfx_apply3(ER, lp, lp);
                for (k = 0; k < 3; k++) lp[k] = (lp[k] + MF32(e, 0x68 + 4 * k)) * size[k];
                mfx_apply3(R, lp, lp);
                if (cam) { for (k = 0; k < 3; k++) lp[k] += pos[k]; mfx_apply3(VB, lp, vp); }
                else { mfx_apply3(VB, lp, vp); for (k = 0; k < 3; k++) vp[k] = anchor[k] + vp[k] * unit; }
                if (MF32(e, 0x23C) != 0.0f) {
                    f32 d[3];
                    d[0] = vp[0]; d[1] = vp[1]; d[2] = vp[2];
                    mfx_norm(d);
                    for (k = 0; k < 3; k++) vp[k] -= d[k] * MF32(e, 0x23C) * ss * unit;
                }
                if (vp[2] > -0.05f) continue;   /* (behind the camera) */
                hw = pw * 0.5f * ss * unit; hh = ph * 0.5f * ss * unit;
                px = MF32(e, 0x234); py = MF32(e, 0x238);
                if (bb == 3 || bb == 4) {
                    f32 vv[3], X[3], Y[3], wv[3], f[3];
                    mfx_apply3(ER, p->vel, wv);
                    mfx_apply3(R, wv, wv);
                    mfx_apply3(VB, wv, vv);
                    if (bb == 3) vv[2] = 0.0f;
                    Y[0] = vv[0]; Y[1] = vv[1]; Y[2] = vv[2];
                    if (mfx_len(Y) > 1e-6f) mfx_norm(Y); else { Y[0] = 0.0f; Y[1] = 1.0f; Y[2] = 0.0f; }
                    if (bb == 3) { f32 z[3] = { 0.0f, 0.0f, -1.0f }; mfx_cross(Y, z, X); }
                    else { f[0] = vp[0]; f[1] = vp[1]; f[2] = vp[2]; mfx_norm(f); mfx_cross(Y, f, X); }
                    if (mfx_len(X) < 1e-6f) { X[0] = 1.0f; X[1] = 0.0f; X[2] = 0.0f; } else mfx_norm(X);
                    for (k = 0; k < 4; k++) {
                        f32 x = (corner[k][0] + px * 2.0f) * hw, y = (corner[k][1] + py * 2.0f) * hh;
                        for (c = 0; c < 3; c++) pts[k][c] = vp[c] + X[c] * x + Y[c] * y;
                    }
                } else if (bb == 1 || bb == 2) {
                    f32 PR[3][3], PV[3][3];
                    mfx_rot_xyz(p->rot, PR);
                    mfx_mul3(M, PR, PR);
                    mfx_mul3(VB, PR, PV);
                    for (k = 0; k < 4; k++) {
                        f32 x = (corner[k][0] + px * 2.0f) * hw, y = (corner[k][1] + py * 2.0f) * hh, loc[3], o[3];
                        loc[0] = x; loc[1] = bb == 1 ? y : 0.0f; loc[2] = bb == 1 ? 0.0f : -y;
                        mfx_apply3(PV, loc, o);
                        for (c = 0; c < 3; c++) pts[k][c] = vp[c] + o[c];
                    }
                } else {
                    f32 s, cs;
                    mfx_sincos(p->rot[2], &s, &cs);
                    for (k = 0; k < 4; k++) {
                        f32 x = (corner[k][0] + px * 2.0f) * hw, y = (corner[k][1] + py * 2.0f) * hh;
                        pts[k][0] = vp[0] + x * cs - y * s; pts[k][1] = vp[1] + x * s + y * cs; pts[k][2] = vp[2];
                    }
                }
                if (r->set == 3) {
                    /* Bring the additive water and the lens flash into
                     * range while retaining spray, whitecaps and speed lines. */
                    static const f32 gain[7] = { .058f, .70f, .41f, .94f, .62f, .26f, .16f };
                    if (pr->set < 7) alpha *= gain[pr->set];
                }
                if (under) {
                    /* The base and ring are each one mirrored quadrant.
                     * Their stale 8-frame lists would advance V by a whole
                     * quadrant and move the bright centre onto the edge.
                     * Only the separate 8-cell noise atlas animates. */
                    for (k = 0; k < 4; k++) {
                        uv0[k][0] = 1.0f + corner[k][0];
                        uv0[k][1] = 1.0f - corner[k][1];
                    }
                } else mfx_puv(e, p, 0, uv0);
                mfx_puv(e, p, 1, uv1);
                if (!began) { mfx_pbegin(); began = 1; }
                if (!drawn) {
                    mfx_pmaterial(ptc, e, under && j == 1);
                    drawn = 1;
                }
                {
                    const f32* c0 = cols[0];
                    const f32* c1 = cols[1];
                    /* Preserve perspective and keep ground light and
                     * background aura behind the shell and silhouette. */
                    const f32 depth = r->set == 0 && (pr->set == 1 || (pr->set == 10 && j != 2)) ? 3.0f : 1.0f;
                    u8 a8 = mfx_u8(alpha);
                    GXBegin(0x80, 7, 4);
                    for (k = 0; k < 4; k++) {
                        GXPosition3f32(pts[k][0]*depth, pts[k][1]*depth, pts[k][2]*depth);
                        GXColor4u8(mfx_u8(c0[0]), mfx_u8(c0[1]), mfx_u8(c0[2]), a8);
                        GXColor4u8(mfx_u8(c1[0]), mfx_u8(c1[1]), mfx_u8(c1[2]), a8);
                        GXTexCoord2f32(uv0[k][0], uv0[k][1]);
                        GXTexCoord2f32(uv1[k][0], uv1[k][1]);
                    }
                    GXEnd();
                }
            }
        }
    }
    if (began) { mfx_drawing = 1; mfx_done(); }   /* (the GX state put back: the parts' own again for what follows) */
}
