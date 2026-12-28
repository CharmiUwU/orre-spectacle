/* Where the points a Max Move's script names are on its two Pokemon, and on the giant that goes back.
 *
 * Only for files that keep the scripts' own places (header flag 0x100; port_src/xd/dmxplaces.inc asks through
 * colo_move_set_find). The joints are found as for the ordinary moves (host/move_points.inc: the 16 joints of a model's
 * body map); what is different here: the user is always a giant, nobody is moved by the script, and the file says itself
 * which set goes along with its point (its span is empty then, `to` before `from`). What does not go along stays where
 * its point was on the tick its command began: so every tick's places are kept (`was`), by the file's own count. */
enum { MXP_SLOT = 2,        /* (mvpt[]: 0 and 1 are the ordinary moves') */
       MXP_TICKS = 512, MXP_POINTS = 17 };
static struct {
    u32 start;              /* whose run the measures are of */
    MvActor a[2];           /* the user, its target */
    int own[2];             /* 1: there is a model to ask */
    f32 front[2];           /* how far ahead of its feet the body's front is at half its height (at rest) */
    s32 first, last;        /* the ticks of which `was` has the points' places */
    f32 was[2][MXP_TICKS][MXP_POINTS][3];
} mxp[DX_RUNS];

static int mxp_ask(u32 run)
{
    return run < DX_RUNS && dxr[run].on && dxr[run].exact && dxr[run].sizes && (dxr[run].mode == 2 || dxr[run].mode == 3);
}
/* The front of a body at half its height: the farthest joint ahead between a quarter and three quarters of it, without the
 * few that stick out (a hand, a tail's tip), and a little flesh. A giant is as wide as it is high: what bursts at the
 * point in front of it must not burst inside. */
static f32 mxp_front(const MvActor *a)
{
    f32 most = 1.1f * a->height;
#ifdef G8D_LEAST        /* (host/gen8_dynamax.inc knows each giant's body) */
    f32 box[6];
    if (colo_dynamax_box(a->model, box) && box[2] > .15f * a->height && box[2] < most) most = box[2];
#endif
    gptr nodes[MAX_POSE_JOINTS];
    static f32 ahead[MAX_POSE_JOINTS];
    const u32 flags = rd32(a->model);
    const gptr root = rd32(a->model + (flags & 0x80u ? 0x14 : 0xC));
    const int n = root ? max_pose_tree(root, nodes, 0, 0) : 0;
    int m = 0;
    for (int i = 0; i < n; i++) {
        const f32 x = rdf32(nodes[i] + 0x50) - a->feet[0], y = rdf32(nodes[i] + 0x60) - a->feet[1], z = rdf32(nodes[i] + 0x70) - a->feet[2];
        const f32 d = x * a->front[0] + z * a->front[2], e = fabsf(x * a->front[2] - z * a->front[0]);
        if (!isfinite(x + y + z) || y < .25f * a->height || y > .75f * a->height || e > .45f * a->height || fabsf(d) > 3.f * a->height) continue;
        ahead[m++] = d;
    }
    return m > 3 ? mvpose_clamp(mvpose_far_joint(ahead, m) + .06f * a->height, .15f * a->height, most) : fminf(.28f * a->height, most);
}
/* How far from its feet a body lies on the floor on the side that `to` (level, 1 long) points to: its farthest joint below a third of its height within a
 * strip half as wide as a quarter of it, with a little flesh. Is that nearly as far as anything of it reaches ahead, then all of it (Copperajah's trunk
 * ends in a wheel far beyond the last joint). */
static f32 mxp_lies(const MvActor *a, const f32 *to)
{
    f32 most = 0.f;
#ifdef G8D_LEAST
    f32 box[6];
    if (to[0] * a->front[0] + to[2] * a->front[2] > .9f && colo_dynamax_box(a->model, box)) most = box[2];
#endif
    gptr nodes[MAX_POSE_JOINTS];
    static f32 ahead[MAX_POSE_JOINTS];
    const u32 flags = rd32(a->model);
    const gptr root = rd32(a->model + (flags & 0x80u ? 0x14 : 0xC));
    const int n = root ? max_pose_tree(root, nodes, 0, 0) : 0;
    int m = 0;
    for (int i = 0; i < n; i++) {
        const f32 x = rdf32(nodes[i] + 0x50) - a->feet[0], y = rdf32(nodes[i] + 0x60) - a->feet[1], z = rdf32(nodes[i] + 0x70) - a->feet[2];
        const f32 d = x * to[0] + z * to[2], e = fabsf(x * to[2] - z * to[0]);
        if (!isfinite(x + y + z) || y > .33f * a->height || e > .23f * a->height || fabsf(d) > 3.f * a->height) continue;
        ahead[m++] = d;
    }
    const f32 far = m ? mvpose_far_joint(ahead, m) + .06f * a->height : 0.f;
    if (getenv("COLO_DYNAMAX_FX_POINT_LOG")) G8D_LOG("gen8: max point: a body %.1f high lies %.1f ahead of its feet by %d joints, reaches %.1f\n", (double)a->height, (double)far, m, (double)most);
    return most > 0.f && far > .6f * most ? most : fmaxf(far, 0.f);
}
/* and how far what is to be seen of it below its shoulders reaches there: the outermost points of its mesh (the lying Snorlax carries an island as wide as it
 * is high, far beyond its joints) */
static f32 mxp_broad(const DcBody *b, const f32 *to)
{
    f32 most = 0.f;
    for (int i = 0; i < DC_POINTS; i++) {
        const f32 x = b->p[i][0] - b->feet[0], y = b->p[i][1] - b->feet[1], z = b->p[i][2] - b->feet[2];
        if (y < .55f * b->hi[1] && fabsf(x * to[2] - z * to[0]) < .3f * b->hi[1]) most = fmaxf(most, x * to[0] + z * to[2]);
    }
    return most;
}
/* What the script brings out of the floor before a giant that is struck: G-Max Drum Solo alone, roots 510 to 750 cm before its middle, the first at
 * 1,410. Sword goes down to the floor for it: its eye is 9.5 m from them and sees 16 m of height there, so the tallest (21 m as it is played) goes
 * through its whole picture, and the giant, 17 m away and more, stands behind it. Ours shows all of the giant, 40 to 65 m of height, half from the side:
 * the same roots were a stump beside its tail, and with a Copperajah they came up inside the trunk that it has lying there.
 * So all of that is turned about the giant towards our eye, as it is before Sword's (up to 36 degrees past it, where a body reaches less far out), stands
 * before the body there, but no more than three fifths of the way to the eye, and is so large that the tallest takes three fifths of our picture's
 * height, at most a quarter above the giant's own.
 * `what` 0: how much larger (0: this is no such blow); 1, 2: the turn's sine and cosine; 3: how far before its middle the nearest stands, in the
 * script's centimetres (510 there); 4: how much of the first one's distance before the others counts, so that it stays in the picture. unit: such a
 * centimetre. COLO_DYNAMAX_BLOW_FRONT=0: all as in the script. */
f32 colo_dynamax_blow(u32 run, f32 unit, u32 what)
{
    static struct { u32 start; f32 is[5]; } blow[DX_RUNS];
    if (!mxp_ask(run) || dxr[run].mode != 3 || !(unit > 0.f) || what > 4) return 0.f;
    const DxhRun *x = &dxr[run];
    const MvActor *a = &mxp[run].a[1];
    if (blow[run].start != x->started_at + 1u) {
        const f32 tall = 2100.f * unit;
        f32 lens[3] = { x->eye[0] - a->feet[0], 0.f, x->eye[2] - a->feet[2] }, to[3], least = 1e9f, size = 1.f;
        const f32 far = sqrtf(lens[0] * lens[0] + lens[2] * lens[2]);
        memset(blow + run, 0, sizeof blow[run]);
        if (mxp[run].start != x->started_at + 1u || !(a->height > 0.f)) return 0.f;
        blow[run].start = x->started_at + 1u;
        if (!x->tgt || !g8d_active(x->tgt) || strcmp((const char*)dxh.keys + DXH_KEY * x->key, "gmax-drumsolo") || dmh_off("COLO_DYNAMAX_BLOW_FRONT")) return 0.f;
        const int seen = x->eye[3] > 1.f && far > .5f * a->height;
        const f32 most = seen ? mvpose_clamp(.6f * far / unit - 360.f, 510.f, 2200.f) : 2200.f;
        DcBody b;
        dc_body(a->model, DC_NOW, 0.f, &b);
        for (int k = 0; k < 3; k += 2) lens[k] = seen ? lens[k] / far : a->front[k];
        for (int i = seen ? -3 : 0; i <= (seen ? 3 : 0); i++) {      /* (12 degrees each) */
            const f32 sn = sinf(.20943951f * i), cs = cosf(.20943951f * i);
            to[0] = cs * lens[0] + sn * lens[2]; to[1] = 0.f; to[2] = cs * lens[2] - sn * lens[0];
            const f32 lies = fmaxf(mxp_lies(a, to), mxp_broad(&b, to)) / unit + 100.f, all = fmaxf(lies, 510.f) + 150.f * abs(i);
            if (all >= least) continue;
            least = all;
            blow[run].is[1] = to[0] * a->front[2] - to[2] * a->front[0];
            blow[run].is[2] = to[0] * a->front[0] + to[2] * a->front[2];
            blow[run].is[3] = mvpose_clamp(lies, 510.f, most);
        }
        if (seen) {
            const f32 d = far - (blow[run].is[3] + 360.f) * unit, up = x->eye[1] - a->feet[1];
            size = fminf(1.2f * tanf(.5f * .01745329252f * mvpose_clamp(x->eye[3], 20.f, 90.f)) * sqrtf(d * d + up * up) / tall, 1.25f * a->height / tall);
        }
        blow[run].is[0] = mvpose_clamp(size, .75f, 2.5f);
        blow[run].is[4] = seen ? mvpose_clamp((.7f * far / unit - blow[run].is[3]) / blow[run].is[0] - 240.f, 60.f, 660.f) / 660.f : 1.f;
        G8D_LOG("gen8: max point: the blow before a giant %.1f high: %.2f times as large, turned by sin %.2f cos %.2f (our eye %.2f), from %.0f cm on, the first %.2f as far\n", (double)a->height,
                (double)blow[run].is[0], (double)blow[run].is[1], (double)blow[run].is[2], (double)(lens[0] * a->front[2] - lens[2] * a->front[0]), (double)blow[run].is[3], (double)blow[run].is[4]);
    }
    return blow[run].is[what];
}
/* The rock of Max Rockfall and G-Max Volcalith (eg770): 27 m broad, 26 deep and 45 high. The script has it come out of the floor over its user, from 16 to
 * 2,661 cm ahead of the feet, whoever that is: Sword's eye is on the floor close before the rock, nothing but its front is to be seen, and from tick 78 on
 * the user is out of sight. We look from the side: a head and a chest were gone in the stone, a cut foreleg, a claw stood out of it. So all that comes
 * out of the floor there does so before the body's front end, by its own extent along the lane, and the shot (host/gmm_director.inc) shows
 * the two beside each other.
 * `what` 0: how much farther ahead that is, in the script's centimetres; 1: how far ahead of the feet the middle of the two is, 2: how high our picture
 * is that holds both, in the world's units. unit: such a centimetre. COLO_DYNAMAX_ROCK_AHEAD=0: over the user, as in the script. */
f32 colo_dynamax_rock(u32 run, f32 unit, u32 what)
{
    static struct { u32 start; f32 is[3]; } rock[DX_RUNS];
    if (!mxp_ask(run) || dxr[run].mode != 3 || !(unit > 0.f) || what > 2) return 0.f;
    const DxhRun *x = &dxr[run];
    const MvActor *a = &mxp[run].a[0];
    if (rock[run].start != x->started_at + 1u) {
        const char *key = (const char*)dxh.keys + DXH_KEY * x->key;
        if (mxp[run].start != x->started_at + 1u || !(a->height > 0.f) || !mxp[run].own[0]) return 0.f;
        memset(rock + run, 0, sizeof rock[run]);
        rock[run].start = x->started_at + 1u;
        if ((strncmp(key, "max-rock", 8) && strncmp(key, "gmax-volcalith", 14)) || dmh_off("COLO_DYNAMAX_ROCK_AHEAD")) return 0.f;
        f32 front = 0.f, back = 0.f, box[6];
        DcBody b;
        dc_body(a->model, DC_NOW, 0.f, &b);
        for (int i = 0; i < DC_POINTS; i++) {
            const f32 z = (b.p[i][0] - b.feet[0]) * a->front[0] + (b.p[i][2] - b.feet[2]) * a->front[2];
            front = fmaxf(front, z); back = fmaxf(back, -z);
        }
        const f32 seen = front;
#ifdef G8D_LEAST        /* (its row: the whole body in its idle motion, the way it looks) */
        const f32 way = sinf(b.face) * a->front[0] + cosf(b.face) * a->front[2];
        if (way > .5f && colo_dynamax_box(a->model, box)) { front = fmaxf(front, way * box[2]); back = fmaxf(back, way * box[3]); }
#endif
        const f32 from = front + .08f * a->height + 60.f * unit, deep = fminf(2645.f * unit, 1.15f * a->height), high = fminf(4520.f * unit, 1.75f * a->height);
        rock[run].is[0] = fmaxf(0.f, from / unit - 16.f);
        rock[run].is[1] = .5f * (from + deep - back);
        rock[run].is[2] = fmaxf((back + from + deep) / (.93f * dc_aspect()), high);
        G8D_LOG("gen8: max point: the rock before a giant %.1f high, %.1f to its front (%.1f as it stands), %.1f to its back: %.0f cm farther ahead, the shot %.1f before its feet, %.1f high\n",
                (double)a->height, (double)front, (double)seen, (double)back, (double)rock[run].is[0], (double)rock[run].is[1], (double)rock[run].is[2]);
    }
    return rock[run].is[what];
}
/* ---- an ordinary move against a giant, while its own picture shows the user alone ---- */
/* Sword's giants stand 1,880 cm from the user, behind the lens of such a picture, and the middle of its field is 220 before the user whoever stands opposite: what a
 * script has in the field then (Dragon Ascent's comet and star, 1,780 cm behind the user and 1,000 up) is seen just as without a giant. Our field is as long as
 * ever, so its centimetres were a quarter as large before a giant, and comet and star hung in the lower corner of an empty sky. What lives wholly in such a
 * picture is put there as in a battle without one. (By the camera's own table that is Dragon Ascent alone.) COLO_DYNAMAX_FX_ALONE=0: as before */
u32 colo_dynamax_field_alone(u32 run, s32 from, s32 till)
{
    extern int colo_move_lens(u32 who, s32 f, f32* script, f32* ours);       /* (host/move_camera_play.inc) */
    f32 script[3];
    if (!mvp.alive || !mvp.giant || mvp.self || mvp.friends || mv.r < 0 || (u32)mv.r != run || dxr[run].mode != 4 || from < 0 || dmh_off("COLO_DYNAMAX_FX_ALONE")) return 0;
    for (s32 f = from; f == from || f < till - 2; f += 4) if (colo_move_lens(0, f, script, 0) != 1) return 0;
    return 1;
}
/* ... and where the script takes the stage away in it (c191), the user is in a sky or a dark of its own. Our giant is 170 units from it, not a hall's length:
 * a piece of its head hung in the corner of the picture from its first tick on, also among the stars. So a giant opposite is not there while such a view lasts, nor are
 * its clouds, its storm and its light; the next view has them again. Two against two: not yet. */
static int mxp_giant_gone(int f)
{
    extern u32 colo_dmxfx_stage_away(u32 run, s32 f);                        /* (port_src/xd/backdrop.inc) */
    extern int colo_move_lens_left(u32 who, s32 f);                          /* (host/move_camera_play.inc) */
    static struct { u32 of; int from, till, gone; } view;                    /* what was found for the view of these ticks */
    if (!mvp.alive || !mvp.giant || !mvp.hide || mvd.on || mv.source != 1 || mv.r < 0 || f < 0 || f >= (int)mv.frames || !colo_dynamax_field_alone((u32)mv.r, f, f) || colo_move_lens_left(0, f)) return 0;
    if (view.of != (u32)mv.started + 1u || f < view.from || f >= view.till) {
        int g = f, gone = 0;
        for (; g < (int)mv.frames && (g == f || colo_dynamax_field_alone((u32)mv.r, g, g)); g++) gone |= colo_dmxfx_stage_away((u32)mv.r, g) != 0;
        view.of = (u32)mv.started + 1u; view.from = f; view.till = g; view.gone = gone;
    }
    return view.gone;
}
/* (host/moves_fx.inc, once a tick while the move's own camera is on; told a tick before, as whoever comes and goes: mvpose_step) 1: it is aside now */
static int mxp_giant_aside(int f)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    const gptr seq = mvp.a[1].seq;
    if (mxp_giant_gone(f + 1)) {
        int new_ = seq != 0 && rd8(seq + 6);     /* (the script itself may have it away already) */
        for (int k = 0; k < 12; k++) if (seq && dxh_hidden[k] == seq) new_ = 0;
        dxh_others(mvp.a[0].seq, 0, 0);
        if (mvfx_log() && new_) colo_log("moves pose: move-%u the giant opposite is not there from %d on: the user alone is in the picture, in a sky or a dark of its own\n", mv.nat, f + 1);
        return 1;
    }
    for (int k = 1; k < 12; k++) {
        if (!(k % 3) || !seq || dxh_hidden[k] != seq) continue;
        int on = 1;                  /* (unless the script itself has it away by now) */
        for (u32 i = 0; i < mvt.hides; i++) { const u8* h = mvt.hide + 8 * i; if (dxh_be16(h) == mv.nat && h[4] == 1 && (s16)dxh_be16(h + 2) <= f + 1) on = h[5]; }
        dxh_hidden[k] = 0;
        if (on) Sequence_SetVisibility(seq, 1); else mv.hidden[1] = seq;
        if (mvfx_log()) colo_log("moves pose: move-%u the giant opposite is back at %d\n", mv.nat, f + 1);
    }
    return 0;
}

/* Three moves have a sky of their own that closes round the middle of the field: Psystrike a ball of 11 m to every side, Glaciate a dome of 16, Magma Storm a black bowl of
 * 10. In Sword the lens is always inside, and of a giant, 16.6 m from that middle, such a picture has no more than the front. Ours has all of it, from as far away as
 * that takes, and our centimetres of the field are a quarter as long before a giant as before anybody else (1,880 of them from one to the other, not 440): the sky was
 * a ball in the picture with an edge all round, and the giant's rear half was behind its wall. So before a giant the whole set (the sky with its floor, its hills
 * and its wind) is as much larger, about that middle, as it takes for every giant on the field and for our lens, wherever that is while the set is there, to be
 * inside; never larger than it is before anybody else. Its size is found once, as the set begins, and grows later only if our lens stands outside after all.
 * wide: from the shell's own middle to the shell, rise: how high that middle is over the set's place (the world's units). COLO_DYNAMAX_FX_DOME=0: as large as the script says. */
static int mvtime_lens(int f, f32 eye[3]);                                 /* (host/move_timing.inc) */
static f32 mxp_inside(const f32* p, const f32* mid, f32 wide, f32 rise)    /* so many times as large p is just inside */
{
    const f32 d[3] = { p[0] - mid[0], p[1] - mid[1], p[2] - mid[2] }, a = d[1] * rise, q = wide * wide - rise * rise;
    return (sqrtf(a * a + q * (d[0] * d[0] + d[1] * d[1] + d[2] * d[2])) - a) / q;
}
f32 colo_dynamax_dome(u32 run, f32 x, f32 y, f32 z, f32 wide, f32 rise, s32 from, s32 till)
{
    static struct { u32 of; s32 from; f32 k; } kept[4];
    if (!mvp.alive || !mvp.giant || mv.r < 0 || (u32)mv.r != run || dxr[run].mode != 4 || !(wide > 1.f) || !(fabsf(rise) < .8f * wide) || dmh_off("COLO_DYNAMAX_FX_DOME")) return 1.f;
    const int slot = from & 3;
    const f32 mid[3] = { x, y, z }, most = MV_GIANT_LANE / 440.f;
    f32 eye[3];
    if (kept[slot].of != (u32)mv.started + 1u || kept[slot].from != from) {
        DcBody b[DC_BODIES];
        f32 body = 0.f, lens = 0.f;
        const int n = dc_bodies(b);
        for (int i = 0; i < n; i++) for (int j = 0; j < DC_POINTS && b[i].giant; j++) body = fmaxf(body, mxp_inside(b[i].p[j], mid, wide, rise));
        for (s32 f = from; f < till; f++) if (mvtime_lens(f, eye)) lens = fmaxf(lens, mxp_inside(eye, mid, wide, rise));
        kept[slot].of = (u32)mv.started + 1u; kept[slot].from = from;
        kept[slot].k = mvpose_clamp(1.08f * fmaxf(body, lens), 1.f, most);
        if (mvfx_log()) colo_log("moves place: move-%u's own sky from %d to %d, %.1f to every side of (%.1f %.1f %.1f): %.2f times as large (the giants %.2f, the lens %.2f)\n", mv.nat, from, till,
                                 (double)wide, (double)x, (double)y, (double)z, (double)kept[slot].k, (double)body, (double)lens);
    }
    if (dxh_rw((int)run, DX_W_CAM_ON) == 1) {
        for (int k = 0; k < 3; k++) eye[k] = dxh_rf((int)run, DX_W_CAM_EYE + k);
        const f32 now = fminf(1.04f * mxp_inside(eye, mid, wide, rise), most);
        if (now > kept[slot].k) {
            if (mvfx_log()) colo_log("moves place: move-%u's own sky: %.2f times as large from %d on, the lens stands outside\n", mv.nat, (double)now, (int)dxh_rw((int)run, DX_W_FRAME));
            kept[slot].k = now;
        }
    }
    return kept[slot].k;
}

/* The giant that goes back is a light of a hundredth of its size from 105 to 141, and goes home meanwhile, the camera with it (gen8_dmxcam.inc,
 * dc_go_home). What the script hangs on it then, the ball of light, goes with it: it stayed where XD had put the body down on that tick, in a double
 * battle a place between the two, and left the picture. 1: a set begun on that tick goes along (port_src/xd/dmxfx.c moves what lives of it).
 * COLO_DYNAMAX_LIGHT_HOME=0: as it was. */
u32 colo_dynamax_goes_home(u32 run, s32 from)
{
    return mxp_ask(run) && dxr[run].mode == 2 && !dxr[run].down && from >= G8C_RHIDE_F && from < G8C_RSHOW_F && !dmh_off("COLO_DYNAMAX_LIGHT_HOME");
}
static int mxp_point(u32 run, int w, u32 point, f32 *out);
/* each step of a Max Move or a return, before its particles' step: where the two stand and how large they are, and their points now */
static void mxp_update(int r, const f32 *feet, f32 height, const f32 *ez, const f32 *tfeet, f32 theight)
{
    DxhRun *x = &dxr[r];
    if (!mxp_ask((u32)r)) return;
    const int fresh = mxp[r].start != x->started_at + 1u;
    if (fresh) { memset(mxp + r, 0, sizeof mxp[r]); mxp[r].start = x->started_at + 1u; mxp[r].last = -1; }
    for (int w = 0; w < 2; w++) {
        MvActor *a = &mxp[r].a[w];
        const gptr out = w ? x->tgt : x->out, seq = out ? fightOutPokemon_GetSequencePtr(out) : 0, model = dxh_model_of_seq(seq);
        const gptr was = a->model;
        if (w && !tfeet) { mxp[r].own[1] = 0; continue; }
        a->actor = out; a->seq = seq; a->model = model;
        memcpy(a->feet, w ? tfeet : feet, sizeof a->feet);
        a->height = w ? theight : height;
        for (int k = 0; k < 3; k++) {
            a->front[k] = w ? -ez[k] : ez[k];
            a->delta[k] = w ? 0.f : -max_pose[r].moved[k];      /* (max_pose_center draws the user back towards its place) */
        }
        mxp[r].own[w] = model != 0;
        if (model && (model != was || mxp[r].front[w] <= 0.f)) mxp[r].front[w] = mxp_front(a) / fmaxf(a->height, .1f);
    }
    const s32 now = (s32)dxh_rw(r, DX_W_FRAME);         /* (the tick that is stepped next) */
    if (now < 0 || now >= MXP_TICKS || now <= mxp[r].last) return;
    if (mxp[r].last < 0) { mxp[r].first = now; mxp[r].last = now - 1; }
    for (int w = 0; w < 2; w++) for (int p = 0; p < MXP_POINTS && mxp[r].a[w].height > 0.f; p++) {
        f32 at[3];
        mxp_point((u32)r, w, (u32)p, at);
        for (s32 t = mxp[r].last + 1; t <= now; t++) memcpy(mxp[r].was[w][t][p], at, sizeof at);
    }
    mxp[r].last = now;
}
/* the place of a point now; the numbers of the scripts are the ordinary moves' (mvpt_points) */
static int mxp_point(u32 run, int w, u32 point, f32 *out)
{
    const MvActor *a = &mxp[run].a[w];
    const int slot = MXP_SLOT + 2 * (int)run + w, hit = point == 5 || point == 30 || point == 31 || point == 33;
    f32 p[3], q[3];
    int found = 0;
    if (hit) point = 5;
    memcpy(out, a->feet, 12);
    if (!mxp[run].own[w]) {
        if (point && point < 16) out[1] += mvpt_points[point].share * a->height;
        return 1;
    }
    mvpt_find(slot, a);
    if (point == 0 || point >= 16) {                            /* the ground: at its place, or under the body's front (16) */
        if (point == 16) { mxp_point(run, w, 5, p); out[0] = p[0]; out[2] = p[2]; }
        return 1;
    }
    if (point == 7 && mvpt_key(slot, a, MPK_EYE_L, p) && mvpt_key(slot, a, MPK_EYE_R, q)) {
        for (int k = 0; k < 3; k++) out[k] = .5f * (p[k] + q[k]);
        found = 1;
    }
    for (int i = 0; i < 4 && !found && mvpt_points[point].key[i] != MPK_NONE; i++) found = mvpt_key(slot, a, mvpt_points[point].key[i], out);
    if (!found) {
        for (int k = 0; k < 3; k++) out[k] = a->feet[k] + a->delta[k];
        out[1] += mvpt_points[point].share * a->height;
    }
    if (hit) {                                                  /* at least the body's front */
        f32 z = 0.f;
        for (int k = 0; k < 3; k += 2) z += (out[k] - a->feet[k] - a->delta[k]) * a->front[k];
        const f32 more = mxp[run].front[w] * a->height - z;
        if (more > 0.f) for (int k = 0; k < 3; k += 2) out[k] += more * a->front[k];
    }
    return 1;
}
static u32 mxp_set_find(u32 run, u32 who, u32 point, s32 from, s32 to, s32 f, const f32 *at, f32 unit)
{
    f32 off[3] = { at[0], at[1], at[2] };
    const DxhRun *x = &dxr[run];
    const int w = who && x->mode == 3 && x->tgt ? 1 : 0;       /* (a move on oneself: both are the user) */
    const MvActor *a = &mxp[run].a[w];
    const int along = to < from;
    const u32 p = point == 30 || point == 31 || point == 33 ? 5 : point >= MXP_POINTS ? 0 : point;
    f32 base[3];
    if (who > 1 || mxp[run].start != x->started_at + 1u || !(a->height > 0.f)) return 0;
    if (from < mxp[run].first) from = mxp[run].first;
    if (!along && from <= mxp[run].last) memcpy(base, mxp[run].was[w][from][p], 12);
    else mxp_point(run, w, p, base);
    if (colo_dynamax_goes_home(run, from)) { memcpy(base, a->feet, 12); base[1] += mvpt_points[p < 16 ? p : 0].share * fminf(a->height, .02f * x->h_full); }
    static int logs = -1;
    if (logs < 0) logs = getenv("COLO_DYNAMAX_FX_POINT_LOG") ? 1 : 0;
    if (logs) {
        static u32 told[256]; static u32 tells;
        const u32 id = (x->started_at << 16) ^ ((u32)from << 7) ^ (u32)w << 6 ^ point ^ (u32)(off[1] * 8.f) << 20 ^ (u32)(off[2] * 8.f) << 12;
        int had = along && f % 30;
        for (int i = 0; i < 256 && !had; i++) had = told[i] == id;
        if (!had) {
            f32 d[3]; for (int k = 0; k < 3; k++) d[k] = base[k] - a->feet[k];
            told[tells++ & 255u] = id;
            G8D_LOG("gen8: max point: %s at %d: %s's point %u%s of tick %d: %.2f up, %.2f ahead, %.2f aside of its %.1f; off %.0f %.0f %.0f by %.4f\n", (const char*)dxh.keys + DXH_KEY * x->key,
                    f, w ? "target" : "user", point, along ? " (along)" : "", from, (double)(d[1] / a->height), (double)((d[0] * a->front[0] + d[2] * a->front[2]) / a->height),
                    (double)((d[0] * a->front[2] - d[2] * a->front[0]) / a->height), (double)a->height, (double)off[0], (double)off[1], (double)off[2], (double)unit);
        }
    }
    /* its own axes: z the way it looks, y up, x = y cross z */
    mvset_got[0] = base[0] + unit * (off[2] * a->front[0] + off[0] * a->front[2]);
    mvset_got[1] = base[1] + unit * off[1];
    mvset_got[2] = base[2] + unit * (off[2] * a->front[2] - off[0] * a->front[0]);
    mvset_got[3] = unit;
    mvset_got[4] = 1.f;
    return 1;
}

/* ---- XD's own effects at a giant (patches/series-xd/922-xd-dynamax-effects.patch) ----
 * XD draws what a move or a status does at a Pokemon by the class of its size: 1 at a body of 13 to 22 units, 3.25 at
 * Wailord's 74. A giant counts as a body of its height; on its way to it and back, by as much. */
f32 colo_dynamax_effect_scale(gptr model, f32 own)
{
    const f32 w = model ? colo_dynamax_giant_weight(model) : 0.f;
    if (!(w > 0.f) || dmh_off("COLO_DYNAMAX_FX_SIZES")) return own;
    f32 h = g8d_target_height();
#ifdef G8D_LEAST
    f32 box[6];
    if (colo_dynamax_box_full(model, box) && box[1] - box[0] > 10.f) h = box[1] - box[0];
#endif
    const f32 giant = h / dxh_env("COLO_DYNAMAX_XD_BODY", 17.f);
    return giant > own ? own + (giant - own) * w : own;
}

/* ---- a body's colour past twice its own ----
 * On a return Sword multiplies the picture of the Pokemon by (8, 10, 30), at the end of a faint by (50, 50, 50), in linear
 * light: 2.6 to 5.9 times as shown, a blaze. The model's own modulation (dmh_tint) ends at twice; the rest is the scale of
 * the materials' last TEV stage, for this one drawing (as mvtone_begin does it for the ordinary moves). */
static int mxp_tone_begin(gptr root, u32 mode)
{
    if (!root || MVTONE_SHADOW(mode)) return 0;
    for (int r = 0; r < DX_RUNS; r++) for (int w = 0; w < 2; w++) {
        const gptr model = dmh_col[r].on[w] && dxr[r].on && dmh_col[r].past[w] ? dmh_col[r].model[w] : 0;
        if (!model || rd32(model + (rd32(model) & 0x80u ? 0x14 : 0xC)) != root) continue;
        const gptr mats = rd32(model + 0x5e0);
        const int n = (int)rd32(model + 0x5e4);
        if (!mvtone_ram(mats) || n < 1 || n > MVTONE_MATS || mvtone_deep > 2) return 0;
        /* (a body whose colours its move's own rows set, mvpose_disp: never both) */
        if (mvp.a[w].model == model && mvpose_matches(mvp.a + w)) {
            MvTone own;
            if (mvtone_now(w, mvp.last, &own)) return 0;
        }
        mvtone_deep++;
        for (int i = 0; i < n; i++) {
            const gptr at = mats + 0x34u * (u32)i + 0xcu, sc = mvtone_scale(rd32(mats + 0x34u * (u32)i + 8));
            const u32 was = rd32(at), s0 = sc ? rd32(sc) : 2u;
            f32 x[3], top = 0.f;
            u32 s = s0, now = 0;
            for (int k = 0; k < 3; k++) { x[k] = (f32)dmh_col[r].saved[w][k] * dmh_col[r].times[w][k]; top = fmaxf(top, x[k]); }
            while (s < 2u && top > 255.5f) { s++; top *= .5f; for (int k = 0; k < 3; k++) x[k] *= .5f; }
            for (int k = 0; k < 3; k++) now = now << 8 | (u32)mvpose_clamp(x[k] + .5f, 0.f, 255.f);
            mvtone_kept.was[i] = was; mvtone_kept.before[i] = 0; mvtone_kept.at[i] = s != s0 ? sc : 0; mvtone_kept.scale[i] = s0;
            wr32(at, now << 8 | (was & 255u));
            if (s != s0) wr32(sc, s);
        }
        mvtone_kept.mats = mats; mvtone_kept.n = n; mvtone_kept.fog = 0;
        return 1;
    }
    return 0;
}
