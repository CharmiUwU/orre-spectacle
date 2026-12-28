/* The battle's own cameras hold the Pokemon they show (included by modelhull.inc, whose hulls it uses).
 *
 * XD films a send-out, a hit, a faint and its idle shots from distances and with lenses made for the size class and the
 * bounds of its own model of a species. The later games' models stand two and three times as high: the head was out of
 * the picture, or the eye inside the body. As long as whoever a shot shows stands in the picture with a little air
 * round it, the shot stays the game's to the last digit. When a head or a body leaves it, the eye goes back along its
 * line, at most to the arena's wall, the lens opens for what is missing, and the aim follows by no more than it must.
 * XD's lens has a Pokemon fill between 28 and 83% of the picture (wazaSequenceCamera.cpp, FovRange), but it does not go
 * under 15 degrees, so one of a few centimetres is a speck: there the eye comes as near as the lens cannot. Not where a
 * move's effect plays round it (kinds 1 to 3): those have one size, and from there one would fill the picture.
 *
 * Told by battleCamera.cpp whom a shot shows, asked by camera.cpp after each of the game's camera updates
 * (patches/series-xd/922-xd-battle-shots.patch). COLO_BATTLE_HOLD=0 switches it off; a share between 0 and 1 is for
 * tests: every shot as if the game had stood at that share of its distance. */
extern f32 colo_arena_reach(const f32* at, const f32* d, f32 floor, f32 want);   /* host/xd_zcam.inc */
extern f32 colo_dynamax_giant_height(void);   /* host/gen8_dynamax.inc */
extern f32 colo_dynamax_camera_scale(gptr model);
static struct {
    gptr who[4];
    int n, over;          /* over: its effect has ended; the camera rests where it is until the next cut */
    f32 scale;            /* an authored shot: how large it is played; 0: one that XD makes for whom it shows */
    u32 res, at;          /* (its number, or 1 with the effect of a move; the last retrace) */
    f32 lift;             /* the view goes up by this angle, over the edge of the floor before it (battlerims.inc) */
    int left;             /* its Pokemon has been freed (shot_drop): the view stays as it was until the next cut */
    f32 raw[7];           /* the game's eye, aim and lens at the last frame */
    f32 back, open, x, y; /* what is done to them: distance and lens (logarithms), the aim (in half pictures) */
    f32 near;             /* the share of the game's distance it is seen from, for the whole shot */
    int frames, flows;    /* flows: a recorded camera that turns on all the while (colo_weather_shot): the hold keeps up with it */
    f32 whole[2], close[2], most[2];   /* (log: the picture they need over the one they get; a middling one's) */
    f32 size[4];          /* how large the root joint of each was when he was first seen in it; 0: not yet (shot_gone) */
    f32 put[7];           /* what was done to the game's view last: eye, aim, and the lens as a factor */
    u32 past;             /* (bits) those of `who` that stand before the lens: the shot looks past them */
    f32 aside[4];         /* and how near the head of each comes to the middle of the picture in it (half pictures) */
    f32 shown[7];         /* the last view: eye, aim, the lens' tangent */
    f32 round[4];         /* one alone (one_eye): the side the game's view begins at and how far it turns, and ours (radians from its front) */
    int turned;           /* (1: they differ) */
    f32 large, tall, waist, far;   /* how much of a large and of a tall one he is (0 to 1), the height of his middle, and how far off he is seen for that */
    int faints, again;    /* (it is the view of a faint; it is back after a move's script, which began while it was on) */
    int won;              /* (the last view of a battle: who[1] is the winner, behind who[0], a Pokemon of theirs: colo_battle_shot_won) */
    f32 tight, mid[2];    /* and the share of the game's lens it has then, and how far from the game's aim the middle of the two is */
    f32 step;             /* with a little one the eye steps up to it, to this share of its distance; 0: not */
    f32 pace[4];          /* how fast back, open, x and y change (a tick), in the views that XD makes for whom they show */
    int roams;            /* (a view of one alone while the players choose: it goes round it) */
    u32 begun;            /* (when that began) */
    f32 arc[4];           /* a recorded turn (shot_arc): the angle it began at (0: not looked at yet), the share of it that is turned, the side it goes to in x and z */
    int across;           /* (and 1: it is seen from the other long side of the field) */
} bshot;

static int shot_logs(void) { static int on = -1; if (on < 0) on = getenv("COLO_SCRIPT_CAM_LOG") != NULL; return on; }
static void shot_end(void)
{
    if (bshot.n && bshot.frames && shot_logs())
        colo_log("battle shot: %u at %.2f, %d shown, %d frames to %u: needs %.2f to %.2f of its distance, a middling one fills %.2f to %.2f; "
                 "moved back to %.2f, lens to %.2f, came near to %.2f\n", bshot.res, (double)bshot.scale, bshot.n, bshot.frames, bshot.at, (double)bshot.whole[0],
                 (double)bshot.whole[1], (double)bshot.close[0], (double)bshot.close[1], (double)expf(bshot.most[0]), (double)expf(bshot.most[1]), (double)bshot.near);
}
static int shot_scripted;
static void shot_note(const char* what, gptr model, f32 scale)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_BATTLE_SHOT_LOG") != NULL;
    if (on) colo_log("battle shot at %u: %s %08x (%.2f; %d shown, over %d, %d frames)\n", colo_retrace_count(), what, model, (double)scale, bshot.n, bshot.over, bshot.frames);
}
extern void colo_moves_fell_shot(void);       /* host/move_fell.inc */
static void view_two(void), track_none(void);
/* a shot begins that shows this Pokemon (with: and this one); 0: its effect has ended, below 0: one of no one begins */
void colo_battle_shot(gptr model, f32 scale, u32 res)
{
    shot_note(model ? "begins" : "ends", model, scale);
    if (!model) {
        extern void colo_face_shot(void);             /* host/face_turn.inc: whom an attack had turned stands straight again at this cut */
        bshot.over = 1;
        if (scale < 0.0f) { shot_end(); bshot.n = bshot.left = 0; track_none(); }
        else colo_face_shot();
        return;
    }
    colo_moves_fell_shot();
    shot_end();
    track_none();
    memset(&bshot, 0, sizeof bshot);
    bshot.who[0] = model; bshot.n = 1; bshot.scale = scale; bshot.res = res; bshot.aside[0] = 9.0f;
    view_two();
}
void colo_battle_shot_roams(void) { bshot.roams = 1; }
void colo_battle_shot_with(gptr model)
{
    if (bshot.over || !bshot.n) colo_battle_shot(model, 0.0f, 0);
    else if (bshot.n < 4) { bshot.size[bshot.n] = 0.0f; bshot.aside[bshot.n] = 9.0f; bshot.who[bshot.n++] = model; }
}
/* The weather at a turn's end (XD's sequences 0x7D to 0x80, "Rain continues to fall.") and what ends there for a side or the field (0x9D: "The rain stopped.",
 * "BLUE's POKeMON's REFLECT wore off!", the tailwind) are about everybody who is out: their recorded camera, which goes past the two sides from within the
 * field, holds them all, as the wide idle views do (patches/series-xd/953). COLO_TURN_VIEWS=0: as before */
static int weather_ends;
int colo_weather_view(gptr waza)
{
    static int on = -1;
    const u32 id = rd16(waza + 0xC);
    weather_ends = id == 0x9D;
    if (on < 0) { const char* e = getenv("COLO_TURN_VIEWS"); on = !e || strcmp(e, "0"); }
    return on && rd8(waza + 0xE) == 4 && ((id >= 0x7D && id <= 0x80) || id == 0x9D);
}
void colo_weather_shot(void) { bshot.flows = 1 + weather_ends; }
/* a script's own camera is on (the Mega Evolution effect, a Z-Move): the shot before it is over */
void colo_battle_scripted(void)
{
    if (!shot_scripted) { shot_note("script", 0, 0.0f); bshot.over = 1; }
    shot_scripted = 1;
}
static void shot_drop(gptr model)   /* (it is freed) */
{
    const int had = bshot.n;
    for (int i = 0; i < bshot.n; i++) if (bshot.who[i] == model) { bshot.size[i] = bshot.size[--bshot.n]; bshot.who[i--] = bshot.who[bshot.n]; }
    if (had && !bshot.n) bshot.left = bshot.frames > 0;
}
/* one so large that a shot from low behind it shows nothing but its back */
int colo_battle_giant(gptr model)
{
    f32 lo[3], hi[3];
    if (!colo_model_box(model, lo, hi)) return 0;
    return hi[1] - lo[1] > 42.0f || hi[0] - lo[0] > 58.0f || hi[2] - lo[2] > 58.0f;
}
/* The lens (the tangent of its half angle) to the sides, up and down, without the air round them: 6% of the picture's
 * height over a head, 4% under the feet and 5% beside a body; half of that round a whole field. */
static void shot_lens(f32 lens, int n, f32* t)
{
    const f32 air = n > 1 && !bshot.flows ? 0.5f : 1.0f;
    t[0] = 1.18f * lens * (1.0f - 0.10f * air);
    t[1] = lens * (1.0f - 0.12f * air);
    t[2] = lens * (1.0f - 0.08f * air);
}
/* Whom a view holds. Of one it looks past (`past`) only the head counts, that the upper border does not cut it, as far as it is in the picture
 * at all; and heads that are over the HP bars' places (battleview.inc) stay below them. Those points are in `top`: where, how much of a bar is
 * over it, and how far it is out of the picture. */
typedef struct { f32 at[3], bar, out; } ShotTop;
enum { SHOT_TOPS = 6000 };
#define SHOT_WON 0.95f     /* (how much of what sticks out of the two counts in the last view of a battle: ears, a tail, wings) */
typedef struct { Hull* h[4]; int n, whole, step, tops; u32 past; f32 limbs; const ShotTop* top; } ShotWho;
static f32 view_low(void);
static f32 view_bars(f32 x);
static int track_eye(f32* raw);
/* the highest such a point may be, as t[1] is for all others */
static f32 shot_top(const ShotTop* p, f32 lens, const f32* t) { return t[1] + p->bar * (view_low() * lens - t[1]) + 6.0f * lens * p->out; }
/* how far the aim has to go up for them from `back` */
static f32 shot_lift(const ShotWho* w, const f32* at, const f32* d, const f32* u, f32 lens, f32 back)
{
    f32 t[3], y = -1e9f;
    shot_lens(lens, w->whole, t);
    for (int i = 0; i < w->tops; i++) {
        const ShotTop* p = &w->top[i];
        const f32 q[3] = { p->at[0] - at[0], p->at[1] - at[1], p->at[2] - at[2] };
        y = fmaxf(y, q[0] * u[0] + q[1] * u[1] + q[2] * u[2] - (back - q[0] * d[0] - q[1] * d[1] - q[2] * d[2]) * shot_top(p, lens, t));
    }
    return y;
}
/* How far back an eye must stand for the lens to hold them all. side: how far they reach out of the line of sight,
 * right, left, up and down, as the lens sees it from there. */
static f32 shot_need(const ShotWho* w, const f32* at, const f32* d, const f32* r, const f32* u, f32 lens, f32* side)
{
    f32 front = -1e9f, t[3];
    shot_lens(lens, w->whole, t);
    for (int k = 0; k < 4; k++) side[k] = -1e9f;
    for (int m = 0; m < w->n; m++) {
        const Hull* h = w->h[m];
        f32 all[4] = { -1e9f, -1e9f, -1e9f, -1e9f }, core[4] = { -1e9f, -1e9f, -1e9f, -1e9f };
        if (w->past & 1u << m) continue;
        for (u32 i = 0; i < h->n; i += (u32)w->step) {
            f32 x = 0.0f, y = 0.0f, z = 0.0f;
            for (int k = 0; k < 3; k++) { const f32 q = h->world[i][k] - at[k]; x += q * r[k]; y += q * u[k]; z += q * d[k]; }
            const f32 s[4] = { z * t[0] + x, z * t[0] - x, z * t[1] + y, z * t[2] - y };
            f32* to = h->limb[i] ? all : core;
            for (int k = 0; k < 4; k++) if (s[k] > to[k]) to[k] = s[k];
            if (z > front) front = z;
        }
        for (int k = 0; k < 4; k++) {
            const f32 s = core[k] < -1e8f ? all[k] : all[k] > core[k] ? core[k] + w->limbs * (all[k] - core[k]) : core[k];
            if (s > side[k]) side[k] = s;
        }
    }
    f32 need = fmaxf(front + 1.5f, fmaxf((side[0] + side[1]) / (2.0f * t[0]), (side[2] + side[3]) / (t[1] + t[2])));
    for (int i = 0; i < w->tops && side[3] > -1e8f; i++) {
        const ShotTop* p = &w->top[i];
        const f32 q[3] = { p->at[0] - at[0], p->at[1] - at[1], p->at[2] - at[2] }, top = shot_top(p, lens, t);
        need = fmaxf(need, ((q[0] * d[0] + q[1] * d[1] + q[2] * d[2]) * top + q[0] * u[0] + q[1] * u[1] + q[2] * u[2] + side[3]) / (top + t[2]));
    }
    return need;
}
static void shot_axes(const f32* d, f32* r, f32* u)
{
    const f32 flat = sqrtf(d[0] * d[0] + d[2] * d[2]);
    r[0] = flat > 1e-3f ? d[2] / flat : 1.0f; r[1] = 0.0f; r[2] = flat > 1e-3f ? -d[0] / flat : 0.0f;
    u[0] = d[1] * r[2] - d[2] * r[1]; u[1] = d[2] * r[0] - d[0] * r[2]; u[2] = d[0] * r[1] - d[1] * r[0];
}
static int rim_eye(f32* raw, const f32* own, int cut);   /* (battlerims.inc) */
static f32 rim_roof(void);
static int rim_post(const f32* eye, const f32* at);
/* how low its eye may come on its way back; not at all where it went up over the edge of the floor */
static f32 shot_low(const f32* raw, f32 floor) { return bshot.lift > 0.0f ? raw[1] : fminf(raw[1], floor + 2.0f); }
/* The view that holds them, from the game's eye and aim: how far back along d (unit, from the aim to the eye), how wide, and between
 * which two places the aim may lie to the right (x) and up (y) of the game's */
typedef struct { f32 d[3], back, wide, x[2], y[2], first; } ShotFit;
/* The last view of a battle looks from where the one who has lost stands: a long winner took the eye back as far as to them, and the lens went through their head. It stays twelve units before
 * them, farther back only as far as it passes beside them, and opens for the rest. COLO_TRAINER_BEHIND=0: as before */
static f32 shot_before_him(const f32* at, const f32* d, f32 most)
{
    extern int colo_trainer_behind(void);
    const f32 flat = hypotf(d[0], d[2]);
    for (u32 k = 0; k < 4 && bshot.won && flat > 0.1f && colo_trainer_behind(); k++) {
        const gptr seq = rd32(0x80478170u + 16 * k), model = seq && rd32(seq + 8) == 1 && rd8(seq + 6) ? rd32(seq + 0x94) : 0;
        if (!model || model == bshot.who[1]) continue;
        const f32 x = rdf32(model + 0x18) - at[0], z = rdf32(model + 0x20) - at[2], far = (x * d[0] + z * d[2]) / flat, by = fabsf(x * d[2] - z * d[0]) / flat;
        if (far > 0.0f) most = fminf(most, (far - 12.0f + 2.0f * fmaxf(0.0f, by - 12.0f)) / flat);
    }
    return most;
}
static void shot_fit(const ShotWho* w, const f32* raw, const f32* d, f32 dist, f32 lens, f32 floor, ShotFit* o)
{
    f32 side[4], r[3], u[3];
    memcpy(o->d, d, sizeof o->d);
    memset(o->x, 0, sizeof o->x); memset(o->y, 0, sizeof o->y);
    for (int pass = 0; pass < 3; pass++) {
        shot_axes(o->d, r, u);
        f32 need = shot_need(w, raw + 3, o->d, r, u, lens, side);
        if (!pass) o->first = need / dist;
        o->back = dist; o->wide = lens;
        if (need > dist) {
            const f32 most = fmaxf(dist, shot_before_him(raw + 3, o->d, colo_arena_reach(raw + 3, o->d, floor, fminf(need, 5.0f * dist))));
            if (need > most && lens < 0.7f) {   /* (no further back: the lens) */
                f32 lo = lens, hi = 0.7f;
                for (int i = 0; i < 8; i++) {
                    o->wide = 0.5f * (lo + hi);
                    if (shot_need(w, raw + 3, o->d, r, u, o->wide, side) > most) lo = o->wide; else hi = o->wide;
                }
                o->wide = hi;
                need = shot_need(w, raw + 3, o->d, r, u, o->wide, side);
            }
            o->back = fmaxf(dist, fminf(need, most));
        }
        f32 t[3];
        shot_lens(o->wide, w->whole, t);
        const f32 over[4] = { side[0] - o->back * t[0], side[1] - o->back * t[0], side[2] - o->back * t[1], side[3] - o->back * t[2] };
        o->x[0] = over[0]; o->x[1] = -over[1];
        o->y[0] = w->tops ? fmaxf(over[2], shot_lift(w, raw + 3, o->d, u, o->wide, o->back)) : over[2]; o->y[1] = -over[3];
        if (o->x[0] > o->x[1]) o->x[0] = o->x[1] = 0.5f * (o->x[0] + o->x[1]);
        if (o->y[0] > o->y[1]) o->y[0] = o->y[1] = 0.5f * (o->y[0] + o->y[1]);
        /* a low eye that looks up does not go back into the ground */
        const f32 low = shot_low(raw, floor), aim = raw[4] + fminf(o->y[1], fmaxf(o->y[0], 0.0f)) * u[1];
        if (aim + o->d[1] * o->back >= low - 0.01f || o->d[1] >= 0.0f) break;
        const f32 flat = sqrtf(o->d[0] * o->d[0] + o->d[2] * o->d[2]);
        if (flat < 0.05f) break;
        const f32 e = fmaxf(o->d[1], fminf(0.0f, (low - aim) / o->back)), f = sqrtf(1.0f - e * e) / flat;
        o->d[0] *= f; o->d[1] = e; o->d[2] *= f;
    }
}
/* the view with its aim `x` and `y` (half pictures) off the game's: eye, aim and lens as a tangent */
static void shot_view(const f32* raw, const f32* d, f32 back, f32 wide, f32 x, f32 y, f32 floor, f32* v)
{
    f32 r[3], u[3];
    shot_axes(d, r, u);
    for (int k = 0; k < 3; k++) { v[k + 3] = raw[k + 3] + back * wide * (x * r[k] + y * u[k]); v[k] = v[k + 3] + back * d[k]; }
    v[1] = fmaxf(v[1], shot_low(raw, floor));
    v[6] = wide;
}
/* A small one alone is seen from nearer: this share of the game's distance */
static f32 shot_nearer(const ShotWho* w, const f32* raw, const f32* d, f32 dist, f32 lens)
{
    f32 to[4], r[3], u[3];
    if (w->h[0]->same < 10) return 1.0f;
    shot_axes(d, r, u);
    return fminf(1.0f, fmaxf(0.3f, shot_need(w, raw + 3, d, r, u, lens, to) / (0.3f * dist)));
}
/* how near his head and trunk come to the middle of a picture, in half pictures */
static f32 shot_aside(const Hull* h, const f32* eye, const f32* d, const f32* r, f32 lens)
{
    f32 near = 9.0f;
    for (u32 i = 0; i < h->n; i++) {
        if (h->limb[i] && !h->head[h->from[i]]) continue;
        const f32 q[3] = { h->world[i][0] - eye[0], h->world[i][1] - eye[1], h->world[i][2] - eye[2] }, z = -(q[0] * d[0] + q[1] * d[1] + q[2] * d[2]);
        if (z > 1.0f) near = fminf(near, fabsf(q[0] * r[0] + q[2] * r[2]) / (1.3333f * lens * z));
    }
    return near;
}
/* Which points of heads and trunks count on their own in the view at hand: those under a bar in the view that holds everybody without it, so
 * that a shot with no head there stays as it is; and those of the ones it looks past, from the game's own view. Not in an authored shot, nor in the last view of a battle: no bars there. */
static void shot_tops(ShotWho* w, const f32* raw, const f32* d, f32 dist, f32 lens, f32 floor)
{
    static ShotTop top[SHOT_TOPS];
    f32 v[7], r[3], u[3];
    w->past = 0; w->tops = 0; w->top = top;
    for (int m = 0; m < w->n; m++) for (int i = 0; i < bshot.n; i++) if (bshot.who[i] == w->h[m]->model && bshot.past >> i & 1) w->past |= 1u << m;
    if (bshot.scale > 0.0f || bshot.won) return;
    shot_axes(d, r, u);
    for (int m = 0; m < w->n; m++) {
        const Hull* h = w->h[m];
        f32 near = 9.0f;
        if (!(w->past >> m & 1)) continue;
        for (int i = 0; i < bshot.n; i++) if (bshot.who[i] == h->model) near = fminf(bshot.aside[i], shot_aside(h, raw, d, r, lens));
        const f32 out = fminf(1.0f, fmaxf(0.0f, (near - 0.85f) / 0.25f));      /* (at the edge he fades out of the measure) */
        for (u32 i = 0; i < h->n && out < 1.0f && w->tops < SHOT_TOPS; i += (u32)w->step) {
            if (h->limb[i] && !h->head[h->from[i]]) continue;
            ShotTop* p = &top[w->tops++];
            memcpy(p->at, h->world[i], sizeof p->at);
            p->bar = 0.0f; p->out = out;
        }
    }
    ShotFit f;
    shot_fit(w, raw, d, dist, lens, floor, &f);
    shot_view(raw, f.d, f.back, f.wide, fminf(f.x[1], fmaxf(f.x[0], 0.0f)) / (f.back * f.wide), fminf(f.y[1], fmaxf(f.y[0], 0.0f)) / (f.back * f.wide), floor, v);
    shot_axes(f.d, r, u);
    const int passed = w->tops;
    for (int m = 0, k = 0; m < w->n; m++) {
        const Hull* h = w->h[m];
        for (u32 i = 0; i < h->n; i += (u32)w->step) {
            if (h->limb[i] && !h->head[h->from[i]]) continue;
            const int own = w->past >> m & 1 && k < passed && !memcmp(top[k].at, h->world[i], sizeof top[k].at);
            const f32 q[3] = { h->world[i][0] - v[0], h->world[i][1] - v[1], h->world[i][2] - v[2] }, z = -(q[0] * f.d[0] + q[1] * f.d[1] + q[2] * f.d[2]);
            const f32 bar = z > 1.0f ? view_bars((q[0] * r[0] + q[2] * r[2]) / (1.3333f * f.wide * z)) : 0.0f;
            if (own) top[k++].bar = bar;
            else if (bar > 0.0f && !(w->past >> m & 1) && w->tops < SHOT_TOPS) { memcpy(top[w->tops].at, h->world[i], sizeof top[0].at); top[w->tops].bar = bar; top[w->tops++].out = 0.0f; }
        }
    }
}
/* One that was seen in this shot and is no longer there to be measured: out of sight, under the floor, or shrunk to a part of
 * itself (a move has taken him away, and its last picture may still have him so). The view stays as it was fitted to him. */
static int shot_gone(int i, const Hull* h)
{
    const gptr model = bshot.who[i];
    f32 low = 1e9f, high = -1e9f, floor = 1e9f;
    int hidden = 0;
    for (int k = 0; k < 12; k++) {
        const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)), one = seq && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0;
        if (one == model) hidden |= one && !rd8(seq + 6);
        else if (one) floor = fminf(floor, rdf32(one + 0x1C));   /* (the lowest of the others, the trainers too: where they stand) */
    }
    for (u32 k = 0; k < h->n; k++) { low = fminf(low, h->world[k][1]); high = fmaxf(high, h->world[k][1]); }
    const int gone = hidden || h->size < 0.4f * bshot.size[i] || (floor < 1e8f && rdf32(model + 0x1C) < floor - 0.25f * (high - low));
    if (!gone && bshot.size[i] <= 0.0f) bshot.size[i] = h->size;
    return gone && bshot.size[i] > 0.0f;
}
/* One that comes out of its ball stands there in its whole size in the first picture of its view, is a point in the next and grows in half a second (and one that
 * is called back shrinks): the view stays the one that holds the whole of it. */
static Hull* shot_grown(Hull* h)
{
    static Hull whole;
    static f32 (*at)[3];
    static u32 room;
    const f32 k = h->size > 0.0f ? bshot.size[0] / h->size : 0.0f;
    if (!(k > 1.03f && k < 500.0f)) return h;
    if (h->n > room) {
        free(at);
        at = malloc(h->n * sizeof *at);
        room = at ? h->n : 0;
        if (!at) return h;
    }
    whole = *h;
    whole.world = at; whole.size = bshot.size[0];
    for (u32 i = 0; i < h->n; i++) for (int c = 0; c < 3; c++) {
        const f32 foot = rdf32(h->model + 0x18 + 4 * (u32)c);
        at[i][c] = foot + k * (h->world[i][c] - foot);
    }
    return &whole;
}
static int still_on(void);   /* (bodystill.inc) */
static Hull* shot_still(Hull* h, int slot, f32 full, int falls, int* live);   /* (bodystill.inc) */
static Hull* still_idle(Hull* h);
/* XD's view of one follows a part of him with its aim (_battleCameraUpdateWaza). In the attacks of some of the later ones that part flies about: the whisk of
 * Poltchageist six to fifteen units from a body of two, and when the view of "X used Giga Drain!" came back after the move, X stood at the picture's edge
 * with his trainer's legs. The aim stays on his head and trunk, or a fifth of their size beside them; in a view that comes back like that, in their middle half. */
static void shot_on_body(f32* raw)
{
    const Hull* h = hull_now(bshot.who[0]);
    f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    int live = 0;
    if (h && bshot.size[0] > 0.0f) h = shot_grown((Hull*)h);
    if (h) h = shot_still((Hull*)h, 0, bshot.size[0], bshot.faints, &live);
    for (u32 i = 0; h && i < h->n; i++) {
        if (h->limb[i] && !h->head[h->from[i]]) continue;
        for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], h->world[i][k]); hi[k] = fmaxf(hi[k], h->world[i][k]); }
    }
    for (int k = 0; k < 3 && lo[0] < hi[0]; k++) {
        const f32 air = bshot.again ? -0.25f * (hi[k] - lo[k]) : 0.2f * (hi[k] - lo[k]) + 0.5f;
        raw[k + 3] = fminf(hi[k] + air, fmaxf(lo[k] - air, raw[k + 3]));
    }
}
/* A Dynamaxed one has a camera of its own (host/gen8_dmxcam.inc), and so has every view that may have one in it. What it leaves as it is: the
 * battle's own view of a single one of the usual size beside it, held like any other */
static int shot_giants(void)
{
    if (colo_dynamax_giant_height() <= 0.0f) return 0;
    return bshot.n != 1 || bshot.scale > 0.0f || bshot.res || bshot.past || colo_dynamax_camera_scale(bshot.who[0]) > 1.01f;
}
/* the game's view with what was done to it last */
static int shot_stay(gptr eye, gptr at, gptr fov, const f32* own)
{
    bshot.at = colo_retrace_count();
    for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, own[k] + bshot.put[k]); wrf32(at + 4 * k, own[k + 3] + bshot.put[k + 3]); }
    wrf32(fov, own[6] * (1.0f + bshot.put[6]));
    return 1;
}
static int one_eye(f32* raw, int cut);
int colo_camera_17(void);
static gptr pose_sequence(gptr model);   /* (modelpose.inc) */
static int shot_arc(f32* raw, int cut);
/* The recorded cameras of the weather aim a few units before their eye, and a view goes back no more than five times that far: the aim is
 * taken along the same line to where the Pokemon stand. How far that is */
static f32 shot_aim(f32* raw, const f32* d, f32 dist, Hull* const* h, int n)
{
    f32 z = 0.0f;
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) z += (raw[k] - rdf32(h[i]->model + 0x18 + 4 * k)) * d[k] / (f32)n;
    z = fmaxf(dist, fmaxf(60.0f, z));
    for (int k = 0; k < 3; k++) raw[k + 3] = raw[k] - z * d[k];
    return z;
}
/* One of the four things done to a view goes to its goal and comes to rest there without a jerk (a spring that does not swing over): in a third of a second
 * where something would be cut (soon), else in two */
static void shot_glide(f32* now, f32* pace, f32 goal, int soon, int anew, f32 steps)
{
    const f32 w = (soon ? 13.0f : 2.0f) / 60.0f;
    if (anew) { *now = goal; *pace = 0.0f; return; }
    for (f32 t = 0.0f; t < steps; t += 1.0f) {
        *pace = (*pace + w * w * (goal - *now)) / ((1.0f + w) * (1.0f + w));
        *now += *pace;
    }
}
/* A shot that began while a script had the camera ("AEGISLASH flinched!" over the last ticks of the move) begins again in the tick after the first one that the game's own camera has
 * (patches/series-xd/942): in that one it still aims at whom it showed before the move. A view fitted to the one from there was from anywhere, or from no place at all: his body was behind
 * what it aims at, the distance it needs below 0. 1: so it is, and it is left alone for that tick */
static int shot_elsewhere(const f32* raw)
{
    const Hull* h = bshot.n == 1 && bshot.scale <= 0.0f && !bshot.res && !bshot.past && !bshot.flows ? hull_now(bshot.who[0]) : NULL;
    f32 off = 0.0f;
    for (int k = 0; h && k < 3; k += 2) {
        f32 lo = 1e9f, hi = -1e9f;
        for (u32 i = 0; i < h->n; i++) { lo = fminf(lo, h->world[i][k]); hi = fmaxf(hi, h->world[i][k]); }
        off = fmaxf(off, fmaxf(lo - raw[k + 3], raw[k + 3] - hi));
    }
    return off > 20.0f;      /* (two on one side stand 60 apart, the sides 80) */
}
/* The game's camera this frame (its eye, aim and lens in the game's memory); 1 if they were changed. */
static int shot_hold(gptr eye, gptr at, gptr fov)
{
    const int scripted = shot_scripted;
    static f32 share = -1.0f;
    if (share < 0.0f) share = getenv("COLO_BATTLE_HOLD") ? fminf(1.0f, fmaxf(0.0f, (f32)atof(getenv("COLO_BATTLE_HOLD")))) : 1.0f;
    shot_scripted = 0;
    if (share <= 0.0f || (!bshot.n && !bshot.left) || shot_giants()) return 0;
    f32 raw[7], own[7], d[3], r[3], u[3], dist = 0.0f, moved = 0.0f;
    for (int k = 0; k < 3; k++) { raw[k] = rdf32(eye + 4 * k); raw[k + 3] = rdf32(at + 4 * k); }
    raw[6] = rdf32(fov);
    memcpy(own, raw, sizeof own);
    for (int k = 0; share < 1.0f && k < 3; k++) { raw[k] = raw[k + 3] + share * (raw[k] - raw[k + 3]); wrf32(eye + 4 * k, raw[k]); }
    for (int k = 0; k < 3; k++) { d[k] = raw[k] - raw[k + 3]; dist += d[k] * d[k]; }
    dist = sqrtf(dist);
    if (!(dist > 1.0f && raw[6] > 1.0f && raw[6] < 120.0f)) return 0;
    for (int k = 0; k < 3; k++) d[k] /= dist;
    /* a cut: the shot after it is another's, unless it has just begun */
    for (int k = 0; k < 6; k++) moved = fmaxf(moved, fabsf(raw[k] - bshot.raw[k]));
    const int cut = !bshot.frames || moved > fmaxf(4.0f, 0.2f * dist) || fabsf(raw[6] - bshot.raw[6]) > 8.0f;
    if (cut) shot_note("cut", bshot.who[0], moved);
    if (cut && bshot.left) { bshot.left = 0; return 0; }
    if (cut && bshot.over) { shot_end(); bshot.n = 0; return 0; }
    if (cut && scripted && !bshot.frames && !bshot.left && shot_elsewhere(raw)) { shot_note("waits for the game's camera", bshot.who[0], moved); return 0; }
    memcpy(bshot.raw, raw, sizeof raw);
    if (bshot.left) return shot_stay(eye, at, fov, own);      /* (else the game's own view flashes up for a tenth of a second before the next) */
    if (bshot.over && bshot.frames && colo_retrace_count() - bshot.at > 30u) bshot.again = 1;
    if ((bshot.n == 1 || bshot.won) && bshot.scale <= 0.0f && !bshot.res && !bshot.past && !bshot.flows && colo_camera_17()) {
        shot_on_body(raw);
        dist = 0.0f;
        for (int k = 0; k < 3; k++) { d[k] = raw[k] - raw[k + 3]; dist += d[k] * d[k]; }
        dist = fmaxf(1.0f, sqrtf(dist));
        for (int k = 0; k < 3; k++) d[k] /= dist;
    }
    const int mine = track_eye(raw) || rim_eye(raw, own, cut) || shot_arc(raw, cut);
    if (mine) {
        dist = 0.0f;
        for (int k = 0; k < 3; k++) { d[k] = raw[k] - raw[k + 3]; dist += d[k] * d[k]; }
        dist = sqrtf(dist);
        for (int k = 0; k < 3; k++) d[k] /= dist;
    }
    Hull* h[4];
    int n = 0, gone = 0, live = 0;
    f32 floor = 1e9f;
    for (int i = 0; i < bshot.n; i++) {
        const int grows = bshot.n == 1 && bshot.scale <= 0.0f && !bshot.res && !cut && bshot.size[0] > 0.0f && colo_camera_17();
        if (!(h[n] = hull_now(bshot.who[i]))) { gone += grows; continue; }
        if (grows) h[n] = shot_grown(h[n]);
        if (shot_gone(i, h[n])) { gone++; continue; }
        h[n] = shot_still(h[n], n, bshot.size[i], bshot.faints, &live);
        floor = fminf(floor, rdf32(bshot.who[i] + 0x1C));
        n++;
    }
    if (!n && gone && !cut) return shot_stay(eye, at, fov, own);
    if (!n) { memset(bshot.put, 0, sizeof bshot.put); return 0; }
    if (bshot.flows) dist = shot_aim(raw, d, dist, h, n);
    ShotWho w = { .n = n, .whole = n, .step = 1, .limbs = bshot.won ? SHOT_WON : n + gone > 1 ? 0.3f : 0.95f };
    const f32 lens = tanf(0.00872664626f * raw[6]);
    memcpy(w.h, h, sizeof w.h);
    if (cut) {
        bshot.near = 1.0f;
        if (bshot.n == 1 && bshot.scale <= 0.0f && !bshot.res && !bshot.past && !bshot.flows) bshot.near = shot_nearer(&w, raw, d, dist, lens);
    }
    dist *= bshot.near;
    for (int k = 0; k < 3; k++) raw[k] = raw[k + 3] + dist * d[k];
    /* An authored shot may be a close one on purpose: it is, if one of the size it is made for (10 units high) does
     * not fit into it either. */
    f32 fill = 0.0f, hold = 1.0f;
    if (bshot.scale > 0.0f) {
        shot_axes(d, r, u);
        for (int i = 0; i < 8; i++) {
            const f32 s = bshot.scale * 10.0f;
            f32 q[3], x = 0.0f, y = 0.0f, z = 0.0f;
            for (int k = 0; k < 3; k++) q[k] = rdf32(bshot.who[0] + 0x18 + 4 * k) - raw[k];
            q[0] += i & 1 ? 0.35f * s : -0.35f * s;
            q[1] += i & 2 ? s : 0.0f;
            q[2] += i & 4 ? 0.35f * s : -0.35f * s;
            for (int k = 0; k < 3; k++) { x += q[k] * r[k]; y += q[k] * u[k]; z -= q[k] * d[k]; }
            fill = z > 1.0f ? fmaxf(fill, fmaxf(fabsf(x) / (1.18f * lens * z), fabsf(y) / (lens * z))) : 9.0f;
        }
        hold = fminf(1.0f, fmaxf(0.0f, (1.5f - fill) / 0.35f));
    }
    ShotFit f;
    shot_tops(&w, raw, d, dist, lens, floor);
    shot_fit(&w, raw, d, dist, lens, floor, &f);
    if (!bshot.frames || f.first < bshot.whole[0]) bshot.whole[0] = f.first;
    if (!bshot.frames || f.first > bshot.whole[1]) bshot.whole[1] = f.first;
    if (!bshot.frames || fill < bshot.close[0]) bshot.close[0] = fill;
    if (!bshot.frames || fill > bshot.close[1]) bshot.close[1] = fill;
    /* it opens at once and closes slowly, so the shot does not bob with a Pokemon that breathes; the aim goes at once
     * where a side would be cut, and slowly back to the game's */
    const f32 goal[2] = { hold * logf(f.back / dist), hold * logf(f.wide / lens) };
    f32* now[4] = { &bshot.back, &bshot.open, &bshot.x, &bshot.y };
    const u32 clock = colo_retrace_count();
    const f32 steps = (f32)(clock - bshot.at);
    const int anew = cut || steps > 30.0f;
    const f32 left = bshot.flows ? 0.5f : 0.74f;      /* (of what is missing, a tick later: three ticks behind a camera that turns, one at its edge was cut in half) */
    const int calm = still_on() && bshot.scale <= 0.0f && !bshot.flows, stays = calm && live && !bshot.faints;
    for (int k = 0; k < 2 && !calm; k++) *now[k] = anew ? goal[k] : goal[k] + (*now[k] - goal[k]) * powf(goal[k] > *now[k] ? left : 0.975f, steps);
    for (int k = 0; k < 2 && calm; k++) shot_glide(now[k], &bshot.pace[k], stays ? fmaxf(goal[k], *now[k]) : goal[k], goal[k] > *now[k], anew, steps);
    for (int k = 2; k < 4; k++) {
        const f32* q = k == 2 ? f.x : f.y;
        const f32 lo = q[0] * (q[0] > 0.0f ? hold : 1.0f) / (f.back * f.wide), hi = q[1] * (q[1] < 0.0f ? hold : 1.0f) / (f.back * f.wide);
        const f32 rest = fminf(hi, fmaxf(lo, 0.0f)), edge = fminf(hi, fmaxf(lo, *now[k]));
        if (calm) shot_glide(now[k], &bshot.pace[k], stays && !anew ? edge : *now[k] != edge ? edge : rest, *now[k] != edge, anew, steps);
        else *now[k] = anew ? rest : *now[k] != edge ? edge + (*now[k] - edge) * powf(left, steps) : rest + (*now[k] - rest) * powf(0.975f, steps);
    }
    bshot.at = clock;
    bshot.frames++;
    bshot.most[0] = fmaxf(bshot.most[0], bshot.back);
    bshot.most[1] = fmaxf(bshot.most[1], bshot.open);
    shot_view(raw, f.d, dist * expf(bshot.back), lens * expf(bshot.open), bshot.x, bshot.y, floor, bshot.shown);
    bshot.shown[1] = fminf(bshot.shown[1], floor + rim_roof());
    memset(bshot.put, 0, sizeof bshot.put);
    if (bshot.back < 0.002f && bshot.open < 0.002f && fabsf(bshot.x) < 0.002f && fabsf(bshot.y) < 0.002f && bshot.near >= 1.0f && !mine) return share < 1.0f;
    for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, bshot.shown[k]); wrf32(at + 4 * k, bshot.shown[k + 3]); }
    wrf32(fov, atanf(bshot.shown[6]) / 0.00872664626f);
    for (int k = 0; k < 3; k++) { bshot.put[k] = rdf32(eye + 4 * k) - own[k]; bshot.put[k + 3] = rdf32(at + 4 * k) - own[k + 3]; }
    bshot.put[6] = rdf32(fov) / own[6] - 1.0f;
    return 1;
}
#include "battleview.inc"
#include "battlerims.inc"
#include "battlewait.inc"
/* A recorded camera that turns round the middle of the field, at the angle `to` off the line between the two sides (`a` is its angle now) */
static void arc_at(const f32* raw, f32 a, f32 to, f32* v)
{
    const f32 by = (to - a) * bshot.arc[2] * bshot.arc[3], c = cosf(by), s = sinf(by);
    memcpy(v, raw, 6 * sizeof *v);
    for (int k = 0; k < 6; k += 3) { v[k] = c * raw[k] - s * raw[k + 2]; v[k + 2] = s * raw[k] + c * raw[k + 2]; }
}
/* The largest share of a Pokemon that another one hides, in the view that holds them all from that recorded eye and aim; all of it, where a trainer stands wrong in it (view_man_wrong).
 * asks: only that (ARC_MEN), or only if a wall, a kerb or a fence is before the lens there (ARC_GROUND: 1), as for the wide views (wide_fits) */
enum { ARC_ALL, ARC_MEN, ARC_GROUND };
static f32 arc_hides(f32* raw, f32 lens, int asks)
{
    ShotWho w = { .step = 1, .limbs = 0.3f };
    f32 d[3], r[3], u[3], v[7], dist = 0.0f, floor = 1e9f, most = 0.0f;
    ShotFit f;
    for (int k = 0; k < 3; k++) { d[k] = raw[k] - raw[k + 3]; dist += d[k] * d[k]; }
    dist = sqrtf(dist);
    for (int k = 0; k < 3; k++) d[k] /= dist;
    for (int i = 0; i < bshot.n; i++) if ((w.h[w.n] = hull_now(bshot.who[i])) && !shot_gone(i, w.h[w.n])) { floor = fminf(floor, rdf32(bshot.who[i] + 0x1C)); w.n++; }
    if (w.n < (colo_trainer_behind() ? 1 : 2)) return 0.0f;
    w.whole = w.n;
    dist = shot_aim(raw, d, dist, w.h, w.n);
    shot_fit(&w, raw, d, dist, lens, floor, &f);
    shot_view(raw, f.d, f.back, f.wide, fminf(f.x[1], fmaxf(f.x[0], 0.0f)) / (f.back * f.wide), fminf(f.y[1], fmaxf(f.y[0], 0.0f)) / (f.back * f.wide), floor, v);
    shot_axes(f.d, r, u);
    view_gather();
    if (asks == ARC_GROUND) {
        static const f32 middle[3];
        const f32 ground = view.who[0].feet[1], far = sqrtf((v[0] - v[3]) * (v[0] - v[3]) + (v[1] - v[4]) * (v[1] - v[4]) + (v[2] - v[5]) * (v[2] - v[5]));
        return colo_arena_reach(v + 3, f.d, ground, far) < 0.95f * far || rim_share(v, middle) > RIM_MOST || rim_before(v, ground, 0.0f, 60.0f, 26.0f) > 2.0f * RIM_MOST || wide_before(v) > 2.0f * RIM_MOST || hung_wrong(v) >= 1.0f;
    }
    if (view_man_wrong(v, r, u, f.d, v[6], ~0u, 0.15f)) return 1.0f;
    if (asks == ARC_MEN) return 0.0f;
    for (int i = 0; i < view.n; i++) view_from(&view.who[i], v, f.d, r, u);
    for (int i = 0; i < view.n; i++) {
        const ViewBody* b = &view.who[i];
        int hit = 0, behind = 0;
        for (int k = 0; k < VIEW_GRID * VIEW_GRID && b->n && !b->trainer; k++) {
            const f32 x = b->box[0] + (b->box[1] - b->box[0]) * ((f32)(k % VIEW_GRID) + 0.5f) / VIEW_GRID, y = b->box[2] + (b->box[3] - b->box[2]) * ((f32)(k / VIEW_GRID) + 0.5f) / VIEW_GRID;
            const f32 to[3] = { x * r[0] + y * u[0] - f.d[0], x * r[1] + y * u[1] - f.d[1], x * r[2] + y * u[2] - f.d[2] }, way = view_meets(b, x, y, to, NULL);
            int by = 0;
            if (way >= 1e9f) continue;
            for (int j = 0; j < view.n && !by; j++) by = j != i && !view.who[j].trainer && view_meets(&view.who[j], x, y, to, NULL) < way;
            hit++; behind += by;
        }
        if (hit) most = fmaxf(most, (f32)behind / (f32)hit);
    }
    return most;
}
/* The recorded camera of what ends (0x9D) turns round the middle of the field, from beside the two sides to behind one of them, in line with the other:
 * with one left on each, a large one there hid the one beyond for the last 25 of its 250 ticks (Latios behind a Groudon's back). So its end is looked at as it begins,
 * and if somebody is hidden there it turns only as far as everybody is to be seen: to the outer end of the first ARC_FREE places in
 * a row, ARC_STEP apart, that are free (one alone may be free only as long as a wing is up). 1: the view is another.
 * The trainer of the side it ends behind is before its own ones there: it stood in the middle between its two, the largest of all, for the last 100 ticks, or right before its only one. With two large
 * ones it came in at the lower edge on the way, before its own one's tail, and was out of the picture again at the end. So the way is looked at from its beginning too, with the lens it has there
 * (arc_lens), and ends before the first place where a trainer stands wrong, mostly half way round. The weather that goes on (0x7D to 0x80) has the same turn cut short, and the same is asked of it.
 * A shorter way took the time of the whole one: the eye stood for twice as long at its beginning, where one at the picture's edge is cut off. Now it goes at the recorded pace and comes to rest
 * over the last ARC_REST of its way. And where one stands wrong from the beginning on, it is seen from the other side (arc_across). COLO_TRAINER_BEHIND=0: as before */
enum { ARC_FREE = 4 };
#define ARC_REST 0.1396263f /* (8 degrees) */
#define ARC_LENS 0.22f      /* (its lens at its end) */
#define ARC_STEP 0.0523599f /* (3 degrees) */
static f32 arc_lens(f32 to) { return ARC_LENS + 0.144f * fminf(1.0f, fmaxf(0.0f, (to - 0.9076f) / 0.3491f)); }    /* (40 degrees until it has gone 18, 25 from 38 on) */
/* XD plays these cameras from either long side of the field. In singles both trainers stand on one of them: seen from there each is nearer to the lens than its own Pokemon all the way, and before
 * the tail of a long one from the first tick on. 1: so it is, and from the other side the trainer is right as it begins, and nothing is before the lens there or as far round as it goes on either hand */
static int arc_across(const f32* raw)
{
    const f32 lens = arc_lens(1.5707963f);
    f32 v[6];
    memcpy(v, raw, sizeof v);
    if (!colo_trainer_behind() || arc_hides(v, lens, ARC_MEN) <= 0.0f) return 0;
    for (int i = 0; i < 4; i++) {
        const f32 back[6] = { raw[0], raw[1], -raw[2], raw[3], raw[4], -raw[5] }, by = i < 2 ? 0.0f : i == 2 ? 0.6f : -0.6f;
        wide_round(back, by, v); wide_round(back + 3, by, v + 3);
        if (arc_hides(v, lens, i ? ARC_GROUND : ARC_MEN) > 0.0f) return 0;
    }
    if (shot_logs()) colo_log("battle view: a trainer stands wrong as the recorded turn begins: it is seen from the other side\n");
    return 1;
}
static int shot_arc(f32* raw, int cut)
{
    f32 v[6];
    if (bshot.flows < (colo_trainer_behind() ? 1 : 2)) return 0;
    if (cut) { bshot.arc[0] = 0.0f; bshot.across = arc_across(raw); }
    if (bshot.across) { raw[2] = -raw[2]; raw[5] = -raw[5]; }
    if (bshot.arc[0] <= 0.0f) {
        if (fabsf(raw[0]) < 1.0f || fabsf(raw[2]) < 1.0f) return bshot.across;     /* (it begins beside them: which way it goes shows a tick or two later) */
        bshot.arc[1] = 1.0f; bshot.arc[2] = copysignf(1.0f, raw[0]); bshot.arc[3] = copysignf(1.0f, raw[2]);
        const f32 a = bshot.arc[0] = atan2f(fabsf(raw[2]), fabsf(raw[0]));
        f32 last = 0.0f;
        int to = 0;                      /* (as far as no trainer stands wrong; one who does as it begins is passed) */
        for (int i = colo_trainer_behind() ? (int)(a / ARC_STEP) : -1, free = 0; i >= 0; i--) {
            arc_at(raw, a, i * ARC_STEP, v);
            if (arc_hides(v, arc_lens(i * ARC_STEP), ARC_MEN) <= 0.0f) { to = i; free = 1; }
            else if (free) break;
        }
        if (to) bshot.arc[1] = 1.0f - to * ARC_STEP / a;
        for (int i = to, seen = 0; (to || bshot.flows > 1) && i * ARC_STEP < a && seen < ARC_FREE; i++) {
            arc_at(raw, a, i * ARC_STEP, v);
            const f32 hides = arc_hides(v, ARC_LENS, ARC_ALL);
            if (i == to && (last = hides) < 0.3f && !to) break;
            seen = hides < 0.1f ? seen + 1 : 0;
            if (seen == ARC_FREE || (seen && (i + 1) * ARC_STEP >= a && colo_trainer_behind())) bshot.arc[1] = 1.0f - i * ARC_STEP / a;
        }
        if (shot_logs()) colo_log("battle view: %.2f of one is hidden at the end of the recorded turn: it goes to %.0f degrees\n", (double)last, (double)(57.29578f * a * (1.0f - bshot.arc[1])));
    }
    if (bshot.arc[1] >= 1.0f) return bshot.across;
    const f32 a = atan2f(raw[2] * bshot.arc[3], raw[0] * bshot.arc[2]);
    f32 to = bshot.arc[0] - bshot.arc[1] * (bshot.arc[0] - a);
    if (colo_trainer_behind()) {
        const f32 end = bshot.arc[0] * (1.0f - bshot.arc[1]), rest = fmaxf(0.001f, fminf(ARC_REST, bshot.arc[0] - end));
        to = a - end > rest ? a : end + rest * expf((a - end) / rest - 1.0f);
    }
    arc_at(raw, a, to, v);
    memcpy(raw, v, sizeof v);
    return 1;
}
extern int colo_battle_room(gptr eye, gptr at, gptr fov);   /* host/xd_zcam.inc: an eye behind a wall of a small arena */
int colo_battle_hold(gptr eye, gptr at, gptr fov)
{
    extern void colo_face_shown(gptr eye);            /* host/face_turn.inc */
    colo_face_shown(eye);
    const gptr part[7] = { eye, eye + 4, eye + 8, at, at + 4, at + 8, fov };
    f32 own[7];
    int none = 0;
    for (int k = 0; k < 7; k++) own[k] = rdf32(part[k]);
    const int held = shot_hold(eye, at, fov), moved = (colo_dynamax_giant_height() <= 0.0f && colo_battle_room(eye, at, fov)) || held;
    for (int k = 0; k < 7; k++) none |= !(fabsf(rdf32(part[k])) < 1e6f);
    if (!none) return moved;
    /* (a view that is no number draws nothing: a black picture. The game's own one then, and the next tick begins anew) */
    static u32 said;
    for (int k = 0; k < 7; k++) wrf32(part[k], own[k]);
    memset(bshot.put, 0, sizeof bshot.put); memset(bshot.pace, 0, sizeof bshot.pace);
    bshot.back = bshot.open = bshot.x = bshot.y = 0.0f; bshot.near = 1.0f; bshot.frames = 0; bshot.turned = 0;
    if (said++ < 20) colo_log("battle shot at %u: the view of %08x was no number: the game's own\n", colo_retrace_count(), bshot.n ? bshot.who[0] : 0);
    return 0;
}
/* For the shots of a script (host/xd_zshot.inc): how far an eye must go back along `d` (unit, away from what it looks at)
 * until its picture (r and u to the right and up; t: the tangents to its right, left, upper and lower edge) holds a model
 * that stands at `feet`; 0: it does. The joints stand where the last update left them, wherever the model has been put
 * since. `limbs`: as in colo_model_fit. */
f32 colo_model_back(gptr model, const f32* feet, const f32* eye, const f32* r, const f32* u, const f32* d, const f32* t, f32 limbs)
{
    const Hull* h = still_idle(hull_now(model));
    f32 all[4] = { -1e9f, -1e9f, -1e9f, -1e9f }, core[4] = { -1e9f, -1e9f, -1e9f, -1e9f }, front = 1e9f, back = 0.0f, o[3];
    if (!h) return 0.0f;
    for (int k = 0; k < 3; k++) o[k] = eye[k] - feet[k] + rdf32(model + 0x18 + 4 * k);
    for (u32 i = 0; i < h->n; i++) {
        f32 x = 0.0f, y = 0.0f, z = 0.0f;
        for (int k = 0; k < 3; k++) { const f32 q = h->world[i][k] - o[k]; x += q * r[k]; y += q * u[k]; z -= q * d[k]; }
        const f32 s[4] = { x / t[0] - z, -x / t[1] - z, y / t[2] - z, -y / t[3] - z };
        f32* to = h->limb[i] ? all : core;
        for (int k = 0; k < 4; k++) if (s[k] > to[k]) to[k] = s[k];
        if (!h->limb[i] && z < front) front = z;
    }
    for (int k = 0; k < 4; k++) back = fmaxf(back, core[k] < -1e8f ? all[k] : core[k] + limbs * fmaxf(0.0f, all[k] - core[k]));
    return fmaxf(back, 1.5f - front);   /* (never into it) */
}
/* The same model in the picture from `eye`: how far it reaches to the right, left, up and down of the line of sight there (tangents;
 * below 0: not as far as that). 0: there is nothing to measure. */
int colo_model_edges(gptr model, const f32* feet, const f32* eye, const f32* r, const f32* u, const f32* d, f32 limbs, f32* edge)
{
    const Hull* h = still_idle(hull_now(model));
    f32 all[4] = { -1e9f, -1e9f, -1e9f, -1e9f }, core[4] = { -1e9f, -1e9f, -1e9f, -1e9f }, o[3];
    if (!h || !h->n) return 0;
    for (int k = 0; k < 3; k++) o[k] = eye[k] - feet[k] + rdf32(model + 0x18 + 4 * k);
    for (u32 i = 0; i < h->n; i++) {
        f32 x = 0.0f, y = 0.0f, z = 0.0f;
        for (int k = 0; k < 3; k++) { const f32 q = h->world[i][k] - o[k]; x += q * r[k]; y += q * u[k]; z -= q * d[k]; }
        z = fmaxf(z, 1.5f);
        const f32 s[4] = { x / z, -x / z, y / z, -y / z };
        f32* to = h->limb[i] ? all : core;
        for (int k = 0; k < 4; k++) if (s[k] > to[k]) to[k] = s[k];
    }
    for (int k = 0; k < 4; k++) edge[k] = core[k] < -1e8f ? all[k] : core[k] + limbs * fmaxf(0.0f, all[k] - core[k]);
    return 1;
}
