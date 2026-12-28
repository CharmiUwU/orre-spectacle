/* ---- version 5: the 3DS's particles (megafx_core.inc includes this) ----
 * The particles of the 3DS's scripts (its eft emitter sets, GARC /a/0/8/7), as an 'MPTC' file
 * within the effect file (header +0x34). Each emitter
 * set the script starts (32) is a "particle run" of the timeline: events MFX_EV_PSET (start, its frames: a the run, b
 * the mode, c the node, v[0] the set), MFX_EV_PPLACE (35/36: its place, cm in the Pokemon's frame, or the camera's
 * for mode 1), MFX_EV_PSCALE (39: its size, reached over the record's frames), MFX_EV_PTURN (3a: degrees, x then y
 * then z), MFX_EV_PSTOP (33: no more particles; those alive live on). The particles live in 30ths of a
 * second as the 3DS's; each is one quad, drawn
 * with the 3DS's colours, blend and depth test after the effect's parts. Their memory is the host's
 * (colo_megafx_work: host/gen6_mega.inc), not the game's heap. */
enum { MFX_EV_PSET = 12, MFX_EV_PPLACE, MFX_EV_PSCALE, MFX_EV_PTURN, MFX_EV_PSTOP, MFX_EV_PTALL };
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
    s32 time, next;           /* its frame (30ths); -1 after its first birth (COLO_MFX_CLOCK=0: the next it emits on) */
    s32 gap, went;            /* the steps it lets go by before the next birth, those gone by (mfx_due) */
    f32 acc, fade;            /* particles owed; alpha left after a stop */
    u32 nth, many, rng;       /* of those made in one step: this one's number, how many; its random numbers */
    f32 turn;                 /* where that step's arc begins, when that is left to chance */
    f32 was[3];               /* where its set stood a step before (from its second step on) */
    f32 stood[3], unit, owed; /* one that bears by the way it goes (mfx_along): where it stood itself then, the units of a centimetre there, the way not yet paid */
    u32 seen;
    u32 dirn;                 /* (megafx_births_before.inc) */
    f32 er[3], et[3];         /* what chance adds to its own turn and place in its set (mfx_shift) */
} MfxEm;
typedef struct {
    u8 on, emitting, set, pad;
    s32 steps;                /* 30ths stepped */
    MfxEm em[MFX_PEMIT];
} MfxPRun;
typedef struct { f32 at[3], turn[3][3], size[3]; } MfxPlace;   /* a set's: where it is (the world's; the camera's, cm, for a set of its own) */
typedef struct {
    f32 pos[3], vel[3], rot[3], rotv[3];
    f32 way[3];               /* its last movement: where a quad laid along its way points, also when it stands still */
    f32 size_r, phase;
    union {
        f32 uv[2][5];         /* per texture slot: scroll u, v, scale u, v, turn */
        struct { f32 alpha, size[2], colour[2][3]; } kid;   /* a child's (MFX_KID): what it came with; its `pick`: its picture mirrored in u, in v */
    };
    s16 age, life;
    u8 alive, run, prun, em;
    u8 pick[2], cell[2];
    u8 ribbon, chance;        /* its ribbon + 1 (0: none); a number of its own (where its pictures and colours begin) */
    u16 nth;                  /* its number among all that were made (what is drawn first: mfx_queue) */
    f32 er[3], et[3];         /* its emitter's er and et as they were when this one was made */
    MfxPlace born;            /* the set as it stood when this one was made (the emitters that leave theirs behind) */
} MfxP;
/* A particle may bear others while it flies: a drop its splash, a rocket its sparks. An emitter whose particles do has a record for
 * them (+0x3FC, from the file's start of the particles). They live in the same pool under
 * their emitter's number with this bit, and have births, steps and a look of their own (mfx_bear, mfx_kids_step, mfx_kid_look). */
#define MFX_KID 0x80
/* a ribbon: where its particle has been, the newest first from `head` on (the world's places; the camera's, cm, for a set of
 * its own) */
#define MFX_RIBBONS 32
#define MFX_KNOTS 80
typedef struct { f32 at[3], wide; } MfxKnot;
typedef struct { u16 owner; u8 n, head; MfxKnot k[MFX_KNOTS]; } MfxRibbon;
typedef struct {
    MfxPRun prun[MFX_PARTICLE_RUNS][MFX_PRUNS];
    MfxP pool[MFX_POOL];
    u32 top;                  /* from here on the pool is empty */
    MfxRibbon ribbon[MFX_RIBBONS];
#ifdef MFX_Z
    /* where the user and the target stood at each tick, feet and middle: what a script puts down once stays there (0x36, 0x49),
     * however far they jump or sink afterwards */
#define MFX_TRACE 3600
    s32 traced;
    f32 trace[MFX_TRACE][4][3];
#endif
} MfxPWork;

extern u32 colo_mfx_births(void);      /* host/gen6_mega.inc: 0 the births as they were before (COLO_MFX_BIRTHS=0), for comparing */
extern u32 colo_mfx_clock(void);       /* host/gen6_mega.inc: 0 the time between births as it was before (COLO_MFX_CLOCK=0), for comparing */
extern u32 colo_mfx_scroll(void);      /* host/gen6_mega.inc: 0 the pictures laid on their boards as before (COLO_MFX_SCROLL=0), for comparing */
extern u32 colo_mfx_way(void);         /* host/gen6_mega.inc: 0 the births by the way as before (COLO_MFX_WAY=0), for comparing */
extern u8* colo_megafx_work(u32 size);   /* host/gen6_mega.inc: zeroed memory of the port's own, kept */

static u8* mfx_ptc(u8* file)
{
    u8* p;
    if (MU32(file, 4) < 5 || !MU32(file, 0x34)) return 0;
    p = file + MU32(file, 0x34);
    return MU32(p, 0) == MPTC && MU32(p, 4) == 1 ? p : 0;
}
static MfxPWork* mfx_pwork(void) { return (MfxPWork*)colo_megafx_work(sizeof(MfxPWork)); }
static const f32* mfx_stood(MfxRun* r, u32 node, u32 put)
{
#ifdef MFX_Z
    MfxPWork* w;
    if (r == &zfx_run && put && node < 4 && (w = mfx_pwork()) != 0 && w->traced > 0) {
        s32 t = (s32)put - 1;
        return w->trace[t < w->traced ? t : w->traced - 1][node];
    }
#endif
    (void)r; (void)node; (void)put;
    return 0;
}
static u8* mfx_pset(u8* ptc, u32 set) { return ptc + MU32(ptc, 0x0C) + 0x40 * set; }
static u8* mfx_pemitter(u8* ptc, u8* set, u32 k) { return ptc + MU32(ptc, 0x14) + 0x400 * (MU16(set, 4) + k); }

/* ---- small maths ---- */
static f32 mfx_rand(MfxEm* m) { m->rng = m->rng * 1664525u + 1013904223u; return (f32)(m->rng >> 8) * (1.0f / 16777216.0f); }
static f32 mfx_rand2(MfxEm* m) { return mfx_rand(m) * 2.0f - 1.0f; }
static s32 mfx_randn(MfxEm* m, s32 n) { s32 k = n > 0 ? (s32)(mfx_rand(m) * (f32)n) : 0; return k >= n ? n - 1 : k; }
static f32 mfx_abs(f32 x) { return x < 0.0f ? -x : x; }
static u16 mfx_births;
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
/* an emitter's key-frame curve on a target (only effect 1538 has them), or its own value */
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

/* An emitter's own turn and place in its set (0x5C, 0x68) have a part left to chance (0x74, 0x80: -1 to 1 times that). Ultra Sun's
 * program picks it when the emitter begins (0x297EA4) and, if the source says so (bit 15 of 0x3F8), anew after every birth: each
 * burst of rays, each ring, each gust another way round. */
static u32 mfx_odd(u8* e)
{
    u32 k, any = 0;
    for (k = 0; k < 6; k++) any |= MU32(e, 0x74 + 4 * k);
    return any;
}
static void mfx_shift(u8* e, MfxEm* m)
{
    u32 k;
    for (k = 0; k < 3; k++) m->er[k] = mfx_rand2(m) * MF32(e, 0x74 + 4 * k);
    for (k = 0; k < 3; k++) m->et[k] = mfx_rand2(m) * MF32(e, 0x80 + 4 * k);
}
static void mfx_axes(u8* e, const f32* more, f32 ER[3][3])
{
    f32 er[3];
    u32 k;
    for (k = 0; k < 3; k++) er[k] = MF32(e, 0x5C + 4 * k) + more[k];
    mfx_rot_xyz(er, ER);
}

/* ---- simulation ---- */
/* a free place in the pool; 0: there is none */
static MfxP* mfx_slot(MfxPWork* w)
{
    u32 i;
    for (i = 0; i < MFX_POOL; i++)
        if (!w->pool[i].alive) {
            if (w->top <= i) w->top = i + 1;
            return &w->pool[i];
        }
    return 0;
}
static u8* mfx_kids_of(u8* ptc, u8* e) { const u32 at = MU32(e, 0x3FC); return at ? ptc + at : 0; }
/* The place a particle is born at and the way "figure speed" sends it: the fifteen shapes as Ultra Sun's own program makes
 * them (its table at 0x69CAF0; 0 a point, 1-3 a circle, 4-7 a ball, 8 9 a cylinder, 10 11 a box, 12 13 a line, 14 a
 * rectangle).  `full` is how much of a filled shape is filled: 1 all of it, 0 its edge alone.  The shapes in equal steps
 * share themselves out among the `many` that one step makes, and begin anew with the next step.  -> 0: none is born here
 * (a ball's direction that its latitude leaves out). */
static u32 mfx_birth(u8* e, MfxEm* m, f32* p, f32* n)
{
    const u32 vt = MU8(e, 0x23), many = m->many > 1 ? m->many : 1, j = m->nth;
    const f32 full = MF32(e, 0xA0), thin = 1.0f - full;
    f32 start = MF32(e, 0x98), sweep = MF32(e, 0x9C), s, c, a, y, r, kk = 1.0f;
    u32 k, haven = 1;
    if (MU8(e, 0x29) & 4) { if (j == 0) m->turn = mfx_rand(m) * 6.2831853f; start = m->turn; }
    p[0] = p[1] = p[2] = 0.0f;
    if (vt == 0) haven = 0;
    else if (vt >= 1 && vt <= 3) {
        if (vt == 2) a = start + (many > 1 ? sweep * (f32)j / (f32)(sweep > 6.283f ? many : many - 1) : 0.0f)
                       + mfx_rand2(m) * MF32(e, 0x1F8) * 0.017453293f;
        else a = start + mfx_rand(m) * sweep;
        if (vt == 3) { r = mfx_rand(m); kk = mfx_sqrt(r + thin * thin * (1.0f - r)); }
        mfx_sincos(a, &s, &c);
        n[0] = s; n[1] = 0.0f; n[2] = c;
        p[0] = s * MF32(e, 0x8C) * kk; p[2] = c * MF32(e, 0x94) * kk;
    } else if (vt >= 4 && vt <= 7) {
        f32 cl, sl, d[3];
        mfx_sincos(MF32(e, 0xA4), &sl, &cl);
        if (vt == 5 || vt == 6) {   /* (the program's tables hold as many directions, spread as evenly) */
            y = 1.0f - 2.0f * ((f32)j + 0.5f) / (f32)many;
            if (MF32(e, 0xA4) < 3.1414f && y <= cl) return 0;
            mfx_sincos((f32)j * 2.399963229728653f, &s, &c);
        } else {
            y = cl + mfx_rand(m) * (1.0f - cl);
            mfx_sincos(start + mfx_rand(m) * sweep, &s, &c);
        }
        r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
        n[0] = r * s; n[1] = y; n[2] = r * c;
        d[0] = MF32(e, 0xA8); d[1] = MF32(e, 0xAC); d[2] = MF32(e, 0xB0);
        mfx_y_to(n, d);
        if (vt == 7) kk = thin + full * mfx_sqrt(mfx_rand(m));
        for (k = 0; k < 3; k++) p[k] = n[k] * MF32(e, 0x8C + 4 * k) * kk;
    } else if (vt == 8 || vt == 9) {
        mfx_sincos(start + mfx_rand(m) * sweep, &s, &c);
        n[0] = s; n[1] = 0.0f; n[2] = c;
        if (vt == 9) { r = mfx_rand(m); kk = mfx_sqrt(r + thin * thin * (1.0f - r)); }
        p[0] = s * MF32(e, 0x8C) * kk; p[1] = mfx_rand2(m) * MF32(e, 0x90); p[2] = c * MF32(e, 0x94) * kk;
    } else if (vt == 10 || vt == 11) {
        for (k = 0; k < 3; k++) p[k] = mfx_rand2(m);
        if (vt == 10) {             /* one of its six sides, each as likely as the next */
            k = (u32)mfx_randn(m, 3);
            p[k] = p[k] < 0.0f ? -1.0f : 1.0f;
        } else if (thin > 0.0f) {   /* between the box and one `thin` times as large inside it */
            const f32 in = thin > 0.999f ? 0.999f : thin, wall = 1.0f - in;
            a = mfx_rand(m) * (1.0f - in * in * in);
            r = wall > a ? 1.0f : wall + wall * in > a ? 2.0f : 3.0f;
            k = r == 1.0f ? 1 : r == 2.0f ? 0 : 2;
            p[k] = p[k] < 0.0f ? -in + p[k] * wall : in + p[k] * wall;
            if (r != 1.0f) p[1] *= in;
            if (r == 3.0f) p[0] *= in;
        }
        for (k = 0; k < 3; k++) p[k] *= MF32(e, 0x8C + 4 * k);
        haven = 0;
    } else if (vt == 12 || vt == 13) {   /* along its own z, as long as its z size; the speed goes along it too */
        a = vt == 12 ? mfx_rand(m) : many > 1 ? (f32)j / (f32)(many - 1) : 0.5f;
        p[2] = (a - 0.5f - 0.5f * MF32(e, 0x1F8)) * MF32(e, 0x94);
        n[0] = n[1] = 0.0f; n[2] = 1.0f;
    } else {                        /* the rectangle's four sides */
        k = mfx_rand(m) < 0.5f ? 0 : 2;
        p[k] = (mfx_rand(m) < 0.5f ? -1.0f : 1.0f) * MF32(e, 0x8C + 4 * k);
        p[2 - k] = mfx_rand2(m) * MF32(e, 0x94 - 4 * k);
        haven = 0;
    }
    for (k = 0; k < 3; k++) p[k] *= MF32(e, 0xB4 + 4 * k);
    if (!haven) {
        if (mfx_len(p) > 1e-6f) { n[0] = p[0]; n[1] = p[1]; n[2] = p[2]; }
        else for (k = 0; k < 3; k++) n[k] = mfx_rand2(m);
        mfx_norm(n);
    }
    return 1;
}

/* the way its set has gone since the step before, in the emitter's own axes (cm) */
static void mfx_gone(MfxRun* r, u8* e, const MfxEm* m, const MfxPlace* place, u32 cam, f32* o)
{
    const f32 unit = mfx_k(r) * MFX_CM;
    f32 d[3], t[3], v[3], ER[3][3];
    u32 k;
    for (k = 0; k < 3; k++) d[k] = t[k] = m->seen ? place->at[k] - m->was[k] : 0.0f;
    if (!cam) {
        t[0] = (d[0] * r->ahead[2] - d[2] * r->ahead[0]) / unit;
        t[1] = d[1] / unit;
        t[2] = (d[0] * r->ahead[0] + d[2] * r->ahead[2]) / unit;
    }
    for (k = 0; k < 3; k++) v[k] = place->turn[0][k] * t[0] + place->turn[1][k] * t[1] + place->turn[2][k] * t[2];
    mfx_axes(e, m->er, ER);
    for (k = 0; k < 3; k++) o[k] = ER[0][k] * v[0] + ER[1][k] * v[1] + ER[2][k] * v[2];
}

static void mfx_emit(u8* ptc, u8* e, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, const MfxPlace* place, const f32* gone)
{
    MfxP* const p = mfx_slot(w);
    MfxP* const pool = w->pool;
    f32 pos[3], n[3], vel[3], dv, s, c;
    u32 i, k, t;
    static const u8 mask[5][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 1 } };
    u32 rt = MU8(e, 0x21);
    if (!p) return;
    if (!mfx_birth(e, m, pos, n)) return;
    dv = mfx_pkey(ptc, e, m, 15, 1.0f) * MF32(e, 0xC0);
    for (k = 0; k < 3; k++) vel[k] = n[k] * dv;
    dv = mfx_pkey(ptc, e, m, 16, MF32(e, 0xC4));
    if (dv != 0.0f) {
        f32 d[3];
        d[0] = MF32(e, 0xC8); d[1] = MF32(e, 0xCC); d[2] = MF32(e, 0xD0);
        if (MF32(e, 0xD4) > 0.0f) {   /* a cone round it (its opening counts evenly up to 90 degrees, as the 3DS has it) */
            f32 y, r, cn[3];
            if (mfx_len(d) > 1e-6f) mfx_norm(d); else { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }
            y = 1.0f - MF32(e, 0xD4) * (1.0f / 90.0f) * mfx_rand(m);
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
        if (mfx_len(xz) < 1e-6f) { xz[0] = mfx_rand2(m); xz[2] = mfx_rand2(m); }   /* (born in the middle: any way) */
        mfx_norm(xz);
        for (k = 0; k < 3; k++) vel[k] += xz[k] * MF32(e, 0xE8);
    }
    for (k = 0; k < 3; k++) vel[k] += gone[k] * MF32(e, 0x1FC);   /* (some take part of their set's own speed with them) */
    if (MF32(e, 0x1E4) != 0.0f) { f32 q = 1.0f + mfx_rand2(m) * MF32(e, 0x1E4); for (k = 0; k < 3; k++) vel[k] *= q; }
    if (MF32(e, 0xEC) != 0.0f) {
        f32 q[3];
        for (k = 0; k < 3; k++) q[k] = mfx_rand2(m);
        mfx_norm(q);
        for (k = 0; k < 3; k++) pos[k] += q[k] * MF32(e, 0xEC);
    }
    for (k = 0; k < 3; k++) { p->pos[k] = pos[k]; p->vel[k] = p->way[k] = vel[k]; }
    p->age = 0;
    {
        s32 life = (s32)mfx_pkey(ptc, e, m, 1, (f32)(s32)MU32(e, 0x44));
        life -= (s32)MU32(e, 0x48) > 0 ? mfx_randn(m, (s32)MU32(e, 0x48)) : 0;
        p->life = (s16)(life < 0 ? 0 : life > 30000 ? 30000 : life);
    }
    if (rt > 4) rt = 0;
    for (k = 0; k < 3; k++) {
        p->rot[k] = mask[rt][k] ? MF32(e, 0x200 + 4 * k) + mfx_rand(m) * MF32(e, 0x20C + 4 * k) : 0.0f;
        p->rotv[k] = mask[rt][k] ? MF32(e, 0x218 + 4 * k) + mfx_rand(m) * MF32(e, 0x224 + 4 * k) : 0.0f;
    }
    for (k = 0; k < 3; k++)   /* (every second one lies and turns the other way: 0x28BB0C, 0x28AC1C) */
        if ((MU32(e, 0x3F8) >> (12 + k) & 1) && mfx_rand(m) > 0.5f) { p->rot[k] = -p->rot[k]; p->rotv[k] = -p->rotv[k]; }
    p->size_r = 1.0f - mfx_rand(m) * MF32(e, 0x108);
    p->pick[0] = (u8)mfx_randn(m, 3); p->pick[1] = (u8)mfx_randn(m, 3);
    for (t = 0; t < 2; t++) {   /* (one still of so many: the program at 0x28AF1C) */
        u8* sl = e + 0x240 + 0x40 * t;
        u32 cells = (u32)MU8(sl, 0) * MU8(sl, 1);
        if (MU8(sl, 2) == 3 && MU8(sl, 3) > 1 && MU8(sl, 3) < cells) cells = MU8(sl, 3);
        p->cell[t] = (u8)mfx_randn(m, (s32)(cells ? cells : 1));
    }
    p->chance = (u8)(m->rng >> 12);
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
    if (MU8(e, 0x22)) p->born = *place;
    for (k = 0; k < 3; k++) { p->er[k] = m->er[k]; p->et[k] = m->et[k]; }
    p->alive = 1;
    p->nth = mfx_births++;
    p->ribbon = 0;
    if (MU8(e, 0x20) == 5)
        for (i = 0; i < MFX_RIBBONS; i++) {
            MfxRibbon* rb = &w->ribbon[i];
            if (rb->owner < MFX_POOL && pool[rb->owner].alive && pool[rb->owner].ribbon == i + 1) continue;
            rb->owner = (u16)(p - pool); rb->n = 0; rb->head = 0;
            p->ribbon = (u8)(i + 1);
            break;
        }
}

#include "megafx_births_before.inc"

/* where a particle is: the world's place, or the camera's (cm) for a set of its own */
static void mfx_pwhere(MfxRun* r, u8* e, const MfxEm* m, const MfxP* p, const MfxPlace* now, u32 cam, f32* o)
{
    const u32 follow = MU8(e, 0x22);
    const MfxPlace* const b = follow ? &p->born : now;
    const f32* const at = follow == 1 ? p->born.at : now->at;
    const f32* const et = follow == 1 ? p->et : m->et;
    const f32 unit = mfx_k(r) * MFX_CM;
    f32 ER[3][3], v[3], t[3];
    u32 k;
    mfx_axes(e, follow ? p->er : m->er, ER);
    for (k = 0; k < 3; k++) v[k] = p->pos[k] * MF32(e, 0x50 + 4 * k);
    mfx_apply3(ER, v, v);
    for (k = 0; k < 3; k++) v[k] = (v[k] + MF32(e, 0x68 + 4 * k) + et[k]) * b->size[k];
    for (k = 0; k < 3; k++) t[k] = b->turn[k][0] * v[0] + b->turn[k][1] * v[1] + b->turn[k][2] * v[2];
    if (cam) { for (k = 0; k < 3; k++) o[k] = at[k] + t[k]; return; }
    o[0] = at[0] + (t[0] * r->ahead[2] + t[2] * r->ahead[0]) * unit;
    o[1] = at[1] + t[1] * unit;
    o[2] = at[2] + (t[2] * r->ahead[2] - t[0] * r->ahead[0]) * unit;
}
static void mfx_plook(u8* ptc, u8* e, MfxEm* m, MfxP* p, f32* w, f32* h, f32* alpha, f32 cols[2][3]);
static void mfx_praw(u8* ptc, u8* e, MfxEm* m, const MfxP* p, f32* w, f32* h, f32* alpha, f32 cols[2][3]);
static f32 mfx_floor_at(MfxRun* r, const f32* p);

/* a way in the script's axes, as an emitter's own have it (in which its particles' places and speeds are) */
static void mfx_into(const MfxPlace* b, f32 ER[3][3], f32* v)
{
    f32 t[3];
    u32 k;
    for (k = 0; k < 3; k++) t[k] = b->turn[0][k] * v[0] + b->turn[1][k] * v[1] + b->turn[2][k] * v[2];
    for (k = 0; k < 3; k++) v[k] = ER[0][k] * t[0] + ER[1][k] * t[1] + ER[2][k] * t[2];
}
/* What else moves a particle at each step, by its emitter's record: Ultra Sun's own program, in its order (0x29102C: a push by chance
 * 0x28EBD0, a magnet 0x28E94C, a turn about an axis 0x28E32C, the ground 0x28EF54, a pull 0x28FAE0). The words of magnet and ground and
 * `more` (0x3F8) are Ultra Sun's own; a file without them has none. */
static void mfx_fields(u8* e, MfxEm* m, MfxP* p, const MfxPlace* place, MfxRun* r, u32 cam, f32 ER[3][3])
{
    static const u16 mag[3] = { 0x268, 0x27C, 0x2A8 };
    const u32 field = MU32(e, 0x1F0), more = MU32(e, 0x3F8);
    u32 k;
    if ((field & 1) && (s32)MU32(e, 0x3A8) > 0 && (p->age - 1) % (s32)MU32(e, 0x3A8) == 0)
        for (k = 0; k < 3; k++) p->vel[k] += mfx_rand2(m) * MF32(e, 0x3AC + 4 * k);
    if (field & 2)                   /* its speed goes a part of the way to what would bring it to the magnet at once */
        for (k = 0; k < 3; k++) if (more >> (4 + k) & 1) p->vel[k] += MF32(e, 0x370) * (MF32(e, mag[k]) - p->pos[k] - p->vel[k]);
    if (field & 4) {                 /* (against the right hand's turn; then away from the axis) */
        const u32 a = MU32(e, 0x3BC) < 3 ? MU32(e, 0x3BC) : 1, x = (a + 1) % 3, y = (a + 2) % 3;
        const f32 out = MF32(e, 0x3C0);
        f32 s, c, u, v, l;
        mfx_sincos(MF32(e, 0x3B8), &s, &c);
        u = p->pos[x] * c + p->pos[y] * s;
        v = p->pos[y] * c - p->pos[x] * s;
        l = out != 0.0f ? mfx_sqrt(u * u + v * v) : 0.0f;
        l = l > 0.0f ? 1.0f + out / l : 1.0f;
        p->pos[x] = u * l;
        p->pos[y] = v * l;
    }
    if (field & 8) {                 /* below a height of its own axes, or of the ground: it is thrown back, or it ends */
        const MfxPlace* const b = MU8(e, 0x22) ? &p->born : place;
        f32 up[3] = { 0.0f, 1.0f, 0.0f }, under = MF32(e, 0x3A0) - p->pos[1], v;
        if (more & 0x200) {
            f32 o[3];
            mfx_pwhere(r, e, m, p, place, cam, o);
            under = cam || b->size[1] <= 0.0f ? 0.0f : (MF32(e, 0x3A0) - (o[1] - mfx_floor_at(r, o)) / (mfx_k(r) * MFX_CM)) / b->size[1];
            mfx_into(b, ER, up);
        }
        if (under > 0.0f) {
            if (more & 0x100) {
                v = (up[0] * p->vel[0] + up[1] * p->vel[1] + up[2] * p->vel[2]) * (1.0f + MF32(e, 0x3A4));
                for (k = 0; k < 3; k++) { p->pos[k] += up[k] * under; p->vel[k] -= up[k] * v; }
            } else p->alive = 2;     /* (seen this once more) */
        }
    }
    if (field & 0x10)
        for (k = 0; k < 3; k++) p->pos[k] += (MF32(e, 0x3C4 + 4 * k) - p->pos[k]) * MF32(e, 0x3D0);
}

/* ---- the children of particles ----
 * Ultra Sun's own program: when (0x299304, at the end of each step of the one that bears), what they are (0x299DA8), their step (0x290120).
 * `e` is the emitter, `kid` the record of its children, `dad` the one that bears them. */
static void mfx_bear(u8* ptc, u8* e, u8* kid, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, const MfxP* dad, const MfxPlace* place)
{
    const u32 takes = MU32(kid, 0x30), axis = MU32(kid, 0xB8), follow = MU8(e, 0x22), many = MU32(kid, 0x34);
    const s32 t = dad->age - 1, from = (dad->life - 1) * (s32)MU32(kid, 0x3C) / 100;
    f32 size[2], alpha, cols[2][3];
    u32 n, k, c;
    /* (from a part of its life on, every so many steps; one that the ground ends has reached its time: 0x28EF54) */
    if (t < from ? dad->alive < 2 : (t - from) % ((s32)MU32(kid, 0x38) + 1) != 0) return;
    mfx_praw(ptc, e, m, dad, &size[0], &size[1], &alpha, cols);
    for (n = 0; n < many; n++) {
        MfxP* const p = mfx_slot(w);
        f32 u[3], q;
        if (!p) return;
        u[1] = mfx_rand2(m);         /* (any way, evenly) */
        mfx_sincos(mfx_rand(m) * 6.2831853f, &u[0], &u[2]);
        q = u[1] * u[1] < 1.0f ? mfx_sqrt(1.0f - u[1] * u[1]) : 0.0f;
        u[0] *= q; u[2] *= q;
        for (k = 0; k < 3; k++) {
            p->vel[k] = p->way[k] = (takes & 0x20 ? dad->way[k] * MF32(kid, 0x44) : 0.0f) + u[k] * MF32(kid, 0x48) + mfx_rand2(m) * MF32(kid, 0x8C + 4 * k);
            p->pos[k] = dad->pos[k] + u[k] * MF32(kid, 0x98) - p->vel[k];   /* (its first step is this very one) */
            p->rot[k] = !(takes & 0x10) ? MF32(kid, 0xBC + 4 * k) + mfx_rand(m) * MF32(kid, 0xC8 + 4 * k)
                      : axis < 1 || axis > 3 || axis == k + 1 ? dad->rot[k] : 0.0f;
            p->rotv[k] = MF32(kid, 0xD4 + 4 * k) + mfx_rand(m) * MF32(kid, 0xE0 + 4 * k);
            if (MU8(kid, 0x120 + k) && mfx_rand(m) > 0.5f) { p->rotv[k] = -p->rotv[k]; if (!(takes & 0x10)) p->rot[k] = -p->rot[k]; }
        }
        q = 1.0f - mfx_rand(m) * MF32(kid, 0xB4);
        for (k = 0; k < 2; k++) p->kid.size[k] = (takes & 8 ? size[k] * MF32(kid, 0xA8) : MF32(kid, 0xAC + 4 * k)) * q;
        p->kid.alpha = takes & 4 ? alpha : MF32(kid, 0x9C);
        for (c = 0; c < 2; c++) for (k = 0; k < 3; k++) p->kid.colour[c][k] = takes & (c ? 0x8000 : 2) ? cols[c][k] : MF32(kid, 0x144 + 48 * c + 4 * k);
        for (c = 0; c < 2; c++) p->pick[c] = MU8(kid, 0x124 + c) && mfx_rand(m) > 0.5f;
        p->cell[0] = (u8)mfx_randn(m, (s32)MU32(kid, 0x128)); p->cell[1] = 0;
        p->chance = (u8)(m->rng >> 12);
        p->size_r = 1.0f; p->phase = 0.0f; p->ribbon = 0;
        p->age = 0; p->life = (s16)MU32(kid, 0x40);
        p->run = (u8)run; p->prun = (u8)prun; p->em = (u8)(em | MFX_KID);
        /* where it stays, if it does not go with its emitter: at the place and in the turn that hold the one that bore it */
        p->born = follow ? dad->born : *place;
        if (follow == 2) for (k = 0; k < 3; k++) p->born.at[k] = place->at[k];
        for (k = 0; k < 3; k++) { p->er[k] = follow ? dad->er[k] : m->er[k]; p->et[k] = follow == 1 ? dad->et[k] : m->et[k]; }
        p->alive = 1;
        p->nth = mfx_births++;
    }
}
static void mfx_kids_step(u8* e, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, const MfxPlace* place, MfxRun* r, u32 cam)
{
    const u32 does = MU32(e, 0x30), odd = mfx_odd(e), stays = MU8(e, 0x22);
    f32 ER[3][3];
    u32 i, k;
    mfx_axes(e, m->er, ER);
    for (i = 0; i < w->top; i++) {
        MfxP* const p = &w->pool[i];
        f32 was[3], pull[3];
        if (!p->alive || p->run != run || p->prun != prun || p->em != (em | MFX_KID)) continue;
        if (p->alive > 1 || p->age >= p->life) { p->alive = 0; continue; }
        p->age++;
        if (odd && stays) mfx_axes(e, p->er, ER);
        for (k = 0; k < 3; k++) { was[k] = p->pos[k]; pull[k] = MF32(e, 0xF0 + 4 * k); p->pos[k] += p->vel[k]; }
        if (does & 1 << 16) for (k = 0; k < 3; k++) p->vel[k] *= MF32(e, 0xFC);
        if (does & 1 << 17) {
            if (MU32(e, 0x3F8) & 2) mfx_into(stays ? &p->born : place, ER, pull);
            for (k = 0; k < 3; k++) p->vel[k] += pull[k];
        }
        if (does & 1 << 18) for (k = 0; k < 3; k++) p->rot[k] += p->rotv[k];
        if (does & 1 << 19) for (k = 0; k < 3; k++) p->rotv[k] *= MF32(e, 0xEC);
        mfx_fields(e, m, p, place, r, cam, ER);
        for (k = 0; k < 3; k++) was[k] = p->pos[k] - was[k];
        if ((does & 1 << 21) && (mfx_abs(was[0]) > 1e-4f || mfx_abs(was[1]) > 1e-4f || mfx_abs(was[2]) > 1e-4f))
            for (k = 0; k < 3; k++) p->way[k] = was[k];
    }
}

/* Does an emitter give birth in this step? As in Ultra Sun's program (0x298EB8 to 0x2990B0): while start <= time < end. After each
 * time it draws its number (+0x38 and a random part of +0x3C), lets so many steps go by and gives birth in the step after them; until
 * its first birth it tries in every step, and that first step counts already. (The library's own count of the particles says
 * the same, 0x295584: life / (every + 1) + 1.) One step too early, or a birth in the end's own step too, and "every
 * 1" would make twice the particles, and a single flash would be born twice, one on the other. */
static u32 mfx_due(const u8* e, MfxEm* m)
{
    const s32 from = (s32)MU32(e, 0x30), to = (s32)MU32(e, 0x34);
    if (!colo_mfx_clock()) return m->time >= m->next && m->time <= to && m->time >= from;
    if (m->time < from || m->time >= to) return 0;
    if (m->gap == 0) return 1;
    if (m->gap <= m->went) { m->went = 0; return 1; }
    m->went++;
    return m->next == 0;
}

/* one birth: as many as its rate gives (the rest of it kept for the next) -> how many */
static s32 mfx_born(u8* ptc, u8* e, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, const MfxPlace* place, const MfxPlace* there, MfxRun* r, u32 cam, u32 one)
{
    const f32 rate = mfx_pkey(ptc, e, m, 0, MF32(e, 0x40));
    s32 n;
    m->acc += rate;
    if (colo_mfx_clock() && m->time == 0 && m->acc < 1.0f && rate != 0.0f) m->acc = 1.0f;   /* (the first moment has one at least: 0x28B1CC) */
    n = (s32)m->acc;
    m->acc -= (f32)n;
    if (!colo_mfx_births()) while (n > 0) { mfx_emit_before(ptc, e, m, w, run, prun, em, there); n--; }
    if (one && n > 0) n = 1;
    m->many = n > 0 ? (u32)n : 0;
    if (m->many) {
        f32 gone[3] = { 0.0f, 0.0f, 0.0f };
        if (MF32(e, 0x1FC) != 0.0f) mfx_gone(r, e, m, place, cam, gone);
        for (m->nth = 0; m->nth < m->many; m->nth++) mfx_emit(ptc, e, m, w, run, prun, em, there, gone);
    }
    return n;
}
/* Some emitters do not bear by time but by the way they go (+0x1F5 bit 0): a flying thing's smoke, sparks and stream. Ultra Sun's program
 * at 0x298850: a step's way, at most +0x338 of it, is added up, and for each +0x334 there is a birth, laid along that way from where the
 * emitter stood to where it stands. Its first step bears once. Both numbers are the script's centimetres and so
 * is the way here: a flight over our longer field has as many as over the script's own. A jump counts no more than the most of a step,
 * and none where the field itself changes under it (zfx_leave). They never take the last quarter of the pool from the others. */
static u32 mfx_along(u8* ptc, u8* e, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, u32 bears, const MfxPlace* place, MfxRun* r, u32 cam)
{
    const f32 unit = cam ? 1.0f : mfx_k(r) * MFX_CM, each = MF32(e, 0x334), most = MF32(e, 0x338);
    f32 v[3], t[3], at[3], back[3] = { 0.0f, 0.0f, 0.0f }, way = 0.0f;
    u32 k, any = 0;
    for (k = 0; k < 3; k++) v[k] = (MF32(e, 0x68 + 4 * k) + m->et[k]) * place->size[k];
    for (k = 0; k < 3; k++) t[k] = place->turn[k][0] * v[0] + place->turn[k][1] * v[1] + place->turn[k][2] * v[2];
    at[0] = place->at[0] + (cam ? t[0] : (t[0] * r->ahead[2] + t[2] * r->ahead[0]) * unit);
    at[1] = place->at[1] + t[1] * unit;
    at[2] = place->at[2] + (cam ? t[2] : (t[2] * r->ahead[2] - t[0] * r->ahead[0]) * unit);
    if (bears && m->time >= (s32)MU32(e, 0x30) && m->time < (s32)MU32(e, 0x34)) {
        s32 n = 1;
        if (m->seen) {
            if (mfx_abs(m->unit - unit) < 1e-4f * unit) {
                for (k = 0; k < 3; k++) back[k] = m->stood[k] - at[k];
                way = mfx_len(back) / unit;
            }
            if (way > most) way = most;
            m->owed += way;
            n = (s32)(m->owed / each);
        }
        for (; n > 0; n--) {
            MfxPlace there = *place;
            if (m->seen) {
                m->owed -= each;
                if (way > 0.0f) for (k = 0; k < 3; k++) there.at[k] += back[k] * m->owed / way;
            }
            if (w->top <= MFX_POOL - MFX_POOL / 4 && mfx_born(ptc, e, m, w, run, prun, em, place, &there, r, cam, 0) > 0) any = 1;
        }
    }
    for (k = 0; k < 3; k++) m->stood[k] = at[k];
    m->unit = unit;
    return any;
}

/* one 30th of a second of an emitter and its particles */
static void mfx_pstep(u8* ptc, u8* e, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, u32 emitting, const MfxPlace* place, MfxRun* r, u32 cam)
{
    MfxP* pool = w->pool;
    /* bit 0 a complex emitter, bit 1 its gravity pulls along the script's axes, bit 3 it goes on while its set fades (0x298E48),
     * bit 15 its turn and place are picked anew after every birth */
    const u32 more = MU32(e, 0x3F8), odd = mfx_odd(e);
    u8* const kid = mfx_kids_of(ptc, e);
    const u32 bears = emitting || ((more & 8) && m->fade > 0.0f), far = (MU8(e, 0x1F5) & 1) && MF32(e, 0x334) > 0.0f && colo_mfx_way();
    f32 ER[3][3];
    u32 i, k;
    if (far) {
        if (mfx_along(ptc, e, m, w, run, prun, em, bears, place, r, cam) && odd && (more & 0x8000) && colo_mfx_births()) mfx_shift(e, m);
    } else if (bears && mfx_due(e, m)) {
        const s32 n = mfx_born(ptc, e, m, w, run, prun, em, place, place, r, cam, MU8(e, 0x1F5) & 1);   /* (without the numbers of its way: one at a time) */
        s32 step = (s32)MU32(e, 0x38);
        step += (s32)MU32(e, 0x3C) > 0 ? mfx_randn(m, (s32)MU32(e, 0x3C)) : 0;
        if (n > 0) m->next = -1;
        m->gap = step;
        if (!colo_mfx_clock()) m->next = step ? m->time + (step + (MU32(e, 0x38) == 0 ? 1 : 0) > 1 ? step + (MU32(e, 0x38) == 0 ? 1 : 0) : 1) : m->time + 1;
        if (odd && (more & 0x8000) && colo_mfx_births()) mfx_shift(e, m);
    }
    for (k = 0; k < 3; k++) m->was[k] = place->at[k];
    m->seen = 1;
    if (!emitting && MF32(e, 0x4C) > 0.0f) { m->fade -= MF32(e, 0x4C); if (m->fade < 0.0f) m->fade = 0.0f; }
    if (!emitting && (more & 1) && MU32(e, 0x44) == 0x7FFFFFFF && !(MF32(e, 0x4C) > 0.0f)) m->fade = 0.0f;   /* (endless ones end with their set: 0x29BF58) */
    mfx_axes(e, m->er, ER);
    for (i = 0; i < w->top; i++) {
        MfxP* p = &pool[i];
        f32 was[3], pull[3];
        if (!p->alive || p->run != run || p->prun != prun || p->em != em) continue;
        /* (it ends when its time is up before a step, 0x298784: a life of 5 is seen five times, one of 1 once) */
        if (p->alive > 1 || p->age >= p->life) { p->alive = 0; continue; }
        p->age++;
        if (odd && MU8(e, 0x22)) mfx_axes(e, p->er, ER);
        /* Ultra Sun's own step. A simple emitter's (its program at 0x2928A8): the way is the speed as long as that is more than
         * nothing, the particle moves, and only then gravity and the air change its speed. A complex one's (0x290D14): the air
         * slows it first, gravity pulls then; its fields come after; the way is what it has covered with all that. */
        for (k = 0; k < 3; k++) { was[k] = p->pos[k]; pull[k] = MF32(e, 0xF0 + 4 * k); }
        if (more & 2) mfx_into(MU8(e, 0x22) ? &p->born : place, ER, pull);
        if (!(more & 1) && (mfx_abs(p->vel[0]) > 1e-4f || mfx_abs(p->vel[1]) > 1e-4f || mfx_abs(p->vel[2]) > 1e-4f))
            for (k = 0; k < 3; k++) p->way[k] = p->vel[k];
        for (k = 0; k < 3; k++) {
            p->pos[k] += p->vel[k];
            p->vel[k] = more & 1 ? p->vel[k] * MF32(e, 0xFC) + pull[k] : (p->vel[k] + pull[k]) * MF32(e, 0xFC);
        }
        mfx_fields(e, m, p, place, r, cam, ER);
        for (k = 0; k < 3; k++) was[k] = p->pos[k] - was[k];
        if ((more & 1) && (mfx_abs(was[0]) > 1e-4f || mfx_abs(was[1]) > 1e-4f || mfx_abs(was[2]) > 1e-4f))
            for (k = 0; k < 3; k++) p->way[k] = was[k];
        for (k = 0; k < 3; k++) { p->rot[k] += p->rotv[k]; p->rotv[k] *= MF32(e, 0x230); }
        if (p->ribbon) {
            MfxRibbon* rb = &w->ribbon[p->ribbon - 1];
            const u32 most = MU8(e, 0x3E4) ? (MU8(e, 0x3E4) < MFX_KNOTS ? MU8(e, 0x3E4) : MFX_KNOTS) : 20;   /* (the 3DS's count: file 5) */
            const MfxPlace* const b = MU8(e, 0x22) ? &p->born : place;
            f32 pw, ph, alpha, cols[2][3];
            MfxKnot* kn;
            rb->head = (u8)(rb->head ? rb->head - 1 : MFX_KNOTS - 1);
            kn = &rb->k[rb->head];
            mfx_pwhere(r, e, m, p, place, cam, kn->at);
            mfx_plook(ptc, e, m, p, &pw, &ph, &alpha, cols);
            kn->wide = pw * mfx_abs(b->size[0]) * (cam ? 1.0f : mfx_k(r) * MFX_CM);
            if (rb->n < most) rb->n++;
        }
        if (kid) mfx_bear(ptc, e, kid, m, w, run, prun, em, p, place);
    }
    if (kid) mfx_kids_step(kid, m, w, run, prun, em, place, r, cam);   /* (also those born just now) */
    m->time++;
}

static void mfx_pplace(u8* file, MfxRun* r, u32 id, s32 frame, f32* pos, f32* turn, f32* size);
/* where a set (its start event) stands at a frame */
static void mfx_pstand(u8* file, MfxRun* r, u8* ev, s32 frame, MfxPlace* o)
{
    f32 pos[3], turn[3];
    u32 k;
    mfx_pplace(file, r, MU8(ev, 5), frame, pos, turn, o->size);
    mfx_rot_xyz(turn, o->turn);
    if (MU8(ev, 6) == 1) for (k = 0; k < 3; k++) o->at[k] = pos[k];
    else {
        const f32* from = mfx_stood(r, MU8(ev, 7), MU16(ev, 10));
        if (from) mfx_offset_from(r, from, pos, o->at); else mfx_offset(r, MU8(ev, 7), pos, o->at);
#ifdef MFX_Z
        if (MU8(ev, 7) == 9) {
            f32 end[3], t[3], s[3];
            mfx_pplace(file, r, MU8(ev, 5), 0x7FFF, end, t, s);
            o->at[1] += mfx_aimed(r, pos[2], end[2]);
        }
#endif
    }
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
                for (k = 0; k < w->top; k++) if (w->pool[k].run == run && w->pool[k].prun == id) w->pool[k].alive = 0;
                pr->on = 0;
            }
            continue;
        }
        if (!pr->on && !pr->steps) {
            u32 s = (u32)MF32(ev, MFX_EV_V);
            if (s >= MU32(ptc, 8)) continue;
            pr->on = 1; pr->emitting = 1; pr->set = (u8)s; pr->steps = 0;
            set = mfx_pset(ptc, s);
            for (k = 0; k < MFX_PEMIT; k++) {
                MfxEm* m = &pr->em[k];
                u32 q;
                m->time = 0; m->acc = m->owed = 0.0f; m->fade = 1.0f; m->nth = m->many = m->seen = m->dirn = 0;
                m->rng = 0x9E3779B9u ^ (u32)(first * 31 + id * 977 + k * 7919 + run * 104729);
                m->next = m->went = m->gap = 0;
                if (k < MU16(set, 6)) {
                    const u8* const e = mfx_pemitter(ptc, set, k);
                    const s32 spread = (s32)MU32(e, 0x3C);
                    m->gap = (s32)MU32(e, 0x38) - (spread > 1 && colo_mfx_clock() ? mfx_randn(m, spread) : 0);
                }
                for (q = 0; q < 3; q++) m->er[q] = m->et[q] = 0.0f;
                if (k < MU16(set, 6) && mfx_odd(mfx_pemitter(ptc, set, k)) && colo_mfx_births()) mfx_shift(mfx_pemitter(ptc, set, k), m);
            }
        }
        if (!pr->on) continue;
        set = mfx_pset(ptc, pr->set);
        want = (r->frame - first) / 2 + 1;   /* (stepped once the frame it starts on: drawn, then stepped) */
        while (pr->steps < want) {
            u32 n = MU16(set, 6), j;
            {   /* (33: no more particles from this frame) */
                u32 q;
                for (q = 0; q < ne; q++) {
                    u8* sv = mfx_event(file, r->tl, q);
                    if (MU8(sv, 4) == MFX_EV_PSTOP && MU8(sv, 5) == id && first + 2 * pr->steps >= (s32)MU16(sv, 0)) pr->emitting = 0;
                }
            }
            {
                const s32 at = first + 2 * pr->steps;
                MfxPlace place;
                mfx_pstand(file, r, ev, at < r->frame ? at : r->frame, &place);
                for (j = 0; j < n && j < MFX_PEMIT; j++)
                    mfx_pstep(ptc, mfx_pemitter(ptc, set, j), &pr->em[j], w, run, id, j, pr->emitting, &place, r, MU8(ev, 6) == 1);
            }
            pr->steps++;
        }
    }
    while (w->top && !w->pool[w->top - 1].alive) w->top--;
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

/* ---- the look of a particle ----
 * Its clock is Ultra Sun's own (set at 0x28B82C, followed at 0x292AF0): the first time it is seen with just what its curves
 * begin with, the last time with what they end with, and their sections are whole steps, rounded down. */
static void mfx_key3(u8* e, u32 keys, u32 sec, u32 n, s32 t, s32 last, f32* out)
{
    const s32 s1 = last * (s32)MU32(e, sec) / 100, s2 = last * (s32)MU32(e, sec + 4) / 100;
    u32 k;
    for (k = 0; k < n; k++) {
        const f32 k0 = MF32(e, keys + 4 * k), k1 = MF32(e, keys + 4 * (n + k)), k2 = MF32(e, keys + 4 * (2 * n + k));
        if (last < 1) out[k] = k0;
        else if (t < s1) out[k] = k0 + (k1 - k0) * (f32)t / (f32)s1;
        else if (t <= s2) out[k] = k1;
        else out[k] = k1 + (k2 - k1) * (f32)(t - s2) / (f32)(last - s2);
    }
}
/* (its colours' round of `whole` steps: 0x29B218) */
static void mfx_colour3(u8* e, u32 c, s32 t, s32 whole, f32* out)
{
    const s32 s0 = (s32)MU32(e, 0x1A4 + 12 * c) * whole / 100, s1 = (s32)MU32(e, 0x1A8 + 12 * c) * whole / 100;
    const s32 s2 = (s32)MU32(e, 0x1AC + 12 * c) * whole / 100;
    u32 k, b = 0x144 + 48 * c;
    for (k = 0; k < 3; k++) {
        const f32 k0 = MF32(e, b + 4 * k), k1 = MF32(e, b + 16 + 4 * k), k2 = MF32(e, b + 32 + 4 * k);
        out[k] = t < s0 ? k0 : t < s1 ? k0 + (k1 - k0) * (f32)(t - s0) / (f32)(s1 - s0)
               : t < s2 ? k1 + (k2 - k1) * (f32)(t - s1) / (f32)(s2 - s1) : k2;
    }
}
/* what its own curves make of a particle, before its emitter's alpha and colours come to it */
static void mfx_praw(u8* ptc, u8* e, MfxEm* m, const MfxP* p, f32* w, f32* h, f32* alpha, f32 cols[2][3])
{
    const s32 t = p->age > 0 ? p->age - 1 : 0, last = p->life - 1;   /* (its time before the step just taken) */
    f32 sk[2], a[1];
    u32 k, c;
    mfx_key3(e, 0x10C, 0x124, 2, t, last, sk);
    *w = MF32(e, 0x100) * sk[0] * p->size_r * mfx_pkey(ptc, e, m, 17, 1.0f);
    *h = MF32(e, 0x104) * sk[1] * p->size_r * mfx_pkey(ptc, e, m, 18, 1.0f);
    mfx_key3(e, 0x12C, 0x138, 1, t, last, a);
    if ((MU32(e, 0x1F0) & 0x100) && MF32(e, 0x3D8) > 0.0f) {
        f32 s, cs, q;
        /* (its program at 0x28D7C8 and the table made at 0x28FA10: 128 steps a round, and a round begins at its darkest) */
        mfx_sincos(6.2831853f * ((f32)t * MF32(e, 0x3D8) / 128.0f + p->phase), &s, &cs);
        q = 1.0f - MF32(e, 0x3D4) * (0.5f + 0.5f * cs);
        if (MU32(e, 0x3DC) & 2) a[0] *= q;
        if (MU32(e, 0x3DC) & 4) { *w *= q; *h *= q; }
    }
    for (c = 0; c < 2; c++) {
        u32 ct = MU8(e, 0x140 + c);
        f32 col[3];
        if (ct == 1) for (k = 0; k < 3; k++) col[k] = MF32(e, 0x144 + 48 * c + 16 * p->pick[c] + 4 * k);
        else if (ct == 2) {
            const s32 rep = (s32)MU32(e, 0x1BC + 4 * c);
            s32 whole = rep > 1 ? p->life / rep : p->life;
            if (whole < 1) whole = p->life > 0 ? p->life : 1;
            mfx_colour3(e, c, (t + (MU8(e, 0x142 + c) ? p->chance : 0)) % whole, whole, col);
        } else for (k = 0; k < 3; k++) col[k] = MF32(e, 0x144 + 48 * c + 4 * k);
        for (k = 0; k < 3; k++) cols[c][k] = col[k];
    }
    *alpha = a[0];
}
/* and what a child's make of it (0x2902C4; the numbers of their steps from 0x29A3BC on): alpha and size come from what they begin with to
 * what it was born with, and from a step on they go to their end */
static void mfx_kid_look(u8* e, const MfxP* p, f32* w, f32* h, f32* alpha, f32 cols[2][3])
{
    const s32 n = p->age, life = p->life, out = (s32)MU32(e, 0x100), in = (s32)MU32(e, 0x104), ebb = (s32)MU32(e, 0x108);
    const s32 grown = (life - 1) * (s32)MU32(e, 0x114) / 100 ? (s32)MU32(e, 0x114) : 0;
    const s32 late = n - (out > in ? out : in), later = n - (ebb > grown ? ebb : grown);
    f32 a = p->kid.alpha, s[2];
    u32 k, c;
    if (n < in) a = MF32(e, 0xA4) + (a - MF32(e, 0xA4)) * (f32)n / (f32)in;
    if (late > 0) a += (MF32(e, 0xA0) - p->kid.alpha) * (f32)late / (f32)(life - out);
    for (k = 0; k < 2; k++) {
        const f32 from = MF32(e, 0x118 + 4 * k);
        s[k] = p->kid.size[k];
        if (grown == 1) s[k] *= from;
        else if (n < grown) s[k] *= from + (1.0f - from) * (f32)(n - 1) / (f32)(grown - 1);
        if (later > 0) s[k] += p->kid.size[k] * (MF32(e, 0x10C + 4 * k) - 1.0f) * (f32)later / (f32)(life - ebb);
    }
    *w = s[0]; *h = s[1]; *alpha = a;
    for (c = 0; c < 2; c++) for (k = 0; k < 3; k++) cols[c][k] = p->kid.colour[c][k];
}
/* (for a child `e` is its own record: the emitter's alpha, colours and tracks stand there too) */
static void mfx_plook(u8* ptc, u8* e, MfxEm* m, MfxP* p, f32* w, f32* h, f32* alpha, f32 cols[2][3])
{
    u32 k, c;
    if (p->em & MFX_KID) mfx_kid_look(e, p, w, h, alpha, cols); else mfx_praw(ptc, e, m, p, w, h, alpha, cols);
    for (c = 0; c < 2; c++) for (k = 0; k < 3; k++) {
        const f32 v = cols[c][k] * MF32(e, 0x1C8 + 12 * c + 4 * k) * MF32(e, 0x1C4) * mfx_pkey(ptc, e, m, (c ? 19 : 11) + k, 1.0f);
        cols[c][k] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
    *alpha *= MF32(e, 0x1E0) * mfx_pkey(ptc, e, m, 14, 1.0f) * m->fade;
    *alpha = *alpha < 0.0f ? 0.0f : *alpha > 1.0f ? 1.0f : *alpha;
}
/* the number of a picture in its list: 16 bytes, or up to 32 half bytes (0x80 with the count; all 0xFF: each its own number) */
static u32 mfx_pcell(const u8* s, u32 q)
{
    if (!(MU8(s, 3) & 0x80)) return MU8(s, 0x2C + (q < 16 ? q : 15));
    return MU8(s, 0x2C) == 0xFF ? q : MU8(s, 0x2C + (q >> 1 & 15)) >> (q & 1 ? 0 : 4) & 15;
}
static void mfx_puv(u8* e, MfxP* p, u32 slot, f32 uv[4][2])
{
    u8* s = e + 0x240 + 0x40 * slot;
    f32 su = MF32(s, 8), sv = MF32(s, 12), ou, ov, sc[2], scale[2], rot, cs, sn;
    u32 dx = MU8(s, 0) ? MU8(s, 0) : 1, pm = MU8(s, 2), cnt = MU8(s, 3) ? MU8(s, 3) : 1;
    u32 per = MU16(s, 4) ? MU16(s, 4) : 1, cell = 0, an = MU8(s, 7), k;
    static const f32 corner[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
    const f32 still[5] = { 0.0f, 0.0f, p->pick[0] ? -1.0f : 1.0f, p->pick[1] ? -1.0f : 1.0f, 0.0f };
    const f32* const own = p->em & MFX_KID ? still : p->uv[slot];   /* (a child's picture stands still, mirrored or not) */
    const u32 t = p->age > 0 ? (u32)p->age - 1 : 0;   /* (0x29852C: the time before the step just taken) */
    cnt = cnt & 0x80 ? cnt & 0x7F : cnt > 16 ? 16 : cnt;
    if (cnt < 1) cnt = 1;
    if (pm == 1) { u32 q = p->life > 0 ? t * cnt / (u32)p->life : 0; cell = mfx_pcell(s, q < cnt ? q : cnt - 1); }
    else if (pm == 2) cell = mfx_pcell(s, (t / per + (MU8(s, 0x26) ? p->chance : 0)) % cnt);
    else if (pm == 4) { u32 q = t / per; cell = mfx_pcell(s, q < cnt ? q : cnt - 1); }
    else if (pm == 3) cell = p->cell[slot];
    /* (a step is what the quad shows of the picture, not one of its divisions: a ring of eight cells is divided into 16 by 2
     * with two of them shown, and the list a mirrored quarter glow still has moves it by whole mirrored pictures) */
    ou = (f32)(cell % dx) * su; ov = (f32)(cell / dx) * sv;
    sc[0] = own[0]; sc[1] = own[1];
    scale[0] = own[2]; scale[1] = own[3];
    rot = own[4];
    if (an == 1 || an == 4) { sc[0] += MF32(s, 0x10) * p->age; sc[1] += MF32(s, 0x14) * p->age; }
    if (an == 2 || an == 4) { scale[0] += MF32(s, 0x18) * p->age; scale[1] += MF32(s, 0x1C) * p->age; }
    if (an == 3 || an == 4) rot += MF32(s, 0x20) * p->age;
    mfx_sincos(rot, &sn, &cs);
    if (colo_mfx_scroll()) {
        /* Ultra Sun's vertex shader for boards (0x608A80 and the eleven after it): the corner is mirrored, turned, then drawn out by the picture's repeats and
         * its own scale less one; and a push goes up while cells are counted down (0x292D30, 0x293E1C: taken off the cell's place) */
        const f32 fu = p->em & MFX_KID ? su : su - 1.0f + scale[0], fv = p->em & MFX_KID ? sv : sv - 1.0f + scale[1];
        for (k = 0; k < 4; k++) {
            const f32 u = (corner[k][0] - 0.5f) * (p->em & MFX_KID ? scale[0] : 1.0f), v = (corner[k][1] - 0.5f) * (p->em & MFX_KID ? scale[1] : 1.0f);
            uv[k][0] = (u * cs - v * sn) * fu + 0.5f * su + sc[0] + ou;
            uv[k][1] = (u * sn + v * cs) * fv + 0.5f * sv - sc[1] + ov;
        }
        return;
    }
    for (k = 0; k < 4; k++) {
        f32 u = (corner[k][0] - 0.5f) * su * scale[0], v = (corner[k][1] - 0.5f) * sv * scale[1], x = u * cs - v * sn, y = u * sn + v * cs;
        uv[k][0] = x + 0.5f * su + sc[0] + ou;
        uv[k][1] = y + 0.5f * sv + sc[1] + ov;
    }
}

/* ---- drawing ---- */
static u8 mfx_u8(f32 x) { return (u8)(x <= 0.0f ? 0 : x >= 1.0f ? 255 : (u32)(x * 255.0f + 0.5f)); }

/* An emitter's state: its textures, the 3DS's own combiner, its blend and depth test. The combiner is read from the stages the
 * emitter has (the PICA200's registers from 0x2C8), which all come to these steps:
 *   texel = picture 0, or picture 1 with it (times, plus, minus), colour and alpha each their own way; each picture's alpha
 *           is its alpha or its red; a constant there is 1
 *   colour = texel * C0,  + (1 - texel) * C1 or + C1;  or the vertex's colour alone
 *   alpha = texel * a,  or the dissolve: (texel - (1 - a)) * 2
 * each clamped to 0..1 as it is there, in eight bits like there. */
enum { MFX_PSRC_TEX0 = 3, MFX_PSRC_TEX1 = 4, MFX_PSRC_ONE = 14 };
static void mfx_pstage(u32 st, u32 tex, u32 chan, u32 swap)
{
    GXSetTevOrder(st, tex, tex, chan);
    GXSetTevSwapMode(st, 0, swap);
    GXSetTevDirect(st);
    GXSetTevKColorSel(st, 0);   /* (GX_TEV_KCSEL_1, GX_TEV_KASEL_1) */
    GXSetTevKAlphaSel(st, 0);
    GXSetTevColorOp(st, 0, 0, 0, 1, 0);
    GXSetTevAlphaOp(st, 0, 0, 0, 1, 0);
}
static void mfx_pmaterial(u8* ptc, u8* e)
{
    MfxTexObj obj;
    const u32 s0 = MU32(e, 0x2C8), o0 = MU32(e, 0x2CC), c0 = MU32(e, 0x2D0);
    const u32 cop = c0 & 15, aop = (c0 >> 16) & 15, csrc[2] = { s0 & 15, (s0 >> 4) & 15 }, asrc[2] = { (s0 >> 16) & 15, (s0 >> 20) & 15 };
    const u32 red[2] = { ((o0 >> 12) & 7) == 2, ((o0 >> 16) & 7) == 2 };
    const u32 cc = MU16(e, 0x2E), blend = MU8(e, 0x24), depth = MU8(e, 0x25), dissolve = ((MU32(e, 0x2E4) >> 16) & 15) == 5;
    u32 t, st = 0, unit[2] = { 0xFF, 0xFF }, grey[2] = { 0, 0 }, n = 0;
    for (t = 0; t < 2; t++) {
        s16 ti = (s16)MU16(e, 0x2A + 2 * t);
        u8* sl = e + 0x240 + 0x40 * t;
        u8* tex;
        if (ti < 0 || (u32)ti >= MU32(ptc, 0x18)) continue;
        tex = ptc + MU32(ptc, 0x1C) + 16 * (u32)ti;
        GXInitTexObj(&obj, ptc + MU32(tex, 12), MU16(tex, 0), MU16(tex, 2), MU32(tex, 4), MU8(sl, 0x24), MU8(sl, 0x25), 0);
        GXInitTexObjLOD(&obj, MU8(sl, 0x27) ? 0 : 1, MU8(sl, 0x27) ? 0 : 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
        GXLoadTexObj(&obj, n);
        GXSetTexCoordGen2(n, 1, 4 + t, 60, 0, 125);
        grey[t] = MU32(tex, 4) == 1;   /* (kept without an alpha: it is 1) */
        unit[t] = n++;
    }
    GXSetNumTexGens((u8)n);
    /* the first of the two, then the second with it */
    for (t = 0; t < 2; t++) {
        const u32 cs = t && !cop ? MFX_PSRC_ONE : csrc[t], as = t && !aop ? MFX_PSRC_ONE : asrc[t];   /* (only what is asked for) */
        const u32 ct = cs == MFX_PSRC_TEX0 ? 0 : cs == MFX_PSRC_TEX1 ? 1 : 2, at = as == MFX_PSRC_TEX0 ? 0 : as == MFX_PSRC_TEX1 ? 1 : 2;
        const u32 pic = ct < 2 ? ct : at < 2 ? at : 0;
        /* (a picture that is not there and a constant are both 1) */
        const u32 c = ct < 2 && unit[ct] != 0xFF ? 8 : 12, al = at < 2 && unit[at] != 0xFF && at == pic && (red[t] || !grey[at]) ? 4 : 6;
        if (t && !cop && !aop) break;
        mfx_pstage(st, unit[pic], 4, red[t] ? 3 : 0);
        if (!t) {
            GXSetTevColorIn(st, 15, 15, 15, c);
            GXSetTevAlphaIn(st, 7, 7, 7, al);
        } else {
            if (cop == 1) GXSetTevColorIn(st, 15, c, 0, 15);
            else if (cop) GXSetTevColorIn(st, c, 15, 15, 0);
            else GXSetTevColorIn(st, 15, 15, 15, 0);
            GXSetTevColorOp(st, cop == 5, 0, 0, 1, 0);
            if (aop == 1) GXSetTevAlphaIn(st, 7, al, 0, 7);
            else if (aop) GXSetTevAlphaIn(st, al, 7, 7, 0);
            else GXSetTevAlphaIn(st, 7, 7, 7, 0);
            GXSetTevAlphaOp(st, aop == 5, 0, 0, 1, 0);
        }
        st++;
    }
    /* colour 1 (the second channel) into register 0: (1 - texel) * C1, or C1 as it is */
    if (cc == 2 || cc == 3) {
        mfx_pstage(st, 0xFF, 5, 0);
        if (cc == 2) GXSetTevColorIn(st, 10, 15, 0, 15);
        else GXSetTevColorIn(st, 15, 15, 15, 10);
        GXSetTevColorOp(st, 0, 0, 0, 1, 1);
        GXSetTevAlphaIn(st, 7, 7, 7, 0);
        st++;
    }
    /* colour 0 and the particle's alpha (the first channel); without a combiner colour 0 as it is */
    mfx_pstage(st, 0xFF, 4, 0);
    if (cc) GXSetTevColorIn(st, 15, 0, 10, cc == 2 || cc == 3 ? 2 : 15);
    else GXSetTevColorIn(st, 15, 15, 15, 10);
    if (dissolve) {
        GXSetTevAlphaIn(st, 6, 7, 5, 0);
        GXSetTevAlphaOp(st, 1, 0, 1, 1, 0);
    } else GXSetTevAlphaIn(st, 7, 0, 5, 7);
    st++;
    if (blend == 2 && depth != 2) {   /* (GX subtracts the source as it is: its colour times its alpha first) */
        mfx_pstage(st, 0xFF, 0xFF, 0);
        GXSetTevColorIn(st, 15, 0, 1, 15);
        GXSetTevAlphaIn(st, 7, 7, 7, 0);
        st++;
    }
    GXSetNumTevStages((u8)st);
    GXSetZCompLoc(0);
    if (depth == 2) {                 /* solid: stones, leaves, dust with an outline (its alpha over a half, into the depths) */
        GXSetBlendMode(0, 1, 0, 0);
        GXSetZMode(1, 3, 1);
        GXSetAlphaCompare(4, 0x80, 0, 7, 0);
        return;
    }
    if (blend == 1) GXSetBlendMode(1, 4, 1, 0);
    else if (blend == 2) GXSetBlendMode(3, 1, 1, 0);
    else if (blend == 3) GXSetBlendMode(1, 0, 2, 0);
    else GXSetBlendMode(1, 4, 5, 0);
    if (depth) GXSetZMode(0, 7, 0); else GXSetZMode(1, 3, 0);
    GXSetAlphaCompare(4, 0, 0, 7, 0);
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

/* a set's place, turn and size at a frame, from its events: each goes evenly from the last one's to its own over its frames */
static void mfx_pplace(u8* file, MfxRun* r, u32 id, s32 frame, f32* pos, f32* turn, f32* size)
{
    u8* tl = r->tl;
    u32 i, ne = MU16(tl, 2), k;
    f32 w[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    pos[0] = pos[1] = pos[2] = 0.0f; turn[0] = turn[1] = turn[2] = 0.0f; size[0] = size[1] = size[2] = 1.0f;
    for (i = 0; i < ne; i++) {
        u8* ev = mfx_event(file, tl, i);
        u32 kind;
        if ((s32)MU16(ev, 0) > frame) break;   /* (they lie by their first frame) */
        kind = MU8(ev, 4);
        if (MU8(ev, 5) != id || kind < MFX_EV_PPLACE || kind > MFX_EV_PTALL) continue;
        if (kind == MFX_EV_PPLACE) mfx_toward(pos, ev, MFX_EV_V, 3, frame);
        else if (kind == MFX_EV_PTURN) mfx_toward(turn, ev, MFX_EV_V, 3, frame);
        else if (kind == MFX_EV_PSCALE) mfx_toward(size, ev, MFX_EV_V, 3, frame);
        else if (kind == MFX_EV_PTALL) mfx_toward(w, ev, MFX_EV_V, 6, frame);
    }
    if (r->tall) mfx_grown(w, pos);
    for (k = 0; k < 3; k++) turn[k] *= 0.017453293f;
}

/* ---- the floor ----
 * A picture that faces the camera reaches under the floor as soon as its middle is lower than half its height. The arena's
 * floor cut it there along a straight line. What would lie under the floor is laid on the floor instead, along the line of
 * sight, so that it stays where it is in the picture and still goes behind whatever stands in front of it; and it fades
 * with how far under the floor it would have been, against the picture's own width (a round glow keeps nearly all of its
 * lower half, a narrow ray ends at the floor). Pictures that lie on the floor are raised off it by the same rule. */
typedef struct { f32 up[3], eye, lift; u32 on; } MfxFloor;
#define MFX_FLOOR_LIFT 0.25f
static void mfx_floor(f32 view[3][4], f32 height, MfxFloor* f)
{
    u32 k;
    f->eye = -height;
    for (k = 0; k < 3; k++) { f->up[k] = view[k][1]; f->eye -= view[k][1] * view[k][3]; }
    f->lift = MFX_FLOOR_LIFT;
    f->on = f->eye > 4.0f * f->lift;
}
/* the floor under a place of the world: that of the one of the two that stands nearer */
static f32 mfx_floor_at(MfxRun* r, const f32* p)
{
#ifdef MFX_Z
    if (r == &zfx_run) {
        const f32* a = zfx_nodes[7];
        const f32* b = zfx_nodes[8];
        if (!p) return a[1] > b[1] ? a[1] : b[1];
        return (p[0] - a[0]) * (p[0] - a[0]) + (p[2] - a[2]) * (p[2] - a[2]) <= (p[0] - b[0]) * (p[0] - b[0]) + (p[2] - b[2]) * (p[2] - b[2]) ? a[1] : b[1];
    }
#endif
    (void)p;
    return r->feet[1];
}
/* The ground of a Z-Move's own land (the source's "..._mount": floor and mountains) where its script has lifted it: Gigavolt Havoc
 * does, by 36 cm, for its last shot from above. What is laid on the floor lay under that ground, and every light at the target
 * ended in one straight line across the whole picture. */
static f32 mfx_land(u8* file, MfxRun* r)
{
    f32 high = -1e9f;
#ifdef MFX_Z
    static const u8 land[6] = { '_', 'm', 'o', 'u', 'n', 't' };
    const u32 n = r == &zfx_run ? MU16(r->tl, 0) : 0;
    u32 i, k, len;
    for (i = 0; i < n; i++) {
        u8* const in = file + MU32(r->tl, 4) + 32 * i;
        const u8* name;
        const f32* from;
        f32 off[3], at[3];
        if (!MU16(in, 0x1C) || r->frame < (s32)MU16(in, 2) || r->frame > (s32)MU16(in, 4) || MU8(in, 8) == MFX_AT_CAMERA) continue;
        name = mfx_part(file, MU16(in, 0));
        for (len = 0; len < 32 && name[len]; len++) ;
        for (k = 0; k < 6 && len >= 6 && name[len - 6 + k] == land[k]; k++) ;
        if (k < 6) continue;
        off[0] = MF32(in, 0x0C); off[1] = MF32(in, 0x10); off[2] = MF32(in, 0x14);
        mfx_key(file, in, MFX_KEY_PLACE, 0xFFFF, 0xFF, r->frame, off, 3);
        if (off[1] < MF32(in, 0x10) + 10.0f) continue;
        if (r->tall) {
            f32 w[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            mfx_key(file, in, MFX_KEY_USER, 0xFFFF, 0xFF, r->frame, w, 3);
            mfx_key(file, in, MFX_KEY_TARGET, 0xFFFF, 0xFF, r->frame, w + 3, 3);
            mfx_grown(w, off);
        }
        from = mfx_stood(r, MU8(in, 8), MU16(in, 0x1E));
        if (from) mfx_offset_from(r, from, off, at); else mfx_offset(r, MU8(in, 8), off, at);
        if (at[1] > high) high = at[1];
    }
#else
    (void)file; (void)r;
#endif
    return high;
}
static void mfx_pvertex(const f32* at, const f32* uv0, const f32* uv1, const u8* c0, const u8* c1, u8 a)
{
    GXPosition3f32(at[0], at[1], at[2]);
    GXColor4u8(c0[0], c0[1], c0[2], a);
    GXColor4u8(c1[0], c1[1], c1[2], a);
    GXTexCoord2f32(uv0[0], uv0[1]);
    GXTexCoord2f32(uv1[0], uv1[1]);
}
/* how much is left of what lies this high (fall: how far under the floor it is gone) */
static f32 mfx_floor_left(f32 h, f32 fall)
{
    const f32 u = fall > 0.0f && h < 0.0f ? -h / fall : 0.0f;
    return u >= 1.0f ? 0.0f : 1.0f - u * u * (3.0f - 2.0f * u);
}
/* a corner laid on the floor when it is under it, and how much of it is left there */
static f32 mfx_on_floor(const MfxFloor* f, f32* at, f32 fall)
{
    const f32 h = f->up[0] * at[0] + f->up[1] * at[1] + f->up[2] * at[2] + f->eye;
    f32 q;
    u32 k;
    if (h >= f->lift) return 1.0f;
    q = (f->eye - f->lift) / (f->eye - h);
    for (k = 0; k < 3; k++) at[k] *= q;
    return mfx_floor_left(h, fall);
}
/* A quad (its corners as mfx_puv has them), some of it under the floor. It is drawn in rows between lines of one height: what stands
 * above the floor stays as it is, a line under it goes to the floor along the line of sight, whole and with nothing before the
 * floor (a row brought nearer as a whole came before whoever stands in the light, and a straight edge went across a dress).
 * The corners of a piece are then no longer as far away as each other, and GX, which goes by that, draws the picture bent
 * inside each triangle: with rows a quarter nearer at their lower edge smoke had a hem like waves on water. The bend is a
 * quarter of that share of the piece's width, so a row is a twelfth and a wide picture is divided across: under a hundredth of
 * the screen everywhere. */
#define MFX_ROWS 48
#define MFX_ROW_NEAR 0.08f
#define MFX_COLUMNS 8
typedef struct { f32 at[2][3], uv[2][4]; u8 a; } MfxRow;
static MfxRow mfx_rows[MFX_ROWS];
/* the line of height h through a quad, from its falling side to its rising one, laid on the floor when it is under it;
 * low: the quad's lowest line. -> 0: there is none */
static u32 mfx_row(const MfxFloor* f, f32 pts[4][3], const f32* tall, f32 uv0[4][2], f32 uv1[4][2], f32 h, u32 low, MfxRow* row)
{
    const f32 q = h < f->lift ? (f->eye - f->lift) / (f->eye - h) : 1.0f;
    u32 i, k, found = 0;
    for (i = 0; i < 4; i++) {
        const u32 j = (i + 1) & 3, from = low ? tall[i] > h : tall[i] >= h, to = low ? tall[j] > h : tall[j] >= h, e = from ? 0 : 1;
        f32 t;
        if (from == to) continue;
        t = (tall[i] - h) / (tall[i] - tall[j]);
        for (k = 0; k < 3; k++) row->at[e][k] = (pts[i][k] + (pts[j][k] - pts[i][k]) * t) * q;
        for (k = 0; k < 2; k++) {
            row->uv[e][k] = uv0[i][k] + (uv0[j][k] - uv0[i][k]) * t;
            row->uv[e][2 + k] = uv1[i][k] + (uv1[j][k] - uv1[i][k]) * t;
        }
        found |= 1u << e;
    }
    return found == 3;
}
static void mfx_row_vertex(const MfxRow* row, f32 t, const u8* c0, const u8* c1)
{
    f32 at[3], uv[4];
    u32 k;
    for (k = 0; k < 3; k++) at[k] = row->at[0][k] + (row->at[1][k] - row->at[0][k]) * t;
    for (k = 0; k < 4; k++) uv[k] = row->uv[0][k] + (row->uv[1][k] - row->uv[0][k]) * t;
    mfx_pvertex(at, uv, uv + 2, c0, c1, row->a);
}
static void mfx_floor_quad(const MfxFloor* f, f32 pts[4][3], f32 uv0[4][2], f32 uv1[4][2], const u8* c0, const u8* c1, f32 alpha, f32 fall)
{
    static const u8 strip[4] = { 0, 1, 3, 2 };
    const f32 even = (f->lift + fall) / 6.0f;
    f32 tall[4], low = 1e9f, high = -1e9f, top, last, wide = 0.0f;
    u32 k, n = 0, i, across;
    for (k = 0; k < 4; k++) {
        tall[k] = f->up[0] * pts[k][0] + f->up[1] * pts[k][1] + f->up[2] * pts[k][2] + f->eye;
        if (tall[k] < low) low = tall[k];
        if (tall[k] > high) high = tall[k];
    }
    if (high <= -fall) return;                   /* (all of it gone) */
    if (high - low < 0.004f) {                   /* (it lies level: one distance, nothing bent) */
        GXBegin(0x98, 7, 4);
        mfx_pass_bytes += 4 * 36;
        for (k = 0; k < 4; k++) {
            f32 at[3];
            for (i = 0; i < 3; i++) at[i] = pts[strip[k]][i];
            i = mfx_u8(alpha * mfx_on_floor(f, at, fall));
            mfx_pvertex(at, uv0[strip[k]], uv1[strip[k]], c0, c1, (u8)i);
        }
        GXEnd();
        return;
    }
    for (k = 0, top = high, last = low; k < 4; k++) {   /* (two corners as good as level are one line, not a point and a line) */
        if (tall[k] > high - 0.001f && tall[k] < top) top = tall[k];
        if (tall[k] < low + 0.001f && tall[k] > last) last = tall[k];
    }
    if (last < -fall) last = -fall;
    for (;;) {
        f32 next = last;
        if (mfx_row(f, pts, tall, uv0, uv1, top, top <= last, &mfx_rows[n])) mfx_rows[n++].a = mfx_u8(alpha * mfx_floor_left(top, fall));
        if (top <= last || n == MFX_ROWS) break;
        for (k = 0; k < 4; k++) if (tall[k] < top - 0.001f && tall[k] > next) next = tall[k];   /* (a corner has a line of its own) */
        if (top > f->lift + 0.001f) { if (next < f->lift) next = f->lift; }
        else {
            const f32 near = MFX_ROW_NEAR * (f->eye - top), step = near < even ? near : even;
            if (next < top - step && n < MFX_ROWS - 2) next = top - step;
        }
        top = next < last + 0.001f ? last : next;
    }
    if (n < 2) return;
    for (i = 0; i < n; i++) {                    /* (the widest row, as the camera sees it) */
        const f32* const a = mfx_rows[i].at[0];
        const f32* const b = mfx_rows[i].at[1];
        const f32 za = a[2] < -0.01f ? a[2] : -0.01f, zb = b[2] < -0.01f ? b[2] : -0.01f;
        const f32 is = mfx_abs(a[0] / za - b[0] / zb) + mfx_abs(a[1] / za - b[1] / zb);
        if (is > wide) wide = is;
    }
    across = wide < (f32)MFX_COLUMNS / 28.0f ? 1 + (u32)(28.0f * wide) : MFX_COLUMNS;
    if (across > MFX_COLUMNS) across = MFX_COLUMNS;
    i = (n - 1) * (2 * across + 2) + 2 * (n - 2);
    GXBegin(0x98, 7, (u16)i);
    mfx_pass_bytes += i * 36;
    for (i = 0; i + 1 < n; i++) {                /* (one strip: from the end of a row to the start of the next by two corners more) */
        if (i) mfx_row_vertex(&mfx_rows[i], 0.0f, c0, c1);
        for (k = 0; k <= across; k++) {
            const f32 t = (f32)k / (f32)across;
            mfx_row_vertex(&mfx_rows[i], t, c0, c1);
            mfx_row_vertex(&mfx_rows[i + 1], t, c0, c1);
        }
        if (i + 2 < n) mfx_row_vertex(&mfx_rows[i + 1], 1.0f, c0, c1);
    }
    GXEnd();
}

/* a ribbon: knots of the view's space, the newest first, each with its width, colours and alpha; across it the picture's
 * width, along it its height (its top at the head). It faces the camera (kind 0) or lies along an axis of its emitter (kind
 * 1: axis, the view's); cross: a second one upright on the first */
typedef struct { f32 at[3], wide, alpha; u8 c0[3], c1[3]; } MfxBead;
static MfxBead mfx_beads[MFX_KNOTS];
/* The order in which an emitter's particles are drawn. The 3DS puts a new one at the head of its emitter's list and draws from
 * the head on: the youngest lies under all the older ones. A few emitters (bit 10 of their flags in the 3DS's file; here 1 at
 * +0x1F4) put it at the end instead, and there the youngest lies on top. -> how many, their places in the pool in mfx_line */
static u16 mfx_line[MFX_POOL];
static u32 mfx_queue(const MfxPWork* w, u32 run, u32 id, u32 em, u32 oldest)
{
    u32 q, n = 0, k;
    for (q = w->top; q-- > 0;) {
        const MfxP* p = &w->pool[q];
        if (!p->alive || p->run != run || p->prun != id || p->em != em) continue;
        for (k = n++; k > 0; k--) {
            const s16 after = (s16)(u16)(p->nth - w->pool[mfx_line[k - 1]].nth);   /* (above 0: made after that one) */
            if (oldest ? after > 0 : after < 0) break;
            mfx_line[k] = mfx_line[k - 1];
        }
        mfx_line[k] = (u16)q;
    }
    return n;
}
static void mfx_ribbon(const MfxFloor* f, u32 n, f32 uv0[4][2], f32 uv1[4][2], const f32* axis, u32 cross, const f32* ends)
{
    f32 last[3] = { 1.0f, 0.0f, 0.0f };
    u32 i, k, t;
    if (n < 2) return;
    for (t = 0; t <= cross; t++) {
        GXBegin(0x98, 7, (u16)(2 * n));
        mfx_pass_bytes += 2 * n * 36;
        for (i = 0; i < n; i++) {
            const MfxBead* const b = &mfx_beads[i];
            const f32* const p = mfx_beads[i ? i - 1 : 0].at;
            const f32* const q = mfx_beads[i + 1 < n ? i + 1 : i].at;
            const f32 u = (f32)i / (f32)(n - 1), alpha = b->alpha * (ends[0] + (ends[1] - ends[0]) * u), wide = b->wide * (ends[2] + (ends[3] - ends[2]) * u);
            f32 dir[3], side[3];
            u32 e;
            for (k = 0; k < 3; k++) dir[k] = p[k] - q[k];
            if (axis) for (k = 0; k < 3; k++) side[k] = axis[k];
            else mfx_cross(dir, b->at, side);
            if (t) mfx_cross(side, dir, side);
            if (mfx_len(side) > 1e-6f) { mfx_norm(side); for (k = 0; k < 3; k++) last[k] = side[k]; }
            else for (k = 0; k < 3; k++) side[k] = last[k];
            for (e = 0; e < 2; e++) {
                f32 at[3], s0[2], s1[2], left = 1.0f;
                for (k = 0; k < 3; k++) at[k] = b->at[k] + side[k] * wide * (e ? 0.5f : -0.5f);
                for (k = 0; k < 2; k++) {
                    s0[k] = uv0[e][k] + (uv0[3 - e][k] - uv0[e][k]) * u;
                    s1[k] = uv1[e][k] + (uv1[3 - e][k] - uv1[e][k]) * u;
                }
                if (f->on) left = mfx_on_floor(f, at, b->wide);
                mfx_pvertex(at, s0, s1, b->c0, b->c1, mfx_u8(alpha * left));
            }
        }
        GXEnd();
    }
}

/* the pass a set is drawn in (32's mode): 2 behind the Pokemon, 0 among them, 4 before them, 1 before the camera */
static u32 mfx_ppass(u32 mode) { return mode == 2 ? 0 : mode == 4 ? 2 : mode == 1 ? 3 : 1; }
/* whether a run has sets of a pass now */
static u32 mfx_phas(u8* file, MfxRun* r, u32 run, u32 pass)
{
    u8* ptc = mfx_ptc(file);
    MfxPWork* w = ptc && r->tl ? mfx_pwork() : 0;
    u32 i;
    for (i = 0; w && i < MU16(r->tl, 2); i++) {
        u8* ev = mfx_event(file, r->tl, i);
        if (MU8(ev, 4) == MFX_EV_PSET && MU8(ev, 5) < MFX_PRUNS && w->prun[run][MU8(ev, 5)].on && mfx_ppass(MU8(ev, 6)) == pass) return 1;
    }
    return 0;
}
#ifdef MFX_Z
/* ---- the pictures of one emitter before and behind a Pokemon ----
 * The 3DS draws an emitter's youngest particle first and looks at no depth: a cloud that stands before a Pokemon is painted over by an
 * older one behind it, and the body holds that one back in its own outline alone. The outline then stands in the front cloud as a flat
 * patch (449). So where an emitter's pictures cover what is behind them and are tested for depth, those behind a body are drawn before those in
 * front of it; between two bodies, and from one emitter to the next, the 3DS's order is untouched. */
#define MFX_CUTS 6
static f32 mfx_cut[MFX_CUTS];                 /* how far before the lens the bodies cut the field, the farthest first (xd/zfx.inc, zfx_cuts) */
static u32 mfx_cuts;                          /* how many (0: the 3DS's order alone) */
static void mfx_apart(MfxRun* r, u8* e, const MfxEm* em, const MfxPWork* w, const MfxPlace* now, f32 view[3][4], u32 n)
{
    static u16 was[MFX_POOL];
    static u8 part[MFX_POOL];
    const u32 blend = MU8(e, 0x24);
    const f32 pull = MF32(e, 0x23C) * mfx_k(r) * MFX_CM;
    u32 i, k, c, m = 0;
    if (!mfx_cuts || n < 2 || MU8(e, 0x25) || (blend && blend != 3)) return;
    for (i = 0; i < n; i++) {
        const MfxP* p = &w->pool[mfx_line[i]];
        const MfxPlace* const b = MU8(e, 0x22) ? &p->born : now;
        f32 o[3], v[3], far;
        mfx_pwhere(r, e, em, p, now, 0, o);
        for (k = 0; k < 3; k++) v[k] = view[k][0] * o[0] + view[k][1] * o[1] + view[k][2] * o[2] + view[k][3];
        far = mfx_len(v);
        if (pull != 0.0f && far > 1e-4f) v[2] *= 1.0f - pull * (mfx_abs(b->size[0]) + mfx_abs(b->size[1]) + mfx_abs(b->size[2])) / (3.0f * far);
        for (c = 0; c < mfx_cuts && -v[2] <= mfx_cut[c]; c++) ;
        part[i] = (u8)c;
        was[i] = mfx_line[i];
    }
    for (c = 0; c <= mfx_cuts; c++) for (i = 0; i < n; i++) if (part[i] == c) mfx_line[m++] = was[i];
}
#endif
/* a run's particles of one of those passes, drawn with this camera's view (after its parts) */
#ifdef MFX_Z
/* what of a run is drawn: 0 all of it, 1 the sets on the target's feet (or put down from there), 2 those at its middle (xd/zfx.inc, once more at a further target) */
static u32 mfx_each;
/* how far from the lens the nearest of the body is that a set (its place, this view) stands before; 0: before none (xd/zfx.inc) */
static f32 zfx_before(const f32 at[3], f32 view[3][4]);
/* one large picture that faces the lens and covers what is behind it, there for a fifth of a second and more: Captivate's and Heart
 * Stamp's hearts (its size at its largest, in the data's centimetres; its picture's alpha is not asked for) */
static u32 mfx_covers(u8* e, const f32 size[3])
{
    f32 most[2] = { 0.0f, 0.0f }, a = 0.0f;
    u32 k;
    if (MU8(e, 0x20) || MU8(e, 0x24) || MU8(e, 0x25) || (s32)MU32(e, 0x44) < 12) return 0;
    for (k = 0; k < 3; k++) {
        const f32 w = MF32(e, 0x10C + 8 * k), h = MF32(e, 0x110 + 8 * k), v = MF32(e, 0x12C + 4 * k);
        if (w > most[0]) most[0] = w;
        if (h > most[1]) most[1] = h;
        if (v > a) a = v;
    }
    return a * MF32(e, 0x1E0) >= 0.7f && MF32(e, 0x100) * most[0] * mfx_abs(size[0]) >= 90.0f && MF32(e, 0x104) * most[1] * mfx_abs(size[1]) >= 90.0f;
}
#endif
static void mfx_particles_draw(u8* file, MfxRun* r, u32 run, f32 view[3][4], u32 pass)
{
    u8* ptc = mfx_ptc(file);
    MfxPWork* w;
    u32 i, ne, j, q, x2, began = 0;
    f32 kk = mfx_k(r) * MFX_CM, basis[3][3], land;
    if (!ptc || !r->tl || !(w = mfx_pwork())) return;
    /* the Pokemon's frame: x its right, y up, z ahead (mfx_offset's) */
    basis[0][0] = r->ahead[2]; basis[0][1] = 0.0f; basis[0][2] = r->ahead[0];
    basis[1][0] = 0.0f;        basis[1][1] = 1.0f; basis[1][2] = 0.0f;
    basis[2][0] = -r->ahead[0]; basis[2][1] = 0.0f; basis[2][2] = r->ahead[2];
    ne = MU16(r->tl, 2);
    land = mfx_land(file, r);
    for (i = 0; i < ne; i++) {
        u8* ev = mfx_event(file, r->tl, i);
        u32 id = MU8(ev, 5), mode = MU8(ev, 6), n;
        MfxPRun* pr;
        u8* set;
        f32 unit = kk;            /* (the camera's sets too: they look the same at any scale, but stand between the camera and
                                   * the Pokemon only at the arena's, as they do on the 3DS) */
        MfxPlace now;
        MfxFloor floor;
        s32 cam;
        f32 front = -1.0f;        /* (zfx_before, asked for once) */
        if (MU8(ev, 4) != MFX_EV_PSET || id >= MFX_PRUNS || mfx_ppass(mode) != pass) continue;
#ifdef MFX_Z
        if (mfx_each && MU8(ev, 7) != 1 + mfx_each && !(mfx_each == 1 && MU8(ev, 7) == 8)) continue;
#endif
        pr = &w->prun[run][id];
        if (!pr->on) continue;
        set = mfx_pset(ptc, pr->set);
        n = MU16(set, 6);
        cam = mode == 1;
        mfx_pstand(file, r, ev, r->frame, &now);
        {
            const f32 low = mfx_floor_at(r, cam ? 0 : now.at);
            mfx_floor(view, land > low ? land : low, &floor);
            if (land > low && !cam && now.at[1] < land - kk) floor.on = 0;   /* (what stands under the lifted ground is hidden by it) */
        }
        for (x2 = 0; x2 < 2 * (n < MFX_PEMIT ? n : MFX_PEMIT); x2++) {   /* (an emitter's particles, then their children: 0x293000) */
            const u32 kids = x2 & 1, whose = x2 >> 1 | (kids ? MFX_KID : 0);
            u8* const from = mfx_pemitter(ptc, set, x2 >> 1);
            u8* const e = kids ? mfx_kids_of(ptc, from) : from;
            MfxEm* m = &pr->em[x2 >> 1];
            f32 ER[3][3], VB[3][3];
            u32 bb, follow, odd, drawn = 0, waiting;
            if (!e) continue;
            j = x2 >> 1;
            bb = MU8(e, 0x20);
            follow = MU8(e, 0x22);              /* 0 they go with the set, 1 they stay where they were made, 2 they go with its place alone */
            odd = mfx_odd(e);
            if (!kids && (MU32(e, 0x3F8) & 4)) continue;   /* (there for its flag alone: Ultra Sun does not draw its particles, 0x292FD8) */
            mfx_axes(e, m->er, ER);
            /* the set's axes in view space: VB = view * basis (world sets); the camera's: x, y, -z */
            if (cam) {
                u32 a, b;
                for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) VB[a][b] = a == b ? (a == 2 ? -1.0f : 1.0f) : 0.0f;
            } else {
                u32 a, b;
                for (a = 0; a < 3; a++) for (b = 0; b < 3; b++)
                    VB[a][b] = view[a][0] * basis[0][b] + view[a][1] * basis[1][b] + view[a][2] * basis[2][b];
            }
            if (bb == 5 || bb == 6) {   /* ribbons: each along its particle's way; or one through all of them */
                const u32 kind = MU8(e, 0x3E6), flags = MU8(e, 0x3E7), told = MU8(e, 0x3E4);
                f32 ends[4] = { 1.0f, 0.3f, 1.0f, 1.0f };   /* alpha and width, at its head and at its end */
                MfxFloor under = floor;
                f32 axis[3];
                s32 younger = -1;
                u32 beads = 0, k, c;
                under.on = floor.on && MU8(e, 0x25) == 0;
                if (told) for (k = 0; k < 4; k++) ends[k] = MF32(e, 0x3E8 + 4 * k);
                for (q = 0; q < w->top; q++) {
                    MfxP* p = &w->pool[q];
                    f32 pw, ph, alpha, cols[2][3], uv0[4][2], uv1[4][2];
                    u32 i;
                    if (bb == 6) {   /* (the next older one) */
                        s32 best = -1;
                        u32 x;
                        for (x = 0; x < w->top; x++) {
                            const MfxP* a = &w->pool[x];
                            if (!a->alive || a->run != run || a->prun != id || a->em != j || a->age <= younger) continue;
                            if (best < 0 || a->age < w->pool[best].age) best = (s32)x;
                        }
                        if (best < 0) break;
                        p = &w->pool[best];
                        younger = p->age;
                    } else if (!p->alive || p->run != run || p->prun != id || p->em != j || !p->ribbon) continue;
                    else beads = 0;
                    if (odd && follow) mfx_axes(e, p->er, ER);
                    for (k = 0; k < 3; k++) {   /* (its emitter's x axis) */
                        f32 x[3];
                        for (c = 0; c < 3; c++) x[c] = now.turn[c][0] * ER[0][0] + now.turn[c][1] * ER[1][0] + now.turn[c][2] * ER[2][0];
                        axis[k] = VB[k][0] * x[0] + VB[k][1] * x[1] + VB[k][2] * x[2];
                    }
                    mfx_plook(ptc, e, m, p, &pw, &ph, &alpha, cols);
                    for (i = 0; i < (bb == 6 ? 1u : (u32)w->ribbon[p->ribbon - 1].n) && beads < MFX_KNOTS; i++) {
                        MfxBead* b = &mfx_beads[beads++];
                        f32 o[3];
                        if (bb == 5) {
                            const MfxRibbon* rb = &w->ribbon[p->ribbon - 1];
                            const MfxKnot* kn = &rb->k[(rb->head + i) % MFX_KNOTS];
                            for (k = 0; k < 3; k++) o[k] = kn->at[k];
                            b->wide = kn->wide;
                        } else {
                            const MfxPlace* const s = MU8(e, 0x22) ? &p->born : &now;
                            mfx_pwhere(r, e, m, p, &now, cam, o);
                            b->wide = pw * mfx_abs(s->size[0]) * (cam ? 1.0f : unit);
                        }
                        if (cam) { b->at[0] = o[0] * unit * mfx_wide; b->at[1] = o[1] * unit * mfx_wide; b->at[2] = -o[2] * unit; b->wide *= unit * mfx_wide; }
                        else for (k = 0; k < 3; k++) b->at[k] = view[k][0] * o[0] + view[k][1] * o[1] + view[k][2] * o[2] + view[k][3];
                        b->alpha = alpha;
                        for (k = 0; k < 3; k++) { b->c0[k] = mfx_u8(cols[0][k]); b->c1[k] = mfx_u8(cols[1][k]); }
                    }
                    if (bb == 6) continue;
                    if (alpha > 0.004f) {
                        mfx_puv(e, p, 0, uv0);
                        mfx_puv(e, p, 1, uv1);
                        if (!began) { mfx_pbegin(); began = 1; }
                        if (!drawn) { mfx_pmaterial(ptc, e); drawn = 1; }
                        mfx_ribbon(&under, beads, uv0, uv1, kind == 1 ? axis : 0, flags & 1, ends);
                    }
                }
                if (bb == 6 && beads > 1) {
                    f32 uv0[4][2], uv1[4][2];
                    MfxP one;
                    for (q = 0; q < w->top; q++)
                        if (w->pool[q].alive && w->pool[q].run == run && w->pool[q].prun == id && w->pool[q].em == j) break;
                    if (q >= w->top) continue;
                    one = w->pool[q];
                    mfx_puv(e, &one, 0, uv0);
                    mfx_puv(e, &one, 1, uv1);
                    if (!began) { mfx_pbegin(); began = 1; }
                    if (!drawn) { mfx_pmaterial(ptc, e); drawn = 1; }
                    mfx_ribbon(&under, beads, uv0, uv1, kind == 1 ? axis : 0, flags & 1, ends);
                }
                continue;
            }
            waiting = mfx_queue(w, run, id, whose, MU8(e, 0x1F4) == 1);
#ifdef MFX_Z
            if (!cam) mfx_apart(r, e, m, w, &now, view, waiting);
#endif
            for (q = 0; q < waiting; q++) {
                MfxP* p = &w->pool[mfx_line[q]];
                f32 pw, ph, alpha, cols[2][3], lp[3], vp[3], hw, hh, px, py, pts[4][3], uv0[4][2], uv1[4][2], longer = MF32(e, 0x374);
                u32 k, c;
                const MfxPlace* const b = follow ? &p->born : &now;
                const f32* const at = follow == 1 ? p->born.at : now.at;
                const f32* const et = follow == 1 ? p->et : m->et;
                const f32 ss = (mfx_abs(b->size[0]) + mfx_abs(b->size[1]) + mfx_abs(b->size[2])) / 3.0f;
                f32 R[3][3], side;
                static const f32 corner[4][2] = { { -1.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };
                if (!p->alive || p->run != run || p->prun != id || p->em != whose) continue;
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
                /* a picture that grows with its particle's speed (0x292C24 of the program; by the set's own size it does not) */
                if (longer > 0.0f) longer *= mfx_len(p->way) + mfx_len(MU32(e, 0x3F8) & 1 ? p->vel : p->way);
                if (alpha <= 0.004f || pw == 0.0f || (ph == 0.0f && longer <= 0.0f)) continue;
                /* emitter -> set -> the Pokemon's frame (cm) -> view */
                if (odd && follow) mfx_axes(e, p->er, ER);
                for (k = 0; k < 3; k++) for (c = 0; c < 3; c++) R[k][c] = b->turn[k][c];
                for (k = 0; k < 3; k++) lp[k] = p->pos[k] * MF32(e, 0x50 + 4 * k);
                mfx_apply3(ER, lp, lp);
                for (k = 0; k < 3; k++) lp[k] = (lp[k] + MF32(e, 0x68 + 4 * k) + et[k]) * b->size[k];
                mfx_apply3(R, lp, lp);
                side = cam && MU8(e, 0x23) >= 12 && colo_mfx_births() ? mfx_side : 1.0f;   /* (lines and frames laid across the picture) */
                lp[0] *= side;
                if (cam) { for (k = 0; k < 3; k++) lp[k] = (lp[k] + at[k]) * unit; mfx_apply3(VB, lp, vp); }
                else {
                    mfx_apply3(VB, lp, vp);
                    for (k = 0; k < 3; k++) vp[k] = view[k][0] * at[0] + view[k][1] * at[1] + view[k][2] * at[2] + view[k][3] + vp[k] * unit;
                }
                if (MF32(e, 0x23C) != 0.0f) {
                    f32 d[3];
                    d[0] = vp[0]; d[1] = vp[1]; d[2] = vp[2];
                    mfx_norm(d);
                    for (k = 0; k < 3; k++) vp[k] -= d[k] * MF32(e, 0x23C) * ss * unit;
                }
                if (vp[2] > -0.05f * unit) continue;   /* (behind the camera) */
                hw = pw * 0.5f * b->size[0] * unit; hh = (ph * mfx_abs(b->size[1]) + (longer > 0.0f ? longer : 0.0f)) * 0.5f * unit;   /* (a set drawn out in height draws its pictures out, a mirrored one mirrors them) */
                if (cam && vp[2] > -1.1f * mfx_near) {   /* (nearer than the picture starts: the same further away) */
                    const f32 q = -1.1f * mfx_near / vp[2];
                    for (k = 0; k < 3; k++) vp[k] *= q;
                    hw *= q; hh *= q;
                }
#ifdef MFX_Z
                if (!cam && !kids && run == MFX_RUNS && mfx_covers(e, b->size)) {
                    /* What the script puts before a Pokemon stands before all of it. Its artists saw it from the front; from the
                     * side of our picture the card went through the body, an arm and the head before it and the rest gone. It keeps
                     * its place and its size in the picture and comes nearer. */
                    if (front < 0.0f) front = zfx_before(now.at, view);
                    if (front > 0.0f && -vp[2] > front && mfx_len(lp) < 45.0f) {
                        const f32 q = front / -vp[2];
                        for (k = 0; k < 3; k++) vp[k] *= q;
                        hw *= q; hh *= q;
                    }
                }
#endif
                px = MF32(e, 0x234); py = MF32(e, 0x238);
                if (bb == 3 || bb == 4) {
                    f32 vv[3], X[3], Y[3], wv[3], f[3];
                    for (k = 0; k < 3; k++) wv[k] = p->way[k] * MF32(e, 0x50 + 4 * k);   /* (through the same sizes and turns as its place) */
                    mfx_apply3(ER, wv, wv);
                    for (k = 0; k < 3; k++) wv[k] *= b->size[k];
                    mfx_apply3(R, wv, wv);
                    mfx_apply3(VB, wv, vv);
                    vv[0] *= side;
                    if (bb == 3) vv[2] = 0.0f;
                    Y[0] = vv[0]; Y[1] = vv[1]; Y[2] = vv[2];
                    if (mfx_len(Y) > 1e-6f) mfx_norm(Y); else { Y[0] = 0.0f; Y[1] = 1.0f; Y[2] = 0.0f; }
                    if (bb == 3) { f32 z[3] = { 0.0f, 0.0f, -1.0f }; mfx_cross(Y, z, X); }
                    else { f[0] = vp[0]; f[1] = vp[1]; f[2] = vp[2]; mfx_norm(f); mfx_cross(Y, f, X); }
                    if (mfx_len(X) < 1e-6f) { X[0] = 1.0f; X[1] = 0.0f; X[2] = 0.0f; } else mfx_norm(X);
                    {   /* (its own turn comes first, then it is laid along its way: a wave front whose picture points back, streaks
                         * drawn lying down, a bundle of blades each at another angle about its way) */
                        f32 PR[3][3], Z[3];
                        mfx_rot_xyz(p->rot, PR);
                        mfx_cross(X, Y, Z);
                        for (k = 0; k < 4; k++) {
                            f32 x = (corner[k][0] + px * 2.0f) * hw, y = (corner[k][1] + py * 2.0f) * hh, l[3];
                            for (c = 0; c < 3; c++) l[c] = PR[c][0] * x + PR[c][1] * y;
                            for (c = 0; c < 3; c++) pts[k][c] = vp[c] + X[c] * l[0] + Y[c] * l[1] + Z[c] * l[2];
                        }
                    }
                } else if (bb == 1 || bb == 2) {
                    f32 PR[3][3], PV[3][3];
                    mfx_rot_xyz(p->rot, PR);
                    mfx_mul3(ER, PR, PR);
                    mfx_mul3(R, PR, PR);
                    mfx_mul3(VB, PR, PV);
                    for (k = 0; k < 4; k++) {
                        f32 x = (corner[k][0] + px * 2.0f) * hw, y = (corner[k][1] + py * 2.0f) * hh, loc[3], o[3];
                        loc[0] = x; loc[1] = bb == 1 ? y : 0.0f; loc[2] = bb == 1 ? 0.0f : -y;
                        mfx_apply3(PV, loc, o);
                        for (c = 0; c < 3; c++) pts[k][c] = vp[c] + o[c];
                    }
                } else {
                    f32 s, cs, Y[3] = { 0.0f, 1.0f, 0.0f }, X[3] = { 1.0f, 0.0f, 0.0f };
                    if (bb == 8 && !cam) {   /* (stands upright, and turns to the camera about its height) */
                        const f32 z[3] = { 0.0f, 0.0f, 1.0f };
                        f32 x[3];
                        for (k = 0; k < 3; k++) Y[k] = floor.up[k];
                        mfx_cross(Y, z, x);
                        if (mfx_len(x) > 0.05f) { mfx_norm(x); for (k = 0; k < 3; k++) X[k] = x[k]; }
                    }
                    mfx_sincos(p->rot[2], &s, &cs);
                    for (k = 0; k < 4; k++) {
                        f32 x = (corner[k][0] + px * 2.0f) * hw, y = (corner[k][1] + py * 2.0f) * hh;
                        const f32 a = x * cs - y * s, b = x * s + y * cs;
                        for (c = 0; c < 3; c++) pts[k][c] = vp[c] + X[c] * a + Y[c] * b;
                    }
                }
                if (r->set == 3) {
                    /* Bring the additive water and the lens flash into
                     * range while retaining spray, whitecaps and speed lines. */
                    static const f32 gain[7] = { .058f, .70f, .41f, .94f, .62f, .26f, .16f };
                    if (pr->set < 7) alpha *= gain[pr->set];
                }
                mfx_puv(e, p, 0, uv0);
                mfx_puv(e, p, 1, uv1);
                if (!began) { mfx_pbegin(); began = 1; }
                if (!drawn) {
                    mfx_pmaterial(ptc, e);
                    drawn = 1;
                }
                {
                    const f32* c0 = cols[0];
                    const f32* c1 = cols[1];
                    /* Preserve perspective and keep ground light and
                     * background aura behind the shell and silhouette. */
                    const f32 depth = r->set == 0 && (pr->set == 1 || (pr->set == 10 && j != 2)) ? 3.0f : 1.0f;
                    const u8 a8 = mfx_u8(alpha), b0[3] = { mfx_u8(c0[0]), mfx_u8(c0[1]), mfx_u8(c0[2]) }, b1[3] = { mfx_u8(c1[0]), mfx_u8(c1[1]), mfx_u8(c1[2]) };
                    u32 low = 0;
                    if (depth != 1.0f) for (k = 0; k < 4; k++) for (c = 0; c < 3; c++) pts[k][c] *= depth;
                    if (cam && mfx_wide != 1.0f) for (k = 0; k < 4; k++) for (c = 0; c < 2; c++) pts[k][c] *= mfx_wide;
                    if (floor.on && MU8(e, 0x25) == 0 && depth == 1.0f)
                        for (k = 0; k < 4; k++)
                            if (floor.up[0] * pts[k][0] + floor.up[1] * pts[k][1] + floor.up[2] * pts[k][2] + floor.eye < floor.lift) low++;
                    if (low && bb != 2) {
                        const f32 narrow = 2.0f * (mfx_abs(hw) < mfx_abs(hh) ? mfx_abs(hw) : mfx_abs(hh));
                        mfx_floor_quad(&floor, pts, uv0, uv1, b0, b1, alpha, 0.7f * narrow);
                        continue;
                    }
                    if (low) for (k = 0; k < 4; k++) mfx_on_floor(&floor, pts[k], 0.0f);
                    else if (bb == 2 && !cam && floor.on && MU8(e, 0x25) == 0 && depth == 1.0f) {
                        /* A wide light lying level a hand above the floor cuts through whoever stands in it, along a
                         * straight line. It keeps its place in the picture and gets the depth of the floor (a finger above it:
                         * 621's hole lies 1 cm above the floor, and its light over it): the feet hide it. */
                        const f32 cm = mfx_k(r) * MFX_CM, low_at = floor.eye - floor.lift - 2.5f * cm;
                        f32 h[4], over = -1e9f, base = 1e9f;
                        for (k = 0; k < 4; k++) {
                            h[k] = floor.up[0] * pts[k][0] + floor.up[1] * pts[k][1] + floor.up[2] * pts[k][2] + floor.eye;
                            if (h[k] > over) over = h[k];
                            if (h[k] < base) base = h[k];
                        }
                        if (over < 20.0f * cm && base > floor.eye - low_at && floor.eye > 2.0f * over && over - base < 0.02f * (mfx_abs(hw) + mfx_abs(hh))
                            && mfx_abs(hw) > 60.0f * cm && mfx_abs(hh) > 60.0f * cm)
                            for (k = 0; k < 4; k++) for (c = 0; c < 3; c++) pts[k][c] *= low_at / (floor.eye - h[k]);
                    }
                    GXBegin(0x80, 7, 4);
                    mfx_pass_bytes += 4 * 36;
                    for (k = 0; k < 4; k++) mfx_pvertex(pts[k], uv0[k], uv1[k], b0, b1, a8);
                    GXEnd();
                }
            }
        }
    }
    if (began) { mfx_drawing = 1; mfx_done(); }   /* (the GX state put back: the parts' own again for what follows) */
}
