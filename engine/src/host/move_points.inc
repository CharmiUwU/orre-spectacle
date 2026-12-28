/* Where the points a move names are on its two Pokemon now.
 *
 * Every model brings a body map with it (16 joint numbers in each of its sequence's sections: mouth, chest, eyes, hands,
 * feet, middle and a few more), and the games' scripts tie effects, cameras and approaches to numbered points of a body.
 * A point is its joint where it stands at this moment, moved on as the move itself moves the drawing of its actor
 * (host/move_motion.inc, mvfx_pose_draw). A model that has no joint for a point answers with the usual share of its
 * height, in front of its own feet. */
#define MVFX_POINTS 1
enum { MPK_ORIGIN, MPK_MOUTH, MPK_CHEST, MPK_TAIL, MPK_EYE_L, MPK_EYE_R, MPK_HAND_L, MPK_HAND_R, MPK_HEAD, MPK_FRONT,
       MPK_MUZZLE, MPK_TOP, MPK_FOOT_L, MPK_FOOT_R, MPK_CENTER, MPK_EXTRA, MPK_COUNT, MPK_NONE = 255 };
static struct {
    gptr model;                         /* whose joints these are */
    u32 tick;                           /* when they were found: good for this tick only (below) */
    s32 map[MPK_COUNT];                 /* the numbers they were found by (a section can bring other ones) */
    gptr joint[MPK_COUNT];
    struct { u32 tick; int ok; f32 p[3], yaw; } at[MPK_COUNT];
} mvpt[2 + 2 * DX_RUNS + MVD_MORE];     /* (0 and 1; then the two of a Max Move in each run: host/max_points.inc, or of a common effect: host/common_fx.inc; then the further targets') */
static int mvpt_row(int w) { return w == 1 && mvd.at ? 1 + 2 * DX_RUNS + mvd.at : w; }      /* (while a further target has the first one's place: host/move_doubles.inc) */
static f32 mvpt_got[3];

static u32 mvpt_tick(void)
{
    extern u32 colo_retrace_count(void);
    return colo_retrace_count() + 1u;
}
/* XD works the joints of a model out from its motion only for a picture that it is in (GSmodel.cpp, _modelPreUpdate: 0x4000000). A body that a
 * move has put out of sight, or that the camera leaves out, keeps the pose of its last drawing, often its pain of the move before, though
 * its motion goes on; and what was placed on it meanwhile (the end of a beam, an explosion before the cut to it, the camera's own anchor)
 * went to that old pose. So its joints are brought to the present frame of its motion before anyone reads them, once a tick.
 * 1: it is such a one. COLO_MOVES_FX_POSED=0: as it was. */
static int mvpt_unseen(gptr model) { return model && (rd32(model) & 0x4000002u) != 0x4000002u; }
static int mvpt_posed(gptr model)
{
    extern void GSmodelForceAnimTransformUpdate(gptr model);
    static struct { gptr model; u32 tick; } done[8];
    static u32 n;
    const u32 tick = mvpt_tick();
    if (!mvpt_unseen(model) || dmh_off("COLO_MOVES_FX_POSED")) return 0;
    for (int i = 0; i < 8; i++) if (done[i].model == model && done[i].tick == tick) return 1;
    done[n & 7u].model = model;
    done[n++ & 7u].tick = tick;
    GSmodelForceAnimTransformUpdate(model);
    return 1;
}
static int mvpt_joint(gptr j, f32 *p);
/* the same for the body of row w, with what the move does with it as if it were drawn now. For the log: where its last picture had its joints,
 * from its feet as they are moved. */
static struct { u32 tick; u8 ok[MPK_COUNT]; f32 p[MPK_COUNT][3]; } mvpt_was[sizeof mvpt / sizeof *mvpt];
static void mvpt_pose(int w, const MvActor *a)
{
    const u32 tick = mvpt_tick();
    if (!mvpt_unseen(a->model)) return;
    const int first = tick - mvpt_was[w].tick > 2u;         /* (the first time for a while) */
    for (int k = 0; k < MPK_COUNT && first; k++) {
        f32 p[3], *v = mvpt_was[w].p[k];
        if (!(mvpt_was[w].ok[k] = mvfx_log() && mvpt[w].joint[k] && mvpt_joint(mvpt[w].joint[k], p))) continue;
        for (int i = 0; i < 3; i++) p[i] -= a->feet[i];
        for (int i = 0; i < 3; i++) v[i] = a->drawn ? a->drawn_by[i] - a->drawn_at[i] + a->drawn_as[i][0] * p[0] + a->drawn_as[i][1] * p[1] + a->drawn_as[i][2] * p[2] : p[i];
    }
    mvpt_was[w].tick = tick;
    if (mvpt_posed(a->model) && mvp.alive && a >= mvp.a && a < mvp.a + 2) mvpose_undrawn((int)(a - mvp.a));
}
/* The joints of one actor's body map, looked up anew each tick: another Pokemon of the same species can come in at the very
 * address the last one's model was freed from, with the same map, and only its joints would be others. */
static void mvpt_find(int who, const MvActor *a)
{
    const int w = mvpt_row(who);
    const gptr slots = rd32(a->seq + 0x9C);
    u32 sec = rd8(a->seq + 0x52);
    s32 map[MPK_COUNT];
    if (sec > 16) sec = 0;
    for (int k = 0; k < MPK_COUNT; k++) map[k] = slots ? (s32)rd32(slots + 0xD0 * sec + 0x4C + 4 * k) : -1;
    const int same = mvpt[w].model == a->model && !memcmp(map, mvpt[w].map, sizeof map);
    if (same && mvpt[w].tick == mvpt_tick()) return;
    memset(mvpt + w, 0, sizeof mvpt[w]);
    mvpt[w].model = a->model;
    mvpt[w].tick = mvpt_tick();
    memcpy(mvpt[w].map, map, sizeof map);
    static gptr nodes[MAX_POSE_JOINTS];
    const u32 flags = rd32(a->model);
    const gptr root = rd32(a->model + (flags & 0x80u ? 0x14 : 0xC));
    const int n = root ? max_pose_tree(root, nodes, 0, 0) : 0, more = flags & 0x20000u ? 1 : 0;
    int found = 0;
    for (int k = 0; k < MPK_COUNT; k++) {
        const s32 i = map[k];
        if (i < 0 || i + more >= n || (k != MPK_ORIGIN && (i == 0 || i == map[MPK_ORIGIN]))) continue;   /* (none, or the ground) */
        mvpt[w].joint[k] = nodes[i + more];
        found++;
    }
    mvpt_pose(w, a);
    if (!same && mvfx_log() && w < 2) colo_log("moves points: move-%u actor %d: %d joints, %d of 16 points\n", mv.nat, w, n, found);
}
/* a joint's place, its matrix (and its parents') brought up to date first */
static int mvpt_joint(gptr j, f32 *p)
{
    extern void HSD_JObjSetupMatrixSub(void*);
    gptr up[96];
    int n = 0;
    for (gptr q = j; q && n < 96; q = rd32(q + 0xC)) up[n++] = q;
    while (n-- > 0) if ((rd32(up[n] + 0x14) & 0x800040u) == 0x40u) HSD_JObjSetupMatrixSub(G(up[n]));
    for (int k = 0; k < 3; k++) p[k] = rdf32(j + 0x50 + 16 * k);
    return isfinite(p[0] + p[1] + p[2]);
}
static int mvpt_key(int who, const MvActor *a, int k, f32 *out)
{
    const int w = mvpt_row(who);
    const u32 tick = mvpt_tick();
    if (!mvpt[w].joint[k]) return 0;
    if (mvpt[w].at[k].tick != tick || (mvpt[w].at[k].yaw != a->yaw && mvd_faces())) {
        f32 p[3];
        int ok = mvpt_joint(mvpt[w].joint[k], p);
        for (int i = 0; ok && i < 3; i++) if (fabsf(p[i] - a->feet[i]) > 4.f * a->height + 40.f) ok = 0;
        if (ok && a->drawn) {               /* (as its last drawing was moved, and on by what it has gone since) */
            f32 q[3];
            for (int i = 0; i < 3; i++) q[i] = p[i] - a->feet[i];
            for (int i = 0; i < 3; i++)
                p[i] = a->feet[i] + a->drawn_by[i] + a->delta[i] - a->drawn_at[i] + a->drawn_as[i][0] * q[0] + a->drawn_as[i][1] * q[1] + a->drawn_as[i][2] * q[2];
        } else if (ok) for (int i = 0; i < 3; i++) p[i] += a->delta[i];
        /* and turned on by what it has turned since (two against two: one that looks at the other from the first tick on, mvd_meet, had not been drawn so yet, and
         * the lens kept to where the head of a long one had been) */
        const f32 turn = ok && mvd_faces() ? a->yaw - (a->drawn ? a->drawn_yaw : 0.f) : 0.f;
        if (turn != 0.f) {
            f32 q[3], to[3];
            for (int i = 0; i < 3; i++) q[i] = p[i] - a->feet[i] - a->delta[i];
            mvd_rotate(q, turn, to);
            for (int i = 0; i < 3; i += 2) p[i] += to[i] - q[i];
        }
        mvpt[w].at[k].tick = tick;
        mvpt[w].at[k].yaw = a->yaw;
        mvpt[w].at[k].ok = ok;
        memcpy(mvpt[w].at[k].p, p, sizeof p);
    }
    if (!mvpt[w].at[k].ok) return 0;
    memcpy(out, mvpt[w].at[k].p, 12);
    return 1;
}
/* The points by the scripts' numbers: the joints that can stand for one, best first, and the share of the height
 * a model without any of them has it at. */
static const struct { u8 key[4]; f32 share; } mvpt_points[17] = {
    [1]  = { { MPK_CENTER, MPK_CHEST, MPK_NONE, MPK_NONE }, .5f },
    [2]  = { { MPK_MUZZLE, MPK_MOUTH, MPK_HEAD, MPK_NONE }, .75f },       /* the muzzle: where a breath leaves */
    [3]  = { { MPK_CENTER, MPK_CHEST, MPK_NONE, MPK_NONE }, .5f },
    [4]  = { { MPK_TOP, MPK_HEAD, MPK_NONE, MPK_NONE }, 1.f },            /* over the head */
    [5]  = { { MPK_FRONT, MPK_CHEST, MPK_CENTER, MPK_NONE }, .5f },       /* where a body is struck */
    [6]  = { { MPK_HEAD, MPK_MOUTH, MPK_NONE, MPK_NONE }, .8f },          /* the head */
    [7]  = { { MPK_EYE_L, MPK_EYE_R, MPK_HEAD, MPK_NONE }, .85f },        /* the eyes (the middle of the two) */
    [8]  = { { MPK_MOUTH, MPK_MUZZLE, MPK_HEAD, MPK_NONE }, .78f },
    [9]  = { { MPK_CENTER, MPK_CHEST, MPK_NONE, MPK_NONE }, .5f },
    [10] = { { MPK_TAIL, MPK_CENTER, MPK_NONE, MPK_NONE }, .4f },
    [11] = { { MPK_HAND_L, MPK_CENTER, MPK_NONE, MPK_NONE }, .5f },
    [12] = { { MPK_HAND_R, MPK_CENTER, MPK_NONE, MPK_NONE }, .5f },
    [13] = { { MPK_FOOT_R, MPK_FOOT_L, MPK_NONE, MPK_NONE }, .1f },
    [14] = { { MPK_FOOT_L, MPK_FOOT_R, MPK_NONE, MPK_NONE }, .1f },
    [15] = { { MPK_CENTER, MPK_CHEST, MPK_NONE, MPK_NONE }, .5f },        /* the body itself */
};
/* The shot of a bird leaves its spread wing, but what is gathered there before, with the wing at rest or beating, stood behind it
 * and flew up and down with the wing's end (Aeroblast, Fleur Cannon): of these the beak serves. National numbers of the looks. */
static int mvpt_winged(int w, const MvActor *a)
{
    static const u16 wings[] = { 16, 17, 18, 146, 169, 227, 396, 397, 398, 468, 628, 641, 663, 715, 723, 741, 994 };
    static struct { gptr model; u32 id; int is; } of;
    if (w || !mv.user || a != mvp.a) return 0;
    const u32 id = figthOutPokemonGetPokemonDataId(mv.user) & 0xFFFFu;
    if (of.model != a->model || of.id != id) {
        const u32 nat = pokemonGetStatus(0, id, 0x65, 0) & 0xFFFFu;
        of.model = a->model;of.id = id;of.is = 0;
        for (u32 i = 0; i < sizeof wings / sizeof *wings; i++) of.is |= wings[i] == nat;
    }
    return of.is;
}
/* 1 if the muzzle of a body hangs on an arm, a tail or another limb, which swings: not on its head and not on what bears the head */
static int mvpt_above(gptr up, gptr j)
{
    for (int n = 0; j && n < 96; n++, j = rd32(j + 0xC)) if (j == up) return 1;
    return 0;
}
static int mvpt_on_limb(int w)
{
    static const u8 heads[] = { MPK_MOUTH, MPK_HEAD, MPK_TOP };
    const gptr m = mvpt[w].joint[MPK_MUZZLE], on = m ? rd32(m + 0xC) : 0;       /* (the points are leaves of their own on the bones) */
    int head = 0;
    for (u32 i = 0; on && i < sizeof heads; i++) {
        const gptr h = mvpt[w].joint[heads[i]], bone = h ? rd32(h + 0xC) : 0;
        if (bone && (mvpt_above(bone, on) || mvpt_above(on, bone))) return 0;
        head |= bone != 0;
    }
    return head;
}
/* The muzzle of a model's map is that of the special attacks: the hand, claw or tail where their motion lets go. A physical move has a blow for its
 * motion, which takes the same limb wherever it likes: Meowscarada's paw was beside its hip in Bullet Seed, hidden by its own head from our lens,
 * and Scizor's claw up behind its back in Pin Missile. So when something is shot in one, the limb is held against the mouth as the shot leaves: unless
 * it is as far ahead (a hand stretched out is), the mouth serves, for all of that use. Where nothing is shot the light belongs on the limb: the
 * fire on the fist of Focus Punch, Fell Stinger's glint on the claw. COLO_MOVES_FX_SWUNG=0: the muzzle, as it was. */
/* And one blow in twenty turns its back on the target as it lands, with the tail mostly (Kangaskhan, Dragonite, Emolga): there neither the muzzle nor
 * the mouth is on the side that the shot goes to, and what of the body is farthest ahead, the tail's end, a hand or the crown, serves. A third of them
 * have spun round to it again five ticks later, in the pose that is held then (host/move_timing.inc): with those the muzzle takes over.
 * key: the joint that serves, 0: the muzzle itself; told 1: looked at before the shot left, 2: the back is turned, 3: that was it;
 * turn: how often another joint has taken over, for what hangs there (mvset_led) */
static struct { u32 use; s32 at; int told, key, turn; } mvpt_swing;
static int mvpt_swung(int who, const MvActor *a)
{
    return a == mvp.a && !mvpt_row(who) && mvpt_swing.use == mv.started ? mvpt_swing.key : 0;
}
static u32 mvpt_turned(void) { return mvpt_swing.use == mv.started ? (u32)mvpt_swing.turn : 0u; }
/* Which way the user's face looks: held against how the head stood as the move began, with the body at rest (the bind pose does not tell it of every
 * model: Rayquaza lies coiled in it). bone: what bears the head; own: the way that the body looked then, in that bone's own axes; id: whose head it is, 0 if
 * the body was not at rest. */
static struct { u32 use, id; gptr model, bone; f32 own[3]; } mvpt_rest;
static gptr mvpt_head(void)
{
    const gptr h = mvpt[0].joint[MPK_HEAD], bone = h ? rd32(h + 0xC) : 0;
    f32 p[3];
    return bone && mvpt_joint(bone, p) ? bone : 0;
}
static void mvpt_rests(void)
{
    const MvActor *a = mvp.a;
    const gptr had = mvpt_rest.bone;
    f32 z[3], p[3];
    mvpt_rest.bone = 0;
    if (!mvpose_matches(a) || !a->root || !mvpt_joint(a->root, p)) return;
    mvpt_find(0, a);
    const gptr bone = mvpt_head();
    /* One in a hundred begins before the last motion has run out, most of them the second strike and those after it (Bullet Seed, Rock Blast), with the head
     * wherever that motion has it: what was told at rest, before the first of them, still holds. COLO_ATTACK_RESTS=0: each by the pose it finds */
    const u32 rests = !rd8(a->seq + 0x52), id = mv.user ? figthOutPokemonGetPokemonDataId(mv.user) & 0xFFFFu : 0u;
    const int told = !rests && id && id == mvpt_rest.id && bone && bone == had && a->model == mvpt_rest.model && !dmh_off("COLO_ATTACK_RESTS");
    extern f32 colo_model_rest(gptr model);                     /* (host/xd/modelattacks.inc) */
    const f32 aside = colo_model_rest(a->model), on = cosf(aside), left = sinf(aside);                      /* (some wait with the face aside of the body's way) */
    for (int k = 0; k < 3; k++) z[k] = on * rdf32(a->root + 0x4C + 16 * k) + left * rdf32(a->root + 0x44 + 16 * k);
    for (int j = 0; bone && !told && j < 3; j++) mvpt_rest.own[j] = rdf32(bone + 0x44 + 4 * j) * z[0] + rdf32(bone + 0x54 + 4 * j) * z[1] + rdf32(bone + 0x64 + 4 * j) * z[2];
    mvpt_rest.bone = bone; mvpt_rest.model = a->model; mvpt_rest.id = rests || told ? id : 0u; mvpt_rest.use = mv.started;
}
/* 1: straight at the other one, 0: aside, -1: away from it; 1 too if nothing tells. nods 1: the way it is turned alone, seen from above, for a head that
 * is thrown back or lowered has not turned away (Mareep rears up behind its breath); one that looks up or down by 70 degrees or more tells nothing */
static f32 mvpt_looks(const MvActor *a, int nods)
{
    const gptr bone = mvpt_head();
    const f32 *o = mvpt_rest.own;
    f32 d[3], q[3], l = 0.f;
    if (!bone || bone != mvpt_rest.bone || mvpt_rest.use != mv.started) return 1.f;
    for (int k = 0; k < 3; k++) d[k] = rdf32(bone + 0x44 + 16 * k) * o[0] + rdf32(bone + 0x48 + 16 * k) * o[1] + rdf32(bone + 0x4C + 16 * k) * o[2];
    for (int k = 0; k < 3; k++) q[k] = a->drawn ? a->drawn_as[k][0] * d[0] + a->drawn_as[k][1] * d[1] + a->drawn_as[k][2] * d[2] : d[k];      /* (mvpt_key) */
    for (int k = 0; k < 3; k++) l += q[k] * q[k];
    l = sqrtf(l);
    if (!(l > 1.e-6f) || !isfinite(l)) return 1.f;
    const f32 flat = sqrtf(q[0] * q[0] + q[2] * q[2]), on = a->front[0] * q[0] + a->front[2] * q[2], tells = mvpose_clamp((flat / l - .35f) / .3f, 0.f, 1.f);
    return !nods ? on / l : tells > 0.f ? 1.f - tells + tells * on / flat : 1.f;
}
/* the user's muzzle is asked for by something that its script puts there at `from` (host/move_motion.inc, colo_move_set_find): now, if the shot
 * leaves about then (eight ticks before it to ten after it); what is there long before or long after it is no shot, and as it was */
static int mvtime_touches(u32 nat);                             /* (host/move_timing.inc) */
static void mvpt_shot(s32 from)
{
    const MvActor *a = mvp.a;
    const int leaves = mvtime_release(from - 8);
    const s32 now = mvp.last;
    f32 m[3], q[3], c[3];
    if (mv.ukind != 1 || leaves < 0 || leaves > from + 10 || mvtime_touches(mv.nat) || !mvpose_matches(a) || dmh_off("COLO_MOVES_FX_SWUNG")) return;
    if (mvpt_swing.use != mv.started) { memset(&mvpt_swing, 0, sizeof mvpt_swing); mvpt_swing.use = mv.started; }
    else if (mvpt_swing.told == 3 || mvpt_swing.at == now || (mvpt_swing.told == 1 && now < leaves)) return;
    mvpt_swing.at = now;
    const int winged = mvpt_winged(0, a), had = mvpt_swing.told, was = mvpt_swing.key;
    mvpt_find(0, a);
    const f32 h = fmaxf(.1f, a->height), faces = mvpt_looks(a, 0);
    if (had == 2) {
        if (now >= leaves + 5) mvpt_swing.told = 3;
        if (faces < .4f) return;
    }
    mvpt_swing.told = now < leaves ? 1 : 3; mvpt_swing.key = 0;
    if (!mvpt_key(0, a, MPK_MOUTH, q) || !mvpt_key(0, a, winged ? MPK_MOUTH : MPK_MUZZLE, m)) return;
    const int limb = !winged && mvpt_on_limb(0);
    const f32 behind = (a->front[0] * (q[0] - m[0]) + a->front[2] * (q[2] - m[2])) / h;
    if (limb && behind > .05f) { mvpt_swing.key = MPK_MOUTH; memcpy(m, q, sizeof m); }
    if (had != 2 && faces < .2f && mvpt_key(0, a, MPK_CENTER, c) && a->front[0] * (m[0] - c[0]) + a->front[2] * (m[2] - c[2]) < 0.f) {
        static const u8 ahead[] = { MPK_TAIL, MPK_HAND_L, MPK_HAND_R, MPK_TOP };
        f32 most = .1f;
        for (u32 i = 0; i < sizeof ahead; i++) {
            if (!mvpt_key(0, a, ahead[i], q)) continue;
            const f32 on = (a->front[0] * (q[0] - c[0]) + a->front[2] * (q[2] - c[2])) / h;
            if (on > most) { most = on; mvpt_swing.key = ahead[i]; if (now >= leaves) mvpt_swing.told = 2; }
        }
    }
    if (had && was != mvpt_swing.key) mvpt_swing.turn++;
    if (mvfx_log() && (limb || had == 2 || faces < .2f)) {
        static const char *const names[MPK_COUNT] = { [0] = "the muzzle", [MPK_MOUTH] = "the mouth", [MPK_TAIL] = "the tail", [MPK_HAND_L] = "the left hand",
                                                      [MPK_HAND_R] = "the right hand", [MPK_TOP] = "the top of the head" };
        colo_log("moves points: move-%u at %d (from %d): in this blow the muzzle%s is %.2f of its height behind the mouth, the face looks %.2f to the target: %s serves%s\n",
                 mv.nat, (int)now, (int)from, limb ? ", on a limb," : "", (double)behind, (double)faces, names[mvpt_swing.key], had == 2 ? " from now on" : "");
    }
}
static int mvpt_limb(int who, const MvActor *a, u32 point)
{
    if ((point != 2 && point != 8) || !mvpose_matches(a)) return 0;
    const int key = mvpt_swung(who, a);
    if (key) return key != MPK_MOUTH && key != MPK_TOP;
    if (point != 2 || mvpt_winged(who, a)) return 0;
    mvpt_find(who, a);
    return mvpt_on_limb(mvpt_row(who));
}
/* 1 and the place of a point on one Pokemon; w: whose joints of mvpt it has */
static int mvpt_world(int w, const MvActor *a, u32 point, f32 *out)
{
    if (point == 30) point = 5;             /* (the front of the body, not the mouth: Thrash, Lunar Dance and Clanging Scales centre their pictures 20 cm above it) */
    if (point == 34) point = 16;            /* (Precipice Blades: the ground its blade breaks through; Vine Lash's smoke) */
    const int ground = point == 0 || point == 16 || point == 32;
    if (point > 15 && !ground) point = 5;
    const int live = mvpose_matches(a);
    if (live) mvpt_find(w, a);
    f32 p[3];
    if (ground) {
        /* 0: its feet, up in the air when the move has lifted it; 16: the ground below its body (a shadow, landing dust);
         * 32: the ground at its home, wherever it is */
        for (int k = 0; k < 3; k++) out[k] = a->feet[k] + (point == 32 || (point && k == 1) ? 0.f : a->delta[k]);
        if (point == 16 && live && mvpt_key(w, a, MPK_CENTER, p)) { out[0] = p[0]; out[2] = p[2]; }     /* (under the body) */
        return 1;
    }
    if (live) {
        f32 q[3];
        if (point == 7 && mvpt_key(w, a, MPK_EYE_L, p) && mvpt_key(w, a, MPK_EYE_R, q)) {
            for (int k = 0; k < 3; k++) out[k] = .5f * (p[k] + q[k]);
            return 1;
        }
        const int key = point == 2 || point == 8 ? mvpt_swung(w, a) : 0;
        if (key && mvpt_key(w, a, key, out)) return 1;
        for (int i = point == 2 && mvpt_winged(w, a); i < 4 && mvpt_points[point].key[i] != MPK_NONE; i++)
            if (mvpt_key(w, a, mvpt_points[point].key[i], out)) return 1;
    }
    for (int k = 0; k < 3; k++) out[k] = a->feet[k] + a->delta[k];
    out[1] += mvpt_points[point].share * a->height;
    return 1;
}
/* for the log: how far a point of a body that is not drawn is from where its last picture had it; -1 if it is drawn */
static f32 mvpt_old(int w, const MvActor *a, u32 point)
{
    f32 p[3], d = 0.f;
    w = mvpt_row(w);
    if (!mvpt_unseen(a->model) || point > 15 || !point || mvpt_tick() - mvpt_was[w].tick > 1u) return -1.f;
    for (int i = 0; i < 4 && mvpt_points[point].key[i] != MPK_NONE; i++) {
        const int k = mvpt_points[point].key[i];
        if (!mvpt_was[w].ok[k] || !mvpt_joint(mvpt[w].joint[k], p)) continue;
        for (int j = 0; j < 3; j++) p[j] -= a->feet[j];
        for (int j = 0; j < 3; j++) {
            const f32 v = (a->drawn ? a->drawn_by[j] - a->drawn_at[j] + a->drawn_as[j][0] * p[0] + a->drawn_as[j][1] * p[1] + a->drawn_as[j][2] * p[2] : p[j]) - mvpt_was[w].p[k][j];
            d += v * v;
        }
        return sqrtf(d);
    }
    return -1.f;
}
/* the same on the user (who 0) or the target (who 1) of the ordinary move a run plays, or of a common effect */
int colo_move_point_world(u32 run, u32 who, u32 point, f32 *out)
{
    if (cmfx_owns(run)) return cmfx_point(run, who, point, out);
    if (mxp_ask(run)) return who < 2 && mxp_point(run, who && dxr[run].mode == 3 && dxr[run].tgt, point, out);
    if (!mvp.alive || mv.r < 0 || (u32)mv.r != run || who > 1 || dxr[mv.r].mode != 4) return 0;
    const int w = mvp.self ? 0 : (int)who;
    return mvpt_world(w, &mvp.a[w], point, out);
}
/* the same for the player's side (port_src, big-endian): found or not, then the three numbers */
/* A thing in a hand (dmxmodel.inc, dm_hold; point 11 the left hand, 12 the right one). The hand is the idle's: for some attacks the map names
 * what strikes instead (a wing, Ogerpon's vine). Ogerpon (its four looks by the game's numbers, as in moves_fx.inc) has the cudgel in its rig,
 * on the right hand (feeler_e_02 on right_hand), but hidden in every clip that we have: way is how it lies there, and mine 1. For all others
 * way is that of the arm, from the joint before the hand to the hand (joints in the hand itself, a wrist's roll, are passed over). */
static int mvpt_held(const MvActor *a, u32 point, f32 *at, f32 *way, f32 *mine)
{
    static gptr nodes[MAX_POSE_JOINTS];
    const gptr slots = rd32(a->seq + 0x9C);
    if ((point != 11 && point != 12) || !slots || !mvpose_matches(a)) return 0;
    const u32 flags = rd32(a->model), look = mv.user && a == mvp.a ? figthOutPokemonGetPokemonDataId(mv.user) & 0xFFFFu : 0u;
    const gptr root = rd32(a->model + (flags & 0x80u ? 0x14 : 0xC));
    const int n = root ? max_pose_tree(root, nodes, 0, 0) : 0, more = flags & 0x20000u ? 1 : 0;
    const s32 i = (s32)rd32(slots + 0x4C + 4 * (point == 11 ? MPK_HAND_L : MPK_HAND_R));
    if (i <= 0 || i + more >= n || i == (s32)rd32(slots + 0x4C)) return 0;                       /* (none, or the ground) */
    gptr j = nodes[i + more];
    f32 p[3], q[3], d[3] = { 0.f, 0.f, 0.f }, l = 0.f;
    if (!mvpt_joint(j, p)) return 0;
    for (int k = 0; k < 3; k++) if (fabsf(p[k] - a->feet[k]) > 4.f * a->height + 40.f) return 0;
    if (point == 12 && (look == 1099 || (look >= 1161 && look <= 1163)) && rd32(j + 0xC) && mvpt_joint(rd32(j + 0xC), q)) {
        const gptr hand = rd32(j + 0xC);                                                         /* (the map's joint is a mark in its palm) */
        for (int k = 0; k < 3; k++) d[k] = -.6091f * rdf32(hand + 0x44 + 16 * k) - .7931f * rdf32(hand + 0x48 + 16 * k);
        l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        *mine = 1.f;
    } else for (int m = 0; m < 8 && l <= .04f * a->height && (j = rd32(j + 0xC)) != 0 && mvpt_joint(j, q); m++) {
        for (int k = 0; k < 3; k++) d[k] = p[k] - q[k];
        l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    }
    for (int k = 0; k < 3; k++) q[k] = p[k] - a->feet[k];
    for (int k = 0; k < 3; k++) {                                                                /* (as its last drawing was moved, mvpt_key) */
        at[k] = a->drawn ? a->feet[k] + a->drawn_by[k] + a->delta[k] - a->drawn_at[k] + a->drawn_as[k][0] * q[0] + a->drawn_as[k][1] * q[1] + a->drawn_as[k][2] * q[2]
                         : p[k] + a->delta[k];
        way[k] = l > 0.f ? (a->drawn ? a->drawn_as[k][0] * d[0] + a->drawn_as[k][1] * d[1] + a->drawn_as[k][2] * d[2] : d[k]) / l : 0.f;
    }
    return isfinite(at[0] + at[1] + at[2] + way[0] + way[1] + way[2]);
}
/* The horn that a Pokemon strikes with, as it is this moment: its foot, the way it points, then how long it is and how long a light about it is, in our units. 0: its look has
 * none in the table (a move that Metronome calls). COLO_MOVES_FX_HORNS=0: none has. */
static int mvpt_horn(int w, const MvActor *a, f32 *foot, f32 *way)
{
    extern int colo_model_horn(gptr model, f32 *foot, f32 *tip, f32 *light);
    f32 at[3], b[3], t[3], v[2][3], light = 0.f, l = 0.f, was = 0.f;
    if (!mvpose_matches(a) || dmh_off("COLO_MOVES_FX_HORNS")) return 0;
    const int key = colo_model_horn(a->model, b, t, &light) - 1;
    if (key < 0) return 0;
    mvpt_find(w, a);
    if (!mvpt_key(w, a, key, at)) return 0;
    const gptr j = mvpt[mvpt_row(w)].joint[key];
    for (int k = 0; k < 3; k++) {
        const f32 x = rdf32(j + 0x44 + 16 * k), y = rdf32(j + 0x48 + 16 * k), z = rdf32(j + 0x4C + 16 * k);
        v[0][k] = x * b[0] + y * b[1] + z * b[2];
        v[1][k] = x * (t[0] - b[0]) + y * (t[1] - b[1]) + z * (t[2] - b[2]);
        was += (t[k] - b[k]) * (t[k] - b[k]);
    }
    for (int k = 0; k < 3; k++) {                       /* (as its last drawing was moved, mvpt_key) */
        foot[k] = at[k] + (a->drawn ? a->drawn_as[k][0] * v[0][0] + a->drawn_as[k][1] * v[0][1] + a->drawn_as[k][2] * v[0][2] : v[0][k]);
        way[k] = a->drawn ? a->drawn_as[k][0] * v[1][0] + a->drawn_as[k][1] * v[1][1] + a->drawn_as[k][2] * v[1][2] : v[1][k];
        l += way[k] * way[k];
    }
    l = sqrtf(l); was = sqrtf(was);
    if (!(l > 1.e-4f) || !(was > 1.e-4f) || !isfinite(l + foot[0] + foot[1] + foot[2])) return 0;
    for (int k = 0; k < 3; k++) way[k] /= l;
    way[3] = l; way[4] = light * l / was;
    return 1;
}
static f32 mvpt_way[5];
/* found or not; point with 0x1000: a thing in that hand (then got's 3 to 5 are its way, 6: 1 the thing's own, 0 only the arm's); 0x2000: its horn (0 to 2 the foot, 3 to 5 the way, 6 its length,
 * 7 a light's about it; 8: which use of a move this is) */
u32 colo_move_point_find(u32 run, u32 who, u32 point)
{
    const u32 ok = !(point & 0x2000u) && colo_move_point_world(run, who, point & ~0x1000u, mvpt_got) ? 1u : 0u;
    f32 at[3], way[4] = { 0.f, 0.f, 0.f, 0.f };
    if (point & 0x2000u) {
        if (who < 2 && mvp.alive && mv.r >= 0 && (u32)mv.r == run && mvpt_horn(mvp.self ? 0 : (int)who, &mvp.a[mvp.self ? 0 : who], mvpt_got, mvpt_way)) return 1u;
        memset(mvpt_way, 0, sizeof mvpt_way);
        return 0u;
    }
    if (!(point & 0x1000u)) return ok;
    if (ok && who < 2 && mvp.alive && mv.r >= 0 && (u32)mv.r == run && mvpt_held(&mvp.a[mvp.self ? 0 : who], point & 0xFFu, at, way, way + 3))
        memcpy(mvpt_got, at, sizeof at);
    else memset(way, 0, sizeof way);
    memcpy(mvpt_way, way, sizeof way);
    return ok;
}
f32 colo_move_point_got(u32 axis) { return axis < 3 ? mvpt_got[axis] : axis < 8 ? mvpt_way[axis - 3] : axis == 8 ? 1.f + (f32)(mv.started & 0x3FFFFFu) : 0.f; }
