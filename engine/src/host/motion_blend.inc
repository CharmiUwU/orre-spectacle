/* From one motion of a battler to the next.
 * XD starts every motion on its first frame with nothing in between, so an attack, a blow and the way back to rest each
 * jump from one pose to another. The last two poses on screen are kept here. For some ticks after a change the joints go
 * from there to the new motion, on their parents' axes, so limbs keep their length: turns by quaternions, one way round to
 * the end, places and sizes evenly. The old pose is not a still one: it runs on at the speed it had and comes to rest, so
 * nothing stops dead before it turns. How long it takes goes by how far apart the two are: a body that is near is there
 * soon, one that is far does not shoot across. A blow is felt at once, fastest in its first tick; an attack is itself
 * well before its own blow; the way back to rest is easy. A motion that starts again is a change too, and so is a rest that
 * XD moves to another place (it does so to end it as an attack begins).
 * Only the matrices of that one draw are changed, and every word is put back after it: the motion's own clock, the battle
 * and whatever else reads the joints see XD's own pose, so nothing waits for this. A battler that moves, grows or is
 * swapped does so at once (the root is never blended), as does a part that is put away or taken out. Trainers, menus and
 * the field are left alone. The images a move leaves behind its user (blurEffect, series-xd/916) are older frames of the
 * motion: drawn as they are.
 * Two equal Pokemon that breathe in step: one goes a little quicker until they no longer do (mbl_apart).
 * COLO_MOTION_BLEND=0: off. COLO_MOTION_BLEND_LOG=1: each change. */
enum { MBL_MODELS = 8 };
typedef struct { f32 r[3][3], p[3], s[3]; } MblPose;    /* a joint in the world: its axes (unit columns), place and size */
typedef struct { f32 q[4], p[3], s[3]; } MblPart;       /* the same on its parent's axes, over the model's own size */
enum { MBL_REST, MBL_ATTACK, MBL_HIT, MBL_FAINT };
static struct MblModel {
    gptr model, root, seq;
    int n, have, made, last;        /* joints; the drawings kept (0 to 2); this one is not XD's own pose; which is the newer */
    int kind, quick;
    u32 seen, tick, begun;
    f32 part, begun_part, gap;      /* (a picture between two ticks: .5); the ticks between the two drawings kept */
    f32 time, before;               /* mbl_time and mbl_before at its last drawing */
    f32 len, carry;                 /* len 0: XD's own pose is drawn; carry: how soon the old motion comes to rest */
    s32 motion;
    f32 frame, rate;
    f32 mark[3][12];                /* some joints as XD had them, to know a later pass of the same picture by */
    gptr node[MAX_POSE_JOINTS];
    f32 shown[2][MAX_POSE_JOINTS][12];
    MblPart from[MAX_POSE_JOINTS];
    f32 spin[MAX_POSE_JOINTS][3], slide[MAX_POSE_JOINTS][3], near[MAX_POSE_JOINTS][4];
} mbl[MBL_MODELS];
static u32 mbl_tick, mbl_picture;
static f32 mbl_part_tick;
static f32 mbl_time, mbl_before;                        /* what XD's motions have gone on by, with this picture and without it */
static int mbl_known;
extern int colo_xd_images;                              /* host/xd/gxfifo.c */
extern u32 GXPC_FrameCount(void);

static int mbl_tree(gptr j, int up, gptr *nodes, s16 *parent, int n, int depth)
{
    if (depth > 80) return -1;
    while (j) {
        if (n < 0 || n >= MAX_POSE_JOINTS) return -1;
        const int at = n++;
        nodes[at] = j; parent[at] = (s16)up;
        if (rd32(j + 0x10) && !(rd32(j + 0x14) & 0x1000u)) n = mbl_tree(rd32(j + 0x10), at, nodes, parent, n, depth + 1);
        if (n < 0) return -1;
        j = depth ? rd32(j + 8) : 0;
    }
    return n;
}
/* false: a joint without a size on some axis (a part put away), whose axes say nothing */
static int mbl_pose(const f32 *m, MblPose *o)
{
    int whole = 1;
    for (int c = 0; c < 3; c++) {
        const f32 l = sqrtf(m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c]);
        o->s[c] = l; o->p[c] = m[4 * c + 3];
        if (!(l > 1.e-5f) || !isfinite(l)) whole = 0;
        for (int i = 0; i < 3; i++) o->r[i][c] = l > 1.e-5f ? m[4 * i + c] / l : i == c;
    }
    if (whole) {   /* square them up: a sheared joint's axes are not at right angles */
        f32 (*r)[3] = o->r;
        f32 d = r[0][0] * r[0][1] + r[1][0] * r[1][1] + r[2][0] * r[2][1];
        for (int i = 0; i < 3; i++) r[i][1] -= d * r[i][0];
        d = sqrtf(r[0][1] * r[0][1] + r[1][1] * r[1][1] + r[2][1] * r[2][1]);
        if (!(d > 1.e-3f)) return 0;
        for (int i = 0; i < 3; i++) r[i][1] /= d;
        const f32 z[3] = { r[1][0] * r[2][1] - r[2][0] * r[1][1], r[2][0] * r[0][1] - r[0][0] * r[2][1], r[0][0] * r[1][1] - r[1][0] * r[0][1] };
        if (z[0] * r[0][2] + z[1] * r[1][2] + z[2] * r[2][2] < 0) o->s[2] = -o->s[2];   /* (a mirrored joint) */
        for (int i = 0; i < 3; i++) r[i][2] = z[i];
    }
    return whole;
}
static void mbl_quat(f32 r[3][3], f32 *q)
{
    const f32 t = r[0][0] + r[1][1] + r[2][2];
    if (t > 0) {
        const f32 s = 2.f * sqrtf(t + 1.f);
        q[3] = .25f * s; q[0] = (r[2][1] - r[1][2]) / s; q[1] = (r[0][2] - r[2][0]) / s; q[2] = (r[1][0] - r[0][1]) / s;
    } else {
        const int i = r[1][1] > r[0][0] ? (r[2][2] > r[1][1] ? 2 : 1) : (r[2][2] > r[0][0] ? 2 : 0), j = (i + 1) % 3, k = (i + 2) % 3;
        const f32 s = 2.f * sqrtf(fmaxf(1.e-12f, 1.f + r[i][i] - r[j][j] - r[k][k]));
        q[i] = .25f * s; q[3] = (r[k][j] - r[j][k]) / s; q[j] = (r[j][i] + r[i][j]) / s; q[k] = (r[k][i] + r[i][k]) / s;
    }
    const f32 l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++) q[i] = l > 1.e-6f ? q[i] / l : i == 3;
}
static void mbl_axes(const f32 *q, f32 r[3][3])
{
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    r[0][0] = 1 - 2 * (y * y + z * z); r[0][1] = 2 * (x * y - z * w); r[0][2] = 2 * (x * z + y * w);
    r[1][0] = 2 * (x * y + z * w); r[1][1] = 1 - 2 * (x * x + z * z); r[1][2] = 2 * (y * z - x * w);
    r[2][0] = 2 * (x * z - y * w); r[2][1] = 2 * (y * z + x * w); r[2][2] = 1 - 2 * (x * x + y * y);
}
/* the joint `a` on the axes of its parent `up`, over the model's own size g */
static void mbl_part(const MblPose *a, const MblPose *up, f32 g, MblPart *o)
{
    f32 r[3][3];
    for (int i = 0; i < 3; i++) {
        o->p[i] = 0;
        for (int k = 0; k < 3; k++) o->p[i] += up->r[k][i] * (a->p[k] - up->p[k]) / g;
        o->s[i] = a->s[i] / g;
        for (int j = 0; j < 3; j++) r[i][j] = up->r[0][i] * a->r[0][j] + up->r[1][i] * a->r[1][j] + up->r[2][i] * a->r[2][j];
    }
    mbl_quat(r, o->q);
}
/* the turn from b to a on their parent's axes, as its axis times its angle, the short way */
static void mbl_between(const f32 *a, const f32 *b, f32 *v)
{
    const f32 q[3] = { -a[3] * b[0] + a[0] * b[3] - a[1] * b[2] + a[2] * b[1], -a[3] * b[1] + a[1] * b[3] - a[2] * b[0] + a[0] * b[2],
                       -a[3] * b[2] + a[2] * b[3] - a[0] * b[1] + a[1] * b[0] };
    const f32 w = a[3] * b[3] + a[0] * b[0] + a[1] * b[1] + a[2] * b[2], way = w < 0 ? -1.f : 1.f;
    const f32 l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]), k = l > 1.e-6f ? 2.f * atan2f(l, w * way) * way / l : 2.f * way;
    for (int i = 0; i < 3; i++) v[i] = q[i] * k;
}
/* q turned on by k times v */
static void mbl_on(const f32 *q, const f32 *v, f32 k, f32 *o)
{
    const f32 l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), a = .5f * l * k;
    if (!(a > 1.e-6f)) { memcpy(o, q, 16); return; }
    const f32 s = sinf(a) / l, x = v[0] * s, y = v[1] * s, z = v[2] * s, w = cosf(a);
    o[0] = w * q[0] + x * q[3] + y * q[2] - z * q[1]; o[1] = w * q[1] + y * q[3] + z * q[0] - x * q[2];
    o[2] = w * q[2] + z * q[3] + x * q[1] - y * q[0]; o[3] = w * q[3] - x * q[0] - y * q[1] - z * q[2];
}
/* t of the way from a to b; the signs of the two turns say which way round */
static void mbl_mix(const MblPart *a, const MblPart *b, f32 t, MblPart *o)
{
    const f32 c = fmaxf(-1.f, fminf(1.f, a->q[0] * b->q[0] + a->q[1] * b->q[1] + a->q[2] * b->q[2] + a->q[3] * b->q[3]));
    f32 u = 1.f - t, v = t, l = 0;
    if (c < .9995f && c > -.995f) { const f32 w = acosf(c), s = sinf(w); u = sinf(u * w) / s; v = sinf(v * w) / s; }
    for (int i = 0; i < 4; i++) { o->q[i] = u * a->q[i] + v * b->q[i]; l += o->q[i] * o->q[i]; }
    l = l > 1.e-6f ? 1.f / sqrtf(l) : 0;
    for (int i = 0; i < 4; i++) o->q[i] = l ? o->q[i] * l : b->q[i];
    for (int i = 0; i < 3; i++) { o->p[i] = a->p[i] + t * (b->p[i] - a->p[i]); o->s[i] = a->s[i] + t * (b->s[i] - a->s[i]); }
}
/* put away in one pose and there in the other: such a part is not grown or shrunk. (Folded feathers and drawn in chains,
 * down to a fortieth of their size, are not put away.) */
static int mbl_other_size(const MblPart *a, const MblPart *b)
{
    for (int i = 0; i < 3; i++) {
        const f32 x = fabsf(a->s[i]), y = fabsf(b->s[i]);
        if (x > 60.f * y || y > 60.f * x) return 1;
    }
    return 0;
}
/* every joint of a drawing; the ones without a size on the axes of their parent. 0: nothing to go by */
static int mbl_poses(const f32 (*m)[12], const s16 *parent, int n, MblPose *o, u8 *whole)
{
    for (int i = 0; i < n; i++) {
        whole[i] = (u8)mbl_pose(m[i], &o[i]);
        if (!whole[i] && i) memcpy(o[i].r, o[parent[i]].r, sizeof o->r);
    }
    return whole[0] && o[0].s[0] > 1.e-4f;
}
/* two of a kind at rest, in step: one goes an eighth quicker until they are a fifth of the loop apart. (XD sets a motion's
 * rate itself whenever it starts one or moves the rest: modelSequence.cpp DoAnimation, DoDefaultAnimation, ModelMotionStart.) */
static void mbl_apart(void)
{
    extern void GSmodelSetAnimRate(gptr model, f32 rate);
    for (int i = 0; i < MBL_MODELS; i++) {
        struct MblModel *m = &mbl[i];
        if (m->seen != mbl_tick || !m->have || m->kind != MBL_REST || rd32(m->model + 0x74) != 1 || (s32)rd32(m->model + 0x78) != m->motion) { m->quick = 0; continue; }
        const f32 rate = rdf32(m->model + 0x7c), end = rdf32(m->model + 0x88);
        int close = 0;
        for (int k = 0; k < i && !close && end > 8.f; k++) {
            const struct MblModel *o = &mbl[k];
            if (o->seen != mbl_tick || !o->have || o->n != m->n || rd32(o->model + 0x78) != rd32(m->model + 0x78) || rd32(o->model + 0x74) != 1 || rdf32(o->model + 0x88) != end
                || rd16(o->seq + 4) != rd16(m->seq + 4)) continue;
            const f32 d = fabsf(rdf32(o->model + 0x80) - rdf32(m->model + 0x80)) / end;
            close = fminf(d, 1.f - d) < (m->quick ? .2f : .12f);
        }
        if (close && rate == .5f) { GSmodelSetAnimRate(m->model, .5625f); m->quick = 1; }
        else if (!close && m->quick) { if (rate == .5625f) GSmodelSetAnimRate(m->model, .5f); m->quick = 0; }
    }
}
/* the battlers on the field, once a tick */
static void mbl_battlers(void)
{
    extern f32 GSgfxVideoGetLastRenderTime(void);
    const u32 now = g8d_now(), picture = GXPC_FrameCount();
    if (!mbl_known) mbl_time = mbl_before = 0;
    if (!mbl_known || picture != mbl_picture) { mbl_before = mbl_time; mbl_time += GSgfxVideoGetLastRenderTime(); }
    if (mbl_known && mbl_tick == now) {       /* (120 pictures a second: every second one lies between two ticks) */
        if (picture != mbl_picture) { mbl_part_tick = .5f; mbl_picture = picture; }
        return;
    }
    mbl_tick = now; mbl_known = 1; mbl_picture = picture; mbl_part_tick = 0;
    for (u32 side = 0; side < 2; side++) {
        const gptr s = fightFloorGetValidFightSidePtr(0, side);
        for (u32 t = 0; s && t < 2; t++) {
            const gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
            for (u32 k = 0; trainer && k < 2; k++) {
                const gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, k), seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
                const gptr model = dxh_model_of_seq(seq);
                if (!model) continue;
                const gptr root = rd32(model + ((rd32(model) & 0x80u) ? 0x14 : 0xc));
                int at = -1, old = 0;
                for (int i = 0; i < MBL_MODELS; i++) {
                    if (mbl[i].model == model && mbl[i].root == root) at = i;
                    if (mbl[i].seen < mbl[old].seen) old = i;
                }
                if (at < 0) { at = old; mbl[at].model = model; mbl[at].root = root; mbl[at].n = mbl[at].have = mbl[at].quick = 0; mbl[at].len = 0; }
                mbl[at].seen = now; mbl[at].seq = seq;
            }
        }
    }
    mbl_apart();
}
/* what a motion is to its model: by the motion itself, for XD names the section some time before it plays it */
static gptr mbl_slot(gptr seq, u32 k) { const gptr all = rd32(seq + 0x9c); return all && k < rd8(seq + 0x51) ? all + 0xd0 * k : 0; }
static int mbl_kind(gptr seq, s32 motion)
{
    static const struct { u8 slot, kind; } of[] = { { 0, MBL_REST }, { 16, MBL_REST }, { 11, MBL_REST }, { 10, MBL_FAINT }, { 8, MBL_HIT }, { 9, MBL_HIT } };
    for (u32 i = 0; i < sizeof of / sizeof *of; i++) {
        const gptr s = mbl_slot(seq, of[i].slot);
        if (s && (!i || rd32(s + 0x8c)) && motion == (s32)rd32(s + 0x90)) return of[i].kind;
    }
    return MBL_ATTACK;
}
/* the ticks from one motion to the next, for joints `far` apart (body sizes, all of them together) */
static f32 mbl_length(const struct MblModel *m, int again, f32 far)
{
    switch (m->kind) {
    case MBL_HIT: return fminf(8.f, 5.f + 15.f * far);
    case MBL_FAINT: return fminf(16.f, 8.f + 40.f * far);
    case MBL_REST: return again ? fminf(24.f, 12.f + 90.f * far) : fminf(26.f, 10.f + 70.f * far);
    }
    f32 len = fminf(13.f, 6.f + 60.f * far);
    for (u32 k = 1; k < 16; k++) {          /* well before its own blow (+0x14 of its section: seconds at XD's own speed) */
        const gptr s = mbl_slot(m->seq, k);
        if (!s || (s32)rd32(s + 0x90) != m->motion) continue;
        const f32 blow = (30.f * rdf32(s + 0x14) - m->frame) / fmaxf(m->rate, .1f);
        if (isfinite(blow) && blow > 4.f) len = fminf(len, fmaxf(4.f, .6f * blow));
        break;
    }
    return len;
}
/* a joint more or less (XD hangs a point on the body for an effect): the drawings kept follow their own joints */
static void mbl_follow(struct MblModel *m, const gptr *nodes, int n)
{
    static struct MblModel was;
    int at = 0, found = 0;
    if (!m->have || m->n < 3) { m->have = 0; m->len = 0; return; }
    memcpy(&was, m, sizeof was);
    for (int i = 0; i < n; i++) {
        int k = at;
        while (k < was.n && was.node[k] != nodes[i]) k++;
        if (k < was.n) {
            for (int h = 0; h < 2; h++) memcpy(m->shown[h][i], was.shown[h][k], sizeof m->shown[h][i]);
            m->from[i] = was.from[k]; at = k + 1; found++;
            memcpy(m->spin[i], was.spin[k], sizeof m->spin[i]); memcpy(m->slide[i], was.slide[k], sizeof m->slide[i]); memcpy(m->near[i], was.near[k], sizeof m->near[i]);
        } else {                            /* (without a size: it is taken as it is) */
            for (int h = 0; h < 2; h++) memset(m->shown[h][i], 0, sizeof m->shown[h][i]);
            memset(&m->from[i], 0, sizeof m->from[i]); memset(m->spin[i], 0, sizeof m->spin[i]); memset(m->slide[i], 0, sizeof m->slide[i]); memset(m->near[i], 0, sizeof m->near[i]);
        }
    }
    if (found < n - 8 || nodes[0] != was.node[0]) { m->have = 0; m->len = 0; }
}
/* 1: the battler of this tree is between two motions, and `save` holds what its joints were (mbl_restore puts it back) */
typedef struct { int n; gptr nodes[MAX_POSE_JOINTS]; f32 was[MAX_POSE_JOINTS][12]; } MblSave;
/* a change: where each joint is, how fast it goes, how far the new motion is and so how long the way takes */
static f32 mbl_change(struct MblModel *m, const MblPose *cur, const u8 *whole, const s16 *parent, const gptr *nodes, int n, int again)
{
    static MblPose one[MAX_POSE_JOINTS], two[MAX_POSE_JOINTS];
    static u8 whole1[MAX_POSE_JOINTS], whole2[MAX_POSE_JOINTS];
    if (!mbl_poses((const f32 (*)[12])m->shown[m->last], parent, n, one, whole1)) return 0;
    const int moving = m->have > 1 && m->gap <= 2.f && mbl_poses((const f32 (*)[12])m->shown[!m->last], parent, n, two, whole2);
    /* the joints that hold the body's surface: how far apart they are, and what their turns do to the surface around them */
    f32 way = 0, turn = 0, lo[3] = { 1.e30f, 1.e30f, 1.e30f }, hi[3] = { -1.e30f, -1.e30f, -1.e30f }, all[2] = { 1.e30f, -1.e30f };
    int count = 0;
    for (int i = 1; i < n; i++) {
        const u32 flags = rd32(nodes[i] + 0x14);
        if (!whole[i] || !whole1[i]) continue;
        const f32 high = sqrtf((cur[i].p[0] - cur[0].p[0]) * (cur[i].p[0] - cur[0].p[0]) + (cur[i].p[1] - cur[0].p[1]) * (cur[i].p[1] - cur[0].p[1]) + (cur[i].p[2] - cur[0].p[2]) * (cur[i].p[2] - cur[0].p[2])) / cur[0].s[0];
        all[0] = fminf(all[0], high); all[1] = fmaxf(all[1], high);
        if (!(flags & 1u) && (!rd32(nodes[i] + 0x18) || (flags & 0x4030u))) continue;
        f32 same = 0;
        for (int x = 0; x < 3; x++) {
            f32 a = 0, b = 0;
            for (int y = 0; y < 3; y++) { a += one[0].r[y][x] * (one[i].p[y] - one[0].p[y]) / one[0].s[0]; b += cur[0].r[y][x] * (cur[i].p[y] - cur[0].p[y]) / cur[0].s[0]; }
            way += (b - a) * (b - a); lo[x] = fminf(lo[x], b); hi[x] = fmaxf(hi[x], b);
            for (int y = 0; y < 3; y++) {
                f32 u = 0, v = 0;
                for (int z = 0; z < 3; z++) { u += one[0].r[z][x] * one[i].r[z][y]; v += cur[0].r[z][x] * cur[i].r[z][y]; }
                same += u * v;
            }
        }
        turn += fmaxf(0.f, 3.f - same) * (2.f / 3.f);
        count++;
    }
    const f32 size = fmaxf(fmaxf(hi[0] - lo[0], .3f * (all[1] - all[0])), fmaxf(hi[1] - lo[1], hi[2] - lo[2]));
    if (!count || !(size > 1.e-5f) || !isfinite(size)) return 0;
    const f32 far = sqrtf(way / (f32)count) / size + .4f * sqrtf(turn) / (f32)count;     /* (few joints: each holds more of the body) */
    m->len = mbl_length(m, again, far); m->carry = m->kind == MBL_HIT ? .6f : .3f;
    m->begun = m->tick; m->begun_part = m->part;
    for (int i = 1; i < n; i++) {
        MblPart b, c;
        mbl_part(&one[i], &one[parent[i]], one[0].s[0], &m->from[i]);
        mbl_part(&cur[i], &cur[parent[i]], cur[0].s[0], &b);
        for (int x = 0; x < 3; x++) m->spin[i][x] = m->slide[i][x] = 0;
        if (moving && whole1[i] && whole2[i]) {
            mbl_part(&two[i], &two[parent[i]], two[0].s[0], &c);
            if (!mbl_other_size(&m->from[i], &c)) {
                f32 w = 0, v = 0;
                mbl_between(m->from[i].q, c.q, m->spin[i]);
                for (int x = 0; x < 3; x++) {
                    m->spin[i][x] /= m->gap; m->slide[i][x] = (m->from[i].p[x] - c.p[x]) / m->gap;
                    w += m->spin[i][x] * m->spin[i][x]; v += m->slide[i][x] * m->slide[i][x];
                }
                w = sqrtf(w); v = sqrtf(v);
                if (w > .12f) for (int x = 0; x < 3; x++) m->spin[i][x] *= .12f / w;
                if (v > .02f * size) for (int x = 0; x < 3; x++) m->slide[i][x] *= .02f * size / v;
            }
        }
        f32 same = 0;
        for (int x = 0; x < 4; x++) same += m->from[i].q[x] * b.q[x];
        for (int x = 0; x < 4; x++) m->near[i][x] = same < 0 ? -b.q[x] : b.q[x];
    }
    return far;
}
/* the drawing between the two motions, `age` ticks after the change */
static void mbl_draw(struct MblModel *m, const MblPose *cur, const u8 *whole, const s16 *parent, const MblSave *save, f32 age, f32 (*shown)[12])
{
    static MblPose mix[MAX_POSE_JOINTS];
    const int n = save->n;
    const f32 g = cur[0].s[0], u = fminf(1.f, age / (m->len + 1.f)), on_for = (1.f - expf(-m->carry * age)) / m->carry;
    const f32 t = m->kind == MBL_HIT ? u * (2.f - u) : u * u * (3.f - 2.f * u);
    mix[0] = cur[0];
    memcpy(shown[0], save->was[0], sizeof shown[0]);
    for (int i = 1; i < n; i++) {
        const MblPose *to = &mix[parent[i]];
        MblPart b, c;
        f32 r[3][3], *out = shown[i], same = 0;
        mbl_part(&cur[i], &cur[parent[i]], g, &b);
        for (int x = 0; x < 4; x++) same += b.q[x] * m->near[i][x];
        for (int x = 0; x < 4; x++) m->near[i][x] = b.q[x] = same < 0 ? -b.q[x] : b.q[x];
        if (mbl_other_size(&m->from[i], &b)) c = b;
        else {
            MblPart a = m->from[i];
            mbl_on(m->from[i].q, m->spin[i], on_for, a.q);
            for (int x = 0; x < 3; x++) a.p[x] += m->slide[i][x] * on_for;
            mbl_mix(&a, &b, t, &c);
        }
        mbl_axes(c.q, r);
        for (int x = 0; x < 3; x++) {
            mix[i].p[x] = to->p[x]; mix[i].s[x] = c.s[x] * g;
            for (int y = 0; y < 3; y++) {
                mix[i].p[x] += to->r[x][y] * c.p[y] * g;
                mix[i].r[x][y] = to->r[x][0] * r[0][y] + to->r[x][1] * r[1][y] + to->r[x][2] * r[2][y];
            }
        }
        /* what the mix changes of the joint as it is, so its own skew stays and the end of the blend is exact */
        for (int k = 0; k < 3; k++) {
            f32 own[3] = { 0, 0, 0 };
            if (whole[i]) for (int x = 0; x < 3; x++) {
                for (int y = 0; y < 3; y++) own[x] += cur[i].r[y][x] * save->was[i][4 * y + k];
                own[x] *= mix[i].s[k] / cur[i].s[k];     /* (a size is a column's length: by the row, a skewed joint thin on one axis, a flame's, grew to a spear) */
            } else own[k] = mix[i].s[k];
            for (int x = 0; x < 3; x++) out[4 * x + k] = mix[i].r[x][0] * own[0] + mix[i].r[x][1] * own[1] + mix[i].r[x][2] * own[2];
        }
        for (int x = 0; x < 3; x++) out[4 * x + 3] = mix[i].p[x];
        int fine = 1;
        for (int k = 0; k < 12; k++) if (!isfinite(out[k])) fine = 0;
        if (!fine) { memcpy(out, save->was[i], sizeof save->was[i]); mix[i] = cur[i]; }
    }
}
static int mbl_begin(gptr root, MblSave *save)
{
    extern void HSD_JObjSetupMatrixSub(void *);
    extern f32 GSmodelGetAnimFrame(gptr model);
    static int on = -1, say;
    if (on < 0) { on = !dmh_off("COLO_MOTION_BLEND"); const char *e = getenv("COLO_MOTION_BLEND_LOG"); say = e && *e && *e != '0'; }
    if (!on || !root || colo_xd_images) return 0;
    if (!g4_in_battle) { if (mbl_known) { memset(mbl, 0, sizeof mbl); mbl_known = 0; } return 0; }
    mbl_battlers();
    struct MblModel *m = 0;
    for (int i = 0; i < MBL_MODELS; i++) if (mbl[i].root == root && mbl[i].seen == mbl_tick) m = &mbl[i];
    if (!m || (rd32(m->model) & 0x80u)) return 0;
    const u32 now = mbl_tick;
    const f32 part = mbl_part_tick;
    const int later = m->have && m->tick == now && m->part == part;      /* a later pass of the same picture */
    if (later && !m->made) return 0;
    static s16 parent[MAX_POSE_JOINTS];
    const int n = mbl_tree(root, -1, save->nodes, parent, 0, 0);
    if (n < 3) { m->n = m->have = 0; m->len = 0; return 0; }
    for (int i = 0; i < n; i++) {
        if ((rd32(save->nodes[i] + 0x14) & 0x800040u) == 0x40u) HSD_JObjSetupMatrixSub(G(save->nodes[i]));
        for (int k = 0; k < 12; k++) save->was[i][k] = rdf32(save->nodes[i] + 0x44 + 4 * k);
    }
    save->n = n;
    static MblPose cur[MAX_POSE_JOINTS];
    static u8 whole[MAX_POSE_JOINTS];
    const int some[3] = { 0, n / 2, n - 1 };
    int same = later && m->n == n;
    for (int k = 0; k < 3; k++) { if (same && memcmp(m->mark[k], save->was[some[k]], sizeof m->mark[k])) same = 0; }
    for (int k = 0; k < 3; k++) memcpy(m->mark[k], save->was[some[k]], sizeof m->mark[k]);
    f32 (*shown)[12];
    if (m->n != n || memcmp(m->node, save->nodes, sizeof m->node[0] * (size_t)n)) {
        mbl_follow(m, save->nodes, n);
        m->n = n; memcpy(m->node, save->nodes, sizeof m->node[0] * (size_t)n);
    }
    if (later && m->have) {
        shown = m->shown[m->last];
        if (!same) {
            if (!mbl_poses((const f32 (*)[12])save->was, parent, n, cur, whole)) return 0;
            mbl_draw(m, cur, whole, parent, save, (f32)(now - m->begun) + part - m->begun_part, shown);
        }
    } else {
        const s32 motion = (s32)rd32(m->model + 0x78), looped = rd32(m->model + 0x74) == 1, before = m->motion;
        const f32 frame = GSmodelGetAnimFrame(m->model), rate = rdf32(m->model + 0x7c), end = rdf32(m->model + 0x88), before_at = m->frame;
        const f32 dt = (f32)(now - m->tick) + part - m->part, fast = fmaxf(rate, m->rate), step = fast * dt;
        /* (where the machine stumbles, XD's motions go on by the time that passed and the battle's clock by less) */
        const f32 passed = fmaxf(dt, fmaxf(mbl_time - m->time, mbl_before - m->before));
        if (!(dt <= 4.f)) m->have = 0;                  /* one that was out of sight: nothing to go on from */
        if (!m->have) { m->len = 0; m->kind = mbl_kind(m->seq, motion); }
        f32 d = frame - m->frame - step;
        if (looped && d < -.5f * end) d += end;         /* (round its loop) */
        const int event = m->have && (motion != m->motion || d < -1.01f - step || d > 1.01f + fast * passed);
        const int posed = (event || m->len > 0) && mbl_poses((const f32 (*)[12])save->was, parent, n, cur, whole);
        m->motion = motion; m->frame = frame; m->rate = rate;
        if (event) {
            m->kind = mbl_kind(m->seq, motion);
            m->len = 0;
            const f32 far = posed ? mbl_change(m, cur, whole, parent, save->nodes, n, motion == before) : 0;
            if (say) colo_log("motion blend: model %08x motion %d at %.1f -> %d at %.1f (%s): %.3f apart, %.1f ticks, %d joints, tick %u\n", m->model, before, (double)before_at, motion, (double)frame,
                              m->kind == MBL_REST ? "rest" : m->kind == MBL_HIT ? "hit" : m->kind == MBL_FAINT ? "faint" : "attack", (double)far, (double)m->len, n, now);
        }
        /* this drawing takes the older one's place */
        const f32 age = (f32)(now - m->begun) + part - m->begun_part;
        m->gap = m->have ? passed : 0; m->have = m->have < 2 ? m->have + 1 : 2; m->last = !m->last;
        m->tick = now; m->part = part; m->time = mbl_time; m->before = mbl_before;
        shown = m->shown[m->last];
        if (m->len > 0 && age >= m->len + 1.f) m->len = 0;
        m->made = m->len > 0 && posed;
        if (m->made) mbl_draw(m, cur, whole, parent, save, age, shown);
        else { memcpy(shown, save->was, sizeof save->was[0] * (size_t)n); return 0; }
    }
    if (!m->made) return 0;
    for (int i = 1; i < n; i++) for (int k = 0; k < 12; k++) wrf32(save->nodes[i] + 0x44 + 4 * k, shown[i][k]);
    return 1;
}
static void mbl_restore(const MblSave *save)
{
    for (int i = 1; i < save->n; i++) for (int k = 0; k < 12; k++) wrf32(save->nodes[i] + 0x44 + 4 * k, save->was[i][k]);
}
