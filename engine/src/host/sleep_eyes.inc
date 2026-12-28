/* A Pokemon that sleeps has its eyes shut, whatever else it does.
 * XD shuts them with an eye motion of the model's own (ModelSequence::Sleep plays its first part animation): a picture of the eye is
 * slid to the shut one and stays there until the body's next motion. The newest models shut their eyes with lids of their own, joints
 * that a blink turns, and with parts it swaps (Weavile's lashes); no eye motion of XD's can carry those, so they slept with their eyes
 * wide open, and some with pictures slept with them half open (Magnezone). Their shut eyes lie in a file 
 * (COLO_SLEEP_EYES=FILE): for each model the joints of its lids and where the source game's own blink has them when
 * the eye is shut, which is where its own sleep holds them, the parts that are seen then, and the places of its eyes' pictures.
 * While a battler sleeps (XD's own flag, the one its sleep letters go by) those joints are there in every drawing, on whatever pose
 * the head has: at rest, hurt, in an attack, sent out asleep, as a giant or in another form, in shadows and older images of itself.
 * The lids go there in some ticks when it falls asleep, and back into the motion's own when it wakes; one that is seen for the first
 * time asleep, or has a new body, has them shut at once, and one that faints asleep does not open them again. One that goes behind its
 * Substitute's doll is still seen itself for some ticks, though the doll stands for it already: both bodies sleep then.
 * Only the matrices of that one draw are changed and put back after it, as in host/motion_blend.inc. A model is known by its joints and
 * display objects (their number, places and lengths in its file), so a changed one is not touched, nor is one the file does not have, nor anyone awake.
 * No file named: off. COLO_SLEEP_EYES_LOG=1: each change. */
enum { SLP_MODELS = 8, SLP_LIDS = 192, SLP_PARTS = 96, SLP_TICKS = 12, SLP_HEAD = 24, SLP_ROW = 24, SLP_LID = 40, SLP_PART = 8, SLP_FILE = 0x1000000 };
static u8 *slp_file;                                    /* the whole file, checked by slp_open */
static u32 slp_rows, slp_lids, slp_parts, slp_version;
static struct SlpModel {
    gptr model, root, own, id;                          /* own: the model's first joint (XD may hang a point above it), id: its description */
    u32 seen, picture, begun;
    f32 begun_part, from;                               /* how shut they were at the last change */
    u8 asleep, bound, said;
    int n, parts;
    struct { gptr at, up, id; s16 over; const u8 *lid; } joint[SLP_LIDS];   /* parents first; id: its description; over: its parent's place in this list; lid 0: it hangs on one */
    struct { gptr at, dirty; f32 v; } part[SLP_PARTS];                      /* a number to hold: a material's alpha, or a picture's place (dirty: its flags) */
} slp[SLP_MODELS];
typedef struct { int n, parts; gptr at[SLP_LIDS], part[SLP_PARTS], dirty[SLP_PARTS]; u32 was[SLP_LIDS][12], number[SLP_PARTS]; } SlpSave;
static u32 slp_tick, slp_picture;
static int slp_known;

static u32 slp_u32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static u32 slp_u16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }
static f32 slp_f32(const u8 *p) { f32 v; memcpy(&v, p, 4); return v; }
static int slp_say(void) { static int on = -1; if (on < 0) { const char *e = getenv("COLO_SLEEP_EYES_LOG"); on = e && *e && *e != '0'; } return on; }
static int slp_in(gptr a, u32 n) { return a >= MEM1_BASE && !(a & 3u) && n <= COLO_MEM_END - MEM1_BASE && a - MEM1_BASE <= COLO_MEM_END - MEM1_BASE - n; }
/* every row, lid and part of the file is looked at once, so nothing read later can lead outside it */
static int slp_check(const u8 *d, u32 n)
{
    if (n < SLP_HEAD || memcmp(d, "SLPE", 4) || slp_u32(d + 4) - 1u > 1u || slp_u32(d + 20) != n) return 0;
    const u64 rows = slp_u32(d + 8), lids = slp_u32(d + 12), parts = slp_u32(d + 16);
    if (SLP_HEAD + rows * SLP_ROW + lids * SLP_LID + parts * SLP_PART != n) return 0;
    u64 last = 0;
    for (u64 i = 0; i < rows; i++) {
        const u8 *r = d + SLP_HEAD + i * SLP_ROW, *l = d + SLP_HEAD + rows * SLP_ROW, *p = l + lids * SLP_LID;
        u64 key; memcpy(&key, r, 8);
        const u32 joints = slp_u16(r + 8), nl = slp_u16(r + 10), np = slp_u16(r + 16);
        if ((i && key <= last) || joints > MAX_POSE_JOINTS || nl > SLP_LIDS || np > SLP_PARTS || (u64)slp_u32(r + 12) + nl > lids || (u64)slp_u32(r + 20) + np > parts) return 0;
        last = key; l += (u64)slp_u32(r + 12) * SLP_LID; p += (u64)slp_u32(r + 20) * SLP_PART;
        for (u32 k = 0; k < nl; k++) {
            if (slp_u16(l + k * SLP_LID) >= joints || (k && slp_u16(l + k * SLP_LID) <= slp_u16(l + (k - 1) * SLP_LID))) return 0;
            for (int x = 0; x < 9; x++) if (!(fabsf(slp_f32(l + k * SLP_LID + 4 + 4 * x)) < 1.e5f)) return 0;
        }
        for (u32 k = 0; k < np; k++) {                  /* (which display object | which of its pictures << 12 | what << 14: 0 how much of it is seen, 1 and 2 the picture's place) */
            const u32 what = slp_u16(p + k * SLP_PART + 2) >> 14;
            const f32 v = slp_f32(p + k * SLP_PART + 4);
            if (slp_u16(p + k * SLP_PART) >= joints || what > 2u || !(what ? fabsf(v) < 64.f : v >= 0.f && v <= 1.f)) return 0;
        }
    }
    slp_rows = (u32)rows; slp_lids = (u32)lids; slp_parts = (u32)parts; slp_version = slp_u32(d + 4);
    return 1;
}
static int slp_open(void)
{
    static int state = -1;
    if (state >= 0) return state;
    state = 0;
    const char *path = getenv("COLO_SLEEP_EYES");
    if (!path || !*path || !strcmp(path, "0")) return 0;
    FILE *f = fopen(path, "rb");
    long n = -1;
    if (f && !fseek(f, 0, SEEK_END)) n = ftell(f);
    if (n >= SLP_HEAD && n <= SLP_FILE && !fseek(f, 0, SEEK_SET) && (slp_file = malloc((size_t)n)) && fread(slp_file, 1, (size_t)n, f) == (size_t)n && slp_check(slp_file, (u32)n)) state = 1;
    if (f) fclose(f);
    if (state) colo_log("sleep eyes: %u models, %u lids, %u parts\n", slp_rows, slp_lids, slp_parts);
    else { free(slp_file); slp_file = 0; colo_log("sleep eyes: %s is not there or not whole; eyes stay as XD has them\n", path); }
    return state;
}
static const u8 *slp_row(u64 key, u32 joints)
{
    u32 a = 0, b = slp_rows;
    while (a < b) {
        const u32 c = (a + b) / 2;
        const u8 *r = slp_file + SLP_HEAD + (size_t)c * SLP_ROW;
        u64 k; memcpy(&k, r, 8);
        if (k == key) return slp_u16(r + 8) == joints ? r : 0;
        if (k < key) a = c + 1; else b = c;
    }
    return 0;
}
static void slp_word(u64 *key, u32 w) { for (int b = 0; b < 4; b++) *key = (*key ^ (w >> 8 * b & 255u)) * 0x100000001b3ull; }
/* the joints of a model as its file describes them (HSD_Joint: +8 child, +0xc next, +0x10 display objects, +0x14 turn, size, place), and the
 * key of all their numbers and of how long the lists of their display objects are (a version 1 file: of their numbers alone) */
static int slp_file_joints(gptr d, gptr *all, int n, int depth, u64 *key)
{
    for (; d; d = rd32(d + 0xc)) {
        if (n < 0 || n >= MAX_POSE_JOINTS || depth > 80 || !slp_in(d, 0x40)) return -1;
        all[n++] = d;
        for (int k = 0; k < 9; k++) slp_word(key, rd32(d + 0x14 + 4 * k));
        if (slp_version > 1u && !(rd32(d + 4) & (1u << 5 | 1u << 14))) {
            gptr o = rd32(d + 0x10);
            for (int c = 0; c < 256 && slp_in(o, 0x10); c++, o = rd32(o + 4)) {
                gptr p = rd32(o + 0xc);
                for (int q = 0; q < 1024 && slp_in(p, 0x18); q++, p = rd32(p + 4)) slp_word(key, rd16(p + 0xe));
                slp_word(key, 0xd0b1ec70u);
            }
        }
        if (rd32(d + 8)) n = slp_file_joints(rd32(d + 8), all, n, depth + 1, key);
    }
    return n;
}
/* the live joints of the lids, and what hangs on them. at: the next description that may come (live joints lie in the file's order,
 * with a point that XD hung on between them now and then) */
static void slp_walk(struct SlpModel *m, const gptr *all, int n, const u8 *lids, u32 nl, const u8 *parts, u32 np, gptr j, gptr up, int over, int depth, int *at)
{
    for (; slp_in(j, 0x88) && depth < 80; j = rd32(j + 8)) {
        const gptr id = rd32(j + 0x84);
        int k = *at, me = -1;
        while (id && k < n && all[k] != id) k++;
        if (id && k < n) {
            const u8 *lid = 0;
            *at = k + 1;
            for (u32 i = 0; i < nl && !lid; i++) if (slp_u16(lids + i * SLP_LID) == (u32)k) lid = lids + i * SLP_LID;
            if ((lid || over >= 0) && up && m->n < SLP_LIDS) {
                me = m->n++;
                m->joint[me].at = j; m->joint[me].up = up; m->joint[me].id = id; m->joint[me].over = (s16)over; m->joint[me].lid = lid;
            }
            if (!(rd32(j + 0x14) & (1u << 5 | 1u << 14)))
                for (u32 i = 0; i < np && m->parts < SLP_PARTS; i++) {
                    if (slp_u16(parts + i * SLP_PART) != (u32)k) continue;
                    const u32 which = slp_u16(parts + i * SLP_PART + 2), what = which >> 14, picture = which >> 12 & 3u;
                    gptr d = rd32(j + 0x18), at = 0, dirty = 0;
                    for (u32 c = which & 0xfffu; c && slp_in(d, 0x18); c--) d = rd32(d + 4);
                    const gptr mo = slp_in(d, 0x18) ? rd32(d + 8) : 0;
                    if (!slp_in(mo, 0x1c)) continue;
                    if (!what) { const gptr ma = rd32(mo + 0xc); if (slp_in(ma, 0x14)) at = ma + 0xc; }
                    else {
                        gptr t = rd32(mo + 8);
                        for (int c = 0; c < 8 && slp_in(t, 0x54) && rd16(t + 0x4a) != picture; c++) t = rd32(t + 8);
                        if (slp_in(t, 0x54) && rd16(t + 0x4a) == picture) { at = t + 0x34 + 4 * (what - 1); dirty = t + 0x4c; }
                    }
                    if (!at) continue;
                    m->part[m->parts].at = at; m->part[m->parts].dirty = dirty;
                    m->part[m->parts++].v = slp_f32(parts + i * SLP_PART + 4);
                }
        } else if (over >= 0 && m->n < SLP_LIDS) {      /* (a point hung on a lid) */
            me = m->n++;
            m->joint[me].at = j; m->joint[me].up = up; m->joint[me].id = id; m->joint[me].over = (s16)over; m->joint[me].lid = 0;
        }
        if (rd32(j + 0x10) && !(rd32(j + 0x14) & 0x1000u)) slp_walk(m, all, n, lids, nl, parts, np, rd32(j + 0x10), j, me, depth + 1, at);
        if (!depth) break;
    }
}
static void slp_bind(struct SlpModel *m)
{
    static gptr all[MAX_POSE_JOINTS];
    u64 key = 0xcbf29ce484222325ull;
    m->bound = 1; m->n = m->parts = 0;
    const int n = slp_file_joints(m->id, all, 0, 0, &key);
    const u8 *r = n > 0 ? slp_row(key, (u32)n) : 0;
    if (r) {
        const u8 *lids = slp_file + SLP_HEAD + (size_t)slp_rows * SLP_ROW, *parts = lids + (size_t)slp_lids * SLP_LID;
        int at = 0;
        slp_walk(m, all, n, lids + (size_t)slp_u32(r + 12) * SLP_LID, slp_u16(r + 10), parts + (size_t)slp_u32(r + 20) * SLP_PART, slp_u16(r + 16), m->own, 0, -1, 0, &at);
    }
    if (slp_say() && !m->said) colo_log("sleep eyes: model %08x, %d joints, key %016llx: %s, %d joints of lids, %d parts\n", m->model, n, (unsigned long long)key, r ? "in the file" : "not in the file", m->n, m->parts);
    m->said = 1;
}
/* how shut the eyes are, 0 to 1 */
static f32 slp_amount(const struct SlpModel *m, f32 part)
{
    const f32 d = ((f32)(s32)(slp_tick - m->begun) + part - m->begun_part) / (f32)SLP_TICKS;
    return fmaxf(0.f, fminf(1.f, m->asleep ? m->from + d : m->from - d));
}
static gptr doll_body(gptr out);                        /* (host/xd/doll_scene.inc) */
/* the battlers on the field, once a picture */
static void slp_battlers(void)
{
    const u32 now = g8d_now(), picture = GXPC_FrameCount();
    if (slp_known && slp_tick == now && slp_picture == picture) return;
    slp_tick = now; slp_picture = picture; slp_known = 1;
    for (u32 side = 0; side < 2; side++) {
        const gptr s = fightFloorGetValidFightSidePtr(0, side);
        for (u32 t = 0; s && t < 2; t++) {
            const gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
            for (u32 k = 0; trainer && k < 4; k++) {        /* (2 and 3: the own bodies of those that go behind their dolls) */
                const gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, k & 1u), seq = !out ? 0 : k < 2 ? fightOutPokemon_GetSequencePtr(out) : doll_body(out);
                const gptr model = dxh_model_of_seq(seq);
                if (!model) continue;
                const gptr root = rd32(model + ((rd32(model) & 0x80u) ? 0x14 : 0xc));
                gptr own = root;
                for (int i = 0; i < 4 && slp_in(own, 0x88) && !rd32(own + 0x84); i++) own = rd32(own + 0x10);
                if (!slp_in(own, 0x88) || !rd32(own + 0x84)) continue;
                struct SlpModel *m = 0, *old = slp;
                for (int i = 0; i < SLP_MODELS; i++) {
                    if (slp[i].model == model && slp[i].own == own && slp[i].id == rd32(own + 0x84)) m = &slp[i];
                    if (slp[i].seen < old->seen) old = &slp[i];
                }
                const int first = !m || now - m->seen > 4u;
                if (!m) { m = old; memset(m, 0, sizeof *m); m->model = model; m->own = own; m->id = rd32(own + 0x84); }
                int asleep = (rd8(seq + 0x54) & 2u) != 0;
                if (!asleep && (first || m->asleep)) {      /* (XD drops the flag of one it takes back or lets fall, though it sleeps on: the status in its bar says so) */
                    asleep = has_joutai(out, J_SLEEP);
                    if (!asleep && !first && mbl_kind(seq, (s32)rd32(model + 0x78)) == MBL_FAINT) asleep = 1;
                }
                m->bound = 0;                               /* (its joints are looked up anew for each picture: of a body that is gone none may be touched, its memory is another's) */
                if (first) m->said = 0;
                if (first) { m->from = (f32)asleep; m->begun = now; m->begun_part = 0; }
                else if (asleep != m->asleep) { m->from = slp_amount(m, mbl_part_tick); m->begun = now; m->begun_part = mbl_part_tick; }
                if (slp_say() && (first ? asleep : asleep != m->asleep))
                    colo_log("sleep eyes: model %08x (%u) %s%s, motion %d, tick %u\n", model, rd16(seq + 4), first ? "is there " : "", asleep ? "asleep" : "awake", (int)rd32(model + 0x78), now);
                m->asleep = (u8)asleep; m->seen = now; m->picture = picture; m->root = root;
            }
        }
    }
}
/* a joint's matrix on its parent with the size, turn and place v, as XD makes it (baselib HSD_MtxSRT); up: the parent, for its size */
static void slp_shut(const u8 *v, gptr up, f32 o[12])
{
    f32 s[3], r[3], k[3] = { 1.f, 1.f, 1.f };
    for (int i = 0; i < 3; i++) { s[i] = slp_f32(v + 4 * i); r[i] = slp_f32(v + 12 + 4 * i); o[4 * i + 3] = slp_f32(v + 24 + 4 * i); }
    const gptr all = rd32(up + 0x74);
    if (slp_in(all, 12)) for (int i = 0; i < 3; i++) k[i] = rdf32(all + 4 * i);
    const f32 cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    const f32 m[3][3] = { { cz * cy, cz * sx * sy - cx * sz, cz * cx * sy + sx * sz }, { sz * cy, sz * sx * sy + cx * cz, sz * cx * sy - sx * cz }, { -sy, cy * sx, cy * cx } };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o[4 * i + j] = m[i][j] * s[j] * (i == j ? 1.f : fabsf(k[i]) > 1.e-10f ? k[j] / k[i] : 0.f);
}
/* t of the way from one matrix of a joint on its parent to another: turned the short way, places and sizes evenly */
static void slp_between(const f32 *a, const f32 *b, f32 t, f32 o[12])
{
    MblPose pa, pb;
    MblPart x, y, z;
    f32 r[3][3];
    if (!mbl_pose(a, &pa) || !mbl_pose(b, &pb)) { memcpy(o, t < .5f ? a : b, 48); return; }
    mbl_quat(pa.r, x.q); mbl_quat(pb.r, y.q);
    memcpy(x.p, pa.p, 12); memcpy(x.s, pa.s, 12); memcpy(y.p, pb.p, 12); memcpy(y.s, pb.s, 12);
    mbl_mix(&x, &y, t, &z);
    if (x.q[0] * y.q[0] + x.q[1] * y.q[1] + x.q[2] * y.q[2] + x.q[3] * y.q[3] < 0) {    /* (mbl_mix leaves the way round to the signs) */
        for (int i = 0; i < 4; i++) y.q[i] = -y.q[i];
        mbl_mix(&x, &y, t, &z);
    }
    mbl_axes(z.q, r);
    for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) o[4 * i + j] = r[i][j] * z.s[j]; o[4 * i + 3] = z.p[i]; }
}
static void slp_matrix(gptr j, f32 o[12])
{
    extern void HSD_JObjSetupMatrixSub(void *);
    if ((rd32(j + 0x14) & 0x800040u) == 0x40u) HSD_JObjSetupMatrixSub(G(j));
    for (int k = 0; k < 12; k++) o[k] = rdf32(j + 0x44 + 4 * k);
}
static int slp_back(const f32 *m, f32 *o)
{
    const f32 a = m[5] * m[10] - m[6] * m[9], b = m[6] * m[8] - m[4] * m[10], c = m[4] * m[9] - m[5] * m[8], d = m[0] * a + m[1] * b + m[2] * c;
    if (!(fabsf(d) > 1.e-20f) || !isfinite(d)) return 0;
    const f32 r[9] = { a, m[2] * m[9] - m[1] * m[10], m[1] * m[6] - m[2] * m[5], b, m[0] * m[10] - m[2] * m[8], m[2] * m[4] - m[0] * m[6],
                       c, m[1] * m[8] - m[0] * m[9], m[0] * m[5] - m[1] * m[4] };
    for (int x = 0; x < 3; x++) {
        for (int y = 0; y < 3; y++) o[4 * x + y] = r[3 * x + y] / d;
        o[4 * x + 3] = -(o[4 * x] * m[3] + o[4 * x + 1] * m[7] + o[4 * x + 2] * m[11]);
    }
    return 1;
}
static void slp_times(const f32 *a, const f32 *b, f32 *o)
{
    for (int x = 0; x < 3; x++) for (int y = 0; y < 4; y++)
        o[4 * x + y] = a[4 * x] * b[y] + a[4 * x + 1] * b[4 + y] + a[4 * x + 2] * b[8 + y] + (y == 3 ? a[4 * x + 3] : 0.f);
}
/* 1: this tree is a sleeping battler's, its lids are shut, and `save` holds what was there (slp_end puts it back) */
static int slp_begin(gptr root, SlpSave *save)
{
    if (!root || !slp_open()) return 0;
    if (!g4_in_battle) { if (slp_known) { memset(slp, 0, sizeof slp); slp_known = 0; } return 0; }
    slp_battlers();
    struct SlpModel *m = 0;
    for (int i = 0; i < SLP_MODELS; i++) if (slp[i].root == root && slp[i].picture == slp_picture && slp[i].model) m = &slp[i];
    const f32 a = m ? slp_amount(m, mbl_part_tick) : 0.f;
    if (!(a > 0.f)) return 0;
    if (!m->bound) slp_bind(m);
    if (!m->n && !m->parts) return 0;
    static f32 was[SLP_LIDS][12], now[SLP_LIDS][12];
    const f32 t = a * a * (3.f - 2.f * a);
    save->n = 0; save->parts = 0;
    for (int i = 0; i < m->n; i++) {
        f32 up[12], back[12], own[12], shut[12];
        const int over = m->joint[i].over;
        const gptr j = m->joint[i].at;
        slp_matrix(j, was[i]);
        if (over < 0) slp_matrix(m->joint[i].up, up); else memcpy(up, now[over], sizeof up);
        const int there = slp_back(over < 0 ? up : was[over], back);
        if (there) slp_times(back, was[i], own);
        if (m->joint[i].lid && (there || t >= 1.f)) {
            slp_shut(m->joint[i].lid + 4, m->joint[i].up, shut);
            if (t < 1.f) slp_between(own, shut, t, shut);
            slp_times(up, shut, now[i]);
        } else if (there) slp_times(up, own, now[i]);
        else memcpy(now[i], was[i], sizeof now[i]);
        int fine = 1;
        for (int k = 0; k < 12; k++) if (!isfinite(now[i][k])) fine = 0;
        if (!fine) memcpy(now[i], was[i], sizeof now[i]);
        save->at[save->n] = j;
        for (int k = 0; k < 12; k++) save->was[save->n][k] = rd32(j + 0x44 + 4 * k);
        save->n++;
    }
    for (int i = 0; i < m->n; i++) for (int k = 0; k < 12; k++) wrf32(m->joint[i].at + 0x44 + 4 * k, now[i][k]);
    if (a >= .6f) for (int i = 0; i < m->parts; i++) {
        const gptr p = m->part[i].at, d = m->part[i].dirty;
        save->part[save->parts] = p; save->dirty[save->parts] = d; save->number[save->parts++] = rd32(p);
        wrf32(p, m->part[i].v);
        if (d) wr32(d, rd32(d) | 0x80000000u);          /* (its matrix is made anew) */
    }
    return 1;
}
static void slp_end(const SlpSave *save)
{
    for (int i = 0; i < save->n; i++) for (int k = 0; k < 12; k++) wr32(save->at[i] + 0x44 + 4 * k, save->was[i][k]);
    for (int i = 0; i < save->parts; i++) {
        wr32(save->part[i], save->number[i]);
        if (save->dirty[i]) wr32(save->dirty[i], rd32(save->dirty[i]) | 0x80000000u);
    }
}
