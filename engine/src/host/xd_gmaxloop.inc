/* The clip Sword plays on its Gigantamax Pokemon all the time, beside whatever else they do (loop01): the flames that run up
 * Charizard's wings, the ring of notes that goes round Lapras. XD sets every picture track of a model back to its first frame with
 * each motion and each blink, and one round of the notes takes 24 seconds, so the clip cannot lie in the model's own motions. It lies
 * behind the model (a mark right after the model's set of motions, where nothing else reads) and runs here on a
 * clock of its own while the model is drawn: pictures are moved or mixed, joints and what hangs on them are moved, and the joints are
 * put back after the draw. A motion, the blend between two and a blink go on beneath it without a seam; heights, boxes and places are
 * XD's own as before. In an attack whose own clip in Sword drives the same joints faster, the clock runs as fast as that clip does;
 * where an attack moves them in its own way (the water that Inteleon aims with), they are left to it, and the clip comes and goes softly.
 * Each giant on the field has its own clock, from its first picture on; a model without the mark is left alone.
 * COLO_GMAX_LOOP=0: off (the pictures stand still). COLO_GMAX_LOOP_LOG=1: a line for each giant. */
enum { GLP_MODELS = 6, GLP_TEXTURES = 24, GLP_FOUND = 96, GLP_JOINTS = 96, GLP_MOST = 0x100000 };
#define GLP_MARK 0x474C5031u                            /* "GLP1" */
/* The block: mark, its size in bytes, u16 pictures, joints, speeds, 0; then 16 bytes for each of them:
 *   picture: s32 its image description, u32 keys, u16 how many, u16 ticks of a round, u8 what (2, 3: across, down; 9: its share), u8 evenly from key to key
 *   joint:   s32 its description, u32 keys, u16 how many, u16 ticks of a round, u16 ticks from key to key, u16 bytes of a key
 *   speed:   u32 motion, u32 keys, u16 how many, u16 1: in this motion the joints are its own
 * (places are counted from the mark). Keys: f32 tick, value; s16 turn[4], f32 place[3] (, size[3]); f32 frame of the motion, tick. */
static struct GlpModel {
    gptr model, set, root;
    u32 seen;
    int textures, joints;                               /* found in the live model */
    struct { gptr at; u32 row; } tex[GLP_FOUND];
    struct { gptr at; s16 up; s16 row; } joint[GLP_JOINTS];    /* those of the clip (row) and what hangs on them (row -1), parents first */
    f64 ticks;
    f32 time, frame, share;                             /* (how much of the clip its joints show, 0 to 1) */
    s32 motion;
} glp[GLP_MODELS];
typedef struct { int n; gptr at[GLP_JOINTS]; u32 was[GLP_JOINTS][12]; } GlpSave;

static int glp_say(void) { static int on = -1; if (on < 0) { const char *e = getenv("COLO_GMAX_LOOP_LOG"); on = e && *e && *e != '0'; } return on; }
static int glp_in(gptr a, u32 n) { return a >= MEM1_BASE && !(a & 3u) && n <= COLO_MEM_END - MEM1_BASE && a - MEM1_BASE <= COLO_MEM_END - MEM1_BASE - n; }
/* the block behind a model's set of motions, whole and in order, or 0 */
static gptr glp_block(gptr set)
{
    if (!glp_in(set, 0x20) || rd32(set + 0x10) != GLP_MARK) return 0;
    const gptr b = set + 0x10;
    const u32 size = rd32(b + 4), nt = rd16(b + 8), nj = rd16(b + 10), ns = rd16(b + 12), rows = nt + nj + ns;
    if (size > GLP_MOST || size < 16 + 16 * rows || !glp_in(b, size) || nt > GLP_TEXTURES || nj > GLP_JOINTS || ns > 8) return 0;
    for (u32 i = 0; i < rows; i++) {
        const gptr r = b + 16 + 16 * i;
        const u32 at = rd32(r + 4), n = rd16(r + 8), each = i < nt || i >= nt + nj ? 8 : rd16(r + 14);
        if (!n || (at & 3u) || at < 16 + 16 * rows || at > size || n * each > size - at) return 0;
        if (i < nt && !rd16(r + 10)) return 0;
        if (i >= nt && i < nt + nj && ((each != 20 && each != 32) || !rd16(r + 12) || rd16(r + 12) * n != rd16(r + 10))) return 0;
        if (i < nt + nj && !glp_in(b + rd32(r), 0x18)) return 0;
    }
    return b;
}
static void glp_walk(struct GlpModel *m, gptr b, gptr j, int up, int depth)
{
    const u32 nt = rd16(b + 8), nj = rd16(b + 10);
    for (; glp_in(j, 0x88) && depth < 80; j = rd32(j + 8)) {
        const u32 flags = rd32(j + 0x14), id = rd32(j + 0x84);
        int me = -1, row = -1;
        for (u32 k = 0; k < nj && row < 0; k++) if (id == b + rd32(b + 16 + 16 * (nt + k))) row = (int)k;
        if ((row >= 0 || up >= 0) && m->joints < GLP_JOINTS) {
            me = m->joints++;
            m->joint[me].at = j; m->joint[me].up = (s16)up; m->joint[me].row = (s16)row;
        }
        if (!(flags & (1u << 5 | 1u << 14)))
            for (gptr d = rd32(j + 0x18); glp_in(d, 0x18); d = rd32(d + 4)) {
                const gptr mo = rd32(d + 8);
                for (gptr t = glp_in(mo, 0x1c) ? rd32(mo + 8) : 0; glp_in(t, 0xac); t = rd32(t + 8))
                    for (u32 k = 0; k < nt; k++) {
                        if (rd32(t + 0x58) != b + rd32(b + 16 + 16 * k)) continue;
                        int had = 0;                    /* (two parts drawn with one material) */
                        for (int i = 0; i < m->textures; i++) had |= m->tex[i].at == t && m->tex[i].row == k;
                        if (!had && m->textures < GLP_FOUND) { m->tex[m->textures].at = t; m->tex[m->textures++].row = k; }
                    }
            }
        if (glp_in(rd32(j + 0x10), 0x88) && !(flags & 0x1000u)) glp_walk(m, b, rd32(j + 0x10), me, depth + 1);
        if (!depth) break;
    }
}
static f32 glp_value(gptr k, u32 n, f32 t, int even)
{
    u32 i = 0;
    while (i + 1 < n && rdf32(k + 8 * (i + 1)) <= t) i++;
    const f32 a = rdf32(k + 8 * i + 4);
    if (!even || i + 1 >= n) return a;
    const f32 t0 = rdf32(k + 8 * i), t1 = rdf32(k + 8 * i + 8);
    return t1 > t0 ? a + (rdf32(k + 8 * i + 12) - a) * fminf(1.f, fmaxf(0.f, (t - t0) / (t1 - t0))) : a;
}
static f32 glp_round(f64 ticks, u32 round) { return (f32)(ticks - floor(ticks / round) * round); }
/* a joint of the clip on its parent, at a tick */
static void glp_pose(gptr b, gptr r, f64 ticks, f32 o[12])
{
    const u32 n = rd16(r + 8), step = rd16(r + 12), each = rd16(r + 14);
    const f32 t = glp_round(ticks, rd16(r + 10)) / (f32)step;
    const u32 i = (u32)t % n, j = (i + 1) % n;
    const gptr k0 = b + rd32(r + 4) + each * i, k1 = b + rd32(r + 4) + each * j;
    const f32 u = t - floorf(t);
    f32 q[4], a[4], c[4], same = 0, l = 0, m[3][3], p[3], s[3] = { 1.f, 1.f, 1.f };
    for (int x = 0; x < 4; x++) { a[x] = (s16)rd16(k0 + 2 * x) / 32767.f; c[x] = (s16)rd16(k1 + 2 * x) / 32767.f; same += a[x] * c[x]; }
    for (int x = 0; x < 4; x++) { q[x] = a[x] + ((same < 0 ? -c[x] : c[x]) - a[x]) * u; l += q[x] * q[x]; }
    l = l > 1.e-9f ? 1.f / sqrtf(l) : 0.f;
    for (int x = 0; x < 4; x++) q[x] = l > 0.f ? q[x] * l : x == 3;
    for (int x = 0; x < 3; x++) {
        p[x] = rdf32(k0 + 8 + 4 * x); p[x] += (rdf32(k1 + 8 + 4 * x) - p[x]) * u;
        if (each == 32) { s[x] = rdf32(k0 + 20 + 4 * x); s[x] += (rdf32(k1 + 20 + 4 * x) - s[x]) * u; }
    }
    mbl_axes(q, m);
    for (int x = 0; x < 3; x++) { for (int y = 0; y < 3; y++) o[4 * x + y] = m[x][y] * s[y]; o[4 * x + 3] = p[x]; }
}
static void glp_times(const f32 *a, const f32 *b, f32 *o)
{
    f32 r[12];
    for (int x = 0; x < 3; x++) for (int y = 0; y < 4; y++)
        r[4 * x + y] = a[4 * x] * b[y] + a[4 * x + 1] * b[4 + y] + a[4 * x + 2] * b[8 + y] + (y == 3 ? a[4 * x + 3] : 0.f);
    memcpy(o, r, sizeof r);
}
static int glp_back(const f32 *m, f32 *o)
{
    const f32 a = m[5] * m[10] - m[6] * m[9], b = m[6] * m[8] - m[4] * m[10], c = m[4] * m[9] - m[5] * m[8], d = m[0] * a + m[1] * b + m[2] * c;
    if (!(fabsf(d) > 1.e-12f) || !isfinite(d)) return 0;
    const f32 r[9] = { a, m[2] * m[9] - m[1] * m[10], m[1] * m[6] - m[2] * m[5], b, m[0] * m[10] - m[2] * m[8], m[2] * m[4] - m[0] * m[6],
                       c, m[1] * m[8] - m[0] * m[9], m[0] * m[5] - m[1] * m[4] };
    for (int x = 0; x < 3; x++) {
        for (int y = 0; y < 3; y++) o[4 * x + y] = r[3 * x + y] / d;
        o[4 * x + 3] = -(o[4 * x] * m[3] + o[4 * x + 1] * m[7] + o[4 * x + 2] * m[11]);
    }
    return 1;
}
static void glp_matrix(gptr j, f32 o[12])
{
    extern void HSD_JObjSetupMatrixSub(void *);
    if ((rd32(j + 0x14) & 0x800040u) == 0x40u) HSD_JObjSetupMatrixSub(G(j));
    for (int k = 0; k < 12; k++) o[k] = rdf32(j + 0x44 + 4 * k);
}
/* the share of the clip that the joints are to show in a motion: none where the motion moves them itself */
static f32 glp_share(gptr b, s32 motion)
{
    const u32 first = (u32)rd16(b + 8) + rd16(b + 10), ns = rd16(b + 12);
    for (u32 i = 0; i < ns; i++) { const gptr r = b + 16 + 16 * (first + i); if ((s32)rd32(r) == motion && (rd16(r + 10) & 1u)) return 0.f; }
    return 1.f;
}
/* the clock goes on by the time that passed, or by what the attack's own clip makes of it */
static void glp_go_on(struct GlpModel *m, gptr b)
{
    extern f32 GSmodelGetAnimFrame(gptr model);
    const s32 motion = (s32)rd32(m->model + 0x78);
    const f32 frame = GSmodelGetAnimFrame(m->model), dt = fmaxf(0.f, fminf(8.f, mbl_time - m->time));
    f32 by = dt;
    const u32 first = (u32)rd16(b + 8) + rd16(b + 10), ns = rd16(b + 12);
    for (u32 i = 0; i < ns; i++) {
        const gptr r = b + 16 + 16 * (first + i), k = b + rd32(r + 4);
        const u32 n = rd16(r + 8);
        const f32 end = rdf32(k + 8 * (n - 1)), from = motion == m->motion && frame >= m->frame ? m->frame : 0.f;
        if ((s32)rd32(r) != motion || from >= end || !isfinite(frame)) continue;
        by = fmaxf(0.f, fminf(200.f, glp_value(k, n, fminf(frame, end), 1) - glp_value(k, n, from, 1)));
        break;
    }
    m->share += fmaxf(-dt / 8.f, fminf(dt / 8.f, glp_share(b, motion) - m->share));
    m->ticks += by; m->time = mbl_time; m->motion = motion; m->frame = frame;
}
/* 1: joints of this tree are moved, and `save` holds what they were */
static int glp_begin(gptr root, GlpSave *save)
{
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_GMAX_LOOP");
    if (!on || !root || !g4_in_battle || colo_xd_images) return 0;
    mbl_battlers();
    gptr model = 0, seq = 0;
    for (int i = 0; i < MBL_MODELS && !model; i++) if (mbl[i].root == root && mbl[i].seen == mbl_tick) { model = mbl[i].model; seq = mbl[i].seq; }
    if (!model) return 0;
    const gptr set = rd32(model + 8), b = glp_block(set);
    if (!b) return 0;
    struct GlpModel *m = 0;
    int old = 0;
    for (int i = 0; i < GLP_MODELS; i++) {
        if (glp[i].model == model && glp[i].set == set && mbl_tick - glp[i].seen < 60u) m = &glp[i];
        if (mbl_tick - glp[i].seen > mbl_tick - glp[old].seen) old = i;
    }
    int bound = m && m->root == root;
    if (!m) { m = &glp[old]; memset(m, 0, sizeof *m); m->model = model; m->set = set; m->time = mbl_time; m->motion = -1; m->share = glp_share(b, (s32)rd32(model + 0x78)); }
    const u32 nt = rd16(b + 8);
    for (int i = 0; i < m->textures && bound; i++) bound = rd32(m->tex[i].at + 0x58) == b + rd32(b + 16 + 16 * m->tex[i].row);
    for (int i = 0; i < m->joints && bound; i++) if (m->joint[i].row >= 0) bound = rd32(m->joint[i].at + 0x84) == b + rd32(b + 16 + 16 * (nt + (u32)m->joint[i].row));
    if (!bound) {
        m->root = root; m->textures = m->joints = 0;
        glp_walk(m, b, root, -1, 0);
    }
    if (m->time != mbl_time) glp_go_on(m, b);
    for (int i = 0; i < m->textures; i++) {
        const gptr r = b + 16 + 16 * m->tex[i].row, t = m->tex[i].at;
        const u32 what = rd8(r + 12);
        const f32 v = glp_value(b + rd32(r + 4), rd16(r + 8), glp_round(m->ticks, rd16(r + 10)), rd8(r + 13));
        if (!isfinite(v)) continue;
        if (what == 9) wrf32(t + 0x50, fmaxf(0.f, fminf(1.f, v)));
        else if (what == 2 || what == 3) { wrf32(t + 0x34 + 4 * (what - 2), v); wr32(t + 0x4c, rd32(t + 0x4c) | 0x80000000u); }
    }
    static f32 before[GLP_JOINTS][12], now[GLP_JOINTS][12];
    f32 miss = 0;
    save->n = 0;
    for (int i = 0; i < m->joints; i++) {
        const gptr j = m->joint[i].at, up = rd32(j + 0xc);
        glp_matrix(j, before[i]);
        save->at[i] = j; for (int k = 0; k < 12; k++) save->was[i][k] = rd32(j + 0x44 + 4 * k);
        save->n = i + 1;
        memcpy(now[i], before[i], sizeof now[i]);
        const int u = m->joint[i].up;
        if (m->joint[i].row >= 0 && glp_in(up, 0x88) && (m->share > 0.f || !bound)) {
            const gptr r = b + 16 + 16 * (nt + (u32)m->joint[i].row);
            f32 p[12], l[12];
            if (u >= 0) memcpy(p, now[u], sizeof p); else glp_matrix(up, p);
            glp_pose(b, r, m->ticks, l);
            if (m->share < 1.f) {                       /* (between the motion's own pose of the joint and the clip's) */
                f32 q[12], a[12], own[12];
                memcpy(q, u >= 0 ? before[u] : p, sizeof q);
                if (glp_back(q, a)) { glp_times(a, before[i], own); for (int k = 0; k < 12; k++) l[k] = own[k] + (l[k] - own[k]) * m->share; }
            }
            glp_times(p, l, now[i]);
            if (!bound) {                               /* (how far off its first pose lies from where the model holds the joint) */
                f32 q[12], z[12];
                if (u >= 0) memcpy(q, before[u], sizeof q); else memcpy(q, p, sizeof q);
                glp_pose(b, r, 0, l); glp_times(q, l, z);
                for (int k = 0; k < 3; k++) miss = fmaxf(miss, fabsf(z[4 * k + 3] - before[i][4 * k + 3]));
            }
        } else if (u >= 0) {
            f32 a[12], c[12];
            if (glp_back(before[u], a)) { glp_times(a, before[i], c); glp_times(now[u], c, now[i]); }
        }
        int fine = 1;
        for (int k = 0; k < 12; k++) if (!isfinite(now[i][k])) fine = 0;
        if (!fine) memcpy(now[i], before[i], sizeof now[i]);
    }
    for (int i = 0; i < save->n; i++) for (int k = 0; k < 12; k++) wrf32(save->at[i] + 0x44 + 4 * k, now[i][k]);
    if (!bound && glp_say())
        colo_log("gmax loop: model %08x of %04x: %d pictures and %d joints run, block of %u bytes, joints %.3f off at rest, share %.2f, motion %d at %.1f, tick %u\n",
                 model, seq ? rd16(seq + 4) : 0, m->textures, m->joints, rd32(b + 4), (double)miss, (double)m->share, m->motion, (double)m->frame, mbl_tick);
    m->seen = mbl_tick;
    return save->n > 0;
}
static void glp_end(const GlpSave *save)
{
    for (int i = 0; i < save->n; i++) for (int k = 0; k < 12; k++) wr32(save->at[i] + 0x44 + 4 * k, save->was[i][k]);
}
