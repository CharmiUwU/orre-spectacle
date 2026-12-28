/* Whether a view shows the ones it is about (included by battleshot.inc).
 *
 * XD's idle views past a Pokemon (battleCamera.cpp, patterns 5 to 9) have a path, an aim and a lens of their own: 105 units from the middle of
 * the field behind one side, low, across to the other. They were set for Pokemon ten units high and ask nobody how large he is. With
 * the later games' models the back of the nearer one filled the picture and hid the other, his head was over its upper edge, and at the end of
 * the sweep behind them (6) the trainer, who stands beside and behind their Pokemon, came between it and the lens.
 *
 * So such a view is looked at before it begins, at some places of its path, with everybody as he stands there: what share of a Pokemon
 * his own trainer hides, what is left to see of the one beyond, whose head is out of the picture or behind a bar (view_wrong).
 * As long as nothing is wrong, it is the game's own. Else its path is cut to the stretch that is right, or goes on outward on the side that
 * is free, or stands beside the game's: the same view, past the same ones at the same aim and in the same time. If there
 * is no such place either, the game takes another of its patterns (patches/series-xd/951-xd-battle-views.patch). The view is chosen as
 * a whole at its cut, so nothing jumps in it.
 *
 * What hides what is asked with some eighty rays from the eye: each joint's part of a body stands for the space between 13 pairs of planes round its
 * outermost points. COLO_BATTLE_VIEWS=0: every view as the game has it. */
enum { BULK_PLANES = 13, BULKS = 10, VIEW_WHO = 12, VIEW_GRID = 9 };
#define VIEW_FINE 0.4f      /* (view_wrong: under this a view is right) */
static const f32 bulk_dir[BULK_PLANES][3] = {
    { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0.70710678f, 0.70710678f, 0 }, { 0.70710678f, -0.70710678f, 0 }, { 0.70710678f, 0, 0.70710678f },
    { 0.70710678f, 0, -0.70710678f }, { 0, 0.70710678f, 0.70710678f }, { 0, 0.70710678f, -0.70710678f }, { 0.57735027f, 0.57735027f, 0.57735027f },
    { 0.57735027f, 0.57735027f, -0.57735027f }, { 0.57735027f, -0.57735027f, 0.57735027f }, { 0.57735027f, -0.57735027f, -0.57735027f } };
typedef struct { f32 lo[BULK_PLANES], hi[BULK_PLANES], mid[3], r; u8 head; } BulkPart;
typedef struct { const Hull* of; u32 pose; int n; BulkPart part[HULL_JOINTS]; } Bulk;
static Bulk bulks[BULKS];
static const Bulk* bulk_of(const Hull* h)
{
    static int next;
    s16 at[HULL_JOINTS];
    Bulk* b = NULL;
    for (int i = 0; i < BULKS; i++) if (bulks[i].of == h) b = &bulks[i];
    if (b && b->pose == h->pose) return b;
    if (!b) { b = &bulks[next]; next = (next + 1) % BULKS; }
    b->of = h; b->pose = h->pose; b->n = 0;
    memset(at, -1, sizeof at);
    for (u32 i = 0; i < h->n; i++) {
        const u32 j = h->from[i];
        if (at[j] < 0) {
            BulkPart* p = &b->part[at[j] = (s16)b->n++];
            for (int d = 0; d < BULK_PLANES; d++) { p->lo[d] = 1e9f; p->hi[d] = -1e9f; }
            p->head = h->head[j];
        }
        BulkPart* p = &b->part[at[j]];
        for (int d = 0; d < BULK_PLANES; d++) {
            const f32 s = bulk_dir[d][0] * h->world[i][0] + bulk_dir[d][1] * h->world[i][1] + bulk_dir[d][2] * h->world[i][2];
            p->lo[d] = fminf(p->lo[d], s); p->hi[d] = fmaxf(p->hi[d], s);
        }
    }
    for (int i = 0; i < b->n; i++) {
        BulkPart* p = &b->part[i];
        f32 r = 0.0f;
        for (int k = 0; k < 3; k++) { p->mid[k] = 0.5f * (p->lo[k] + p->hi[k]); r += (p->hi[k] - p->mid[k]) * (p->hi[k] - p->mid[k]); }
        p->r = sqrtf(r);
    }
    return b;
}
/* Everybody on the field, and each as the eye at hand sees him: his parts as circles in the picture (tangents) */
typedef struct {
    gptr model; Hull* h; const Bulk* b;
    int trainer, own;            /* a trainer; (of a Pokemon) where in this list his is, or -1 */
    f32 feet[3], line;           /* head and shoulders are over this height */
    int n; u16 i[HULL_JOINTS]; f32 x[HULL_JOINTS], y[HULL_JOINTS], r2[HULL_JOINTS], e[BULK_PLANES], box[4];
    f32 shown, inside, face, hid, tall;     /* in the last picture that view_wrong looked at: his share of it, how much of him is in it, how much of his head, how much of him is hidden or out of it, his height there (or six tenths of his width) of the picture's */
} ViewBody;
static struct { ViewBody who[VIEW_WHO]; int n, two, bar; } view;     /* two: a double battle (two bars on each side); bar: whom it is about has his on the left (below 0) or right, in place 1 or 2 */
static void view_gather_for(gptr of)   /* (of: whom the view is about: one who is sent out is not shown yet in its first tick) */
{
    int own = -1;
    view.n = view.two = view.bar = 0;
    for (int k = 0; k < 12; k++) {
        const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)), model = seq && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0;
        if (k % 3 == 0) own = -1;
        if (!model) continue;
        if (k % 3 && (fabsf(rdf32(model + 0x20)) > 1.0f || (k % 3 == 2 && (model == of || rd8(seq + 6))))) view.two = 1;     /* (the last of its side stands in the middle) */
        if (k % 3 && model == of) view.bar = rdf32(model + 0x18) < 0.0f ? -(k % 3) : k % 3;
        ViewBody* v = &view.who[view.n];
        if ((!rd8(seq + 6) && model != of) || !(v->h = hull_now(model))) continue;
        v->model = model; v->b = bulk_of(v->h); v->trainer = k % 3 == 0; v->own = own;
        for (int i = 0; i < 3; i++) v->feet[i] = rdf32(model + 0x18 + 4 * i);
        f32 lo = 1e9f, hi = -1e9f;
        for (u32 i = 0; i < v->h->n; i++) if (!v->h->limb[i] || v->h->head[v->h->from[i]]) { lo = fminf(lo, v->h->world[i][1]); hi = fmaxf(hi, v->h->world[i][1]); }
        v->line = hi - 0.45f * (hi - lo);
        if (v->trainer) own = view.n;
        view.n++;
    }
}
static void view_gather(void) { view_gather_for(0); }
static void view_from(ViewBody* v, const f32* eye, const f32* d, const f32* r, const f32* u)      /* (d: from the aim to the eye) */
{
    v->n = 0;
    v->box[0] = v->box[2] = 1e9f; v->box[1] = v->box[3] = -1e9f;
    for (int k = 0; k < BULK_PLANES; k++) v->e[k] = bulk_dir[k][0] * eye[0] + bulk_dir[k][1] * eye[1] + bulk_dir[k][2] * eye[2];
    for (int i = 0; i < v->b->n; i++) {
        const BulkPart* p = &v->b->part[i];
        f32 x = 0.0f, y = 0.0f, z = 0.0f, wide = 9.0f;
        for (int k = 0; k < 3; k++) { const f32 q = p->mid[k] - eye[k]; x += q * r[k]; y += q * u[k]; z -= q * d[k]; }
        if (z < -p->r) continue;
        if (z > 1.5f * p->r + 0.5f) { x /= z; y /= z; wide = p->r / (z - p->r) * sqrtf(1.0f + x * x + y * y); } else x = y = 0.0f;   /* (round the eye: anywhere) */
        v->i[v->n] = (u16)i; v->x[v->n] = x; v->y[v->n] = y; v->r2[v->n++] = wide * wide;
        v->box[0] = fminf(v->box[0], x - wide); v->box[1] = fmaxf(v->box[1], x + wide);
        v->box[2] = fminf(v->box[2], y - wide); v->box[3] = fmaxf(v->box[3], y + wide);
    }
}
/* how far along the ray (its way `to`, at x y in the picture) it meets him first, 1e9: not at all; the part it meets */
static f32 view_meets(const ViewBody* v, f32 x, f32 y, const f32* to, const BulkPart** part)
{
    f32 best = 1e9f, way[BULK_PLANES];
    int have = 0;
    if (x < v->box[0] || x > v->box[1] || y < v->box[2] || y > v->box[3]) return best;
    for (int i = 0; i < v->n; i++) {
        const f32 a = x - v->x[i], b = y - v->y[i];
        if (a * a + b * b > v->r2[i]) continue;
        const BulkPart* p = &v->b->part[v->i[i]];
        f32 from = 0.0f, until = best;
        if (!have) for (int k = 0; k < BULK_PLANES; k++) way[k] = bulk_dir[k][0] * to[0] + bulk_dir[k][1] * to[1] + bulk_dir[k][2] * to[2];
        have = 1;
        for (int k = 0; k < BULK_PLANES && from < until; k++) {
            const f32 s = fabsf(way[k]) > 1e-6f ? way[k] : 1e-6f, p0 = (p->lo[k] - v->e[k]) / s, p1 = (p->hi[k] - v->e[k]) / s;
            from = fmaxf(from, fminf(p0, p1)); until = fminf(until, fmaxf(p0, p1));
        }
        if (from < until) { best = from; if (part) *part = p; }
    }
    return best;
}
/* The bars stand in the picture from 5 to 39 and from 61 to 96% of its width, down to 21% of its height, those of a double battle's two to 35%;
 * the balls over them. How much of a bar is over a place that far from the middle (half pictures): 0 between them and at the very edge. */
static f32 view_bars(f32 x) { x = fabsf(x); return fminf(1.0f, fmaxf(0.0f, fminf((x - 0.18f) / 0.05f, (0.96f - x) / 0.05f))); }
static f32 view_low(void) { return view.two ? 0.276f : 0.548f; }    /* a head stays under this: half pictures over the middle */
/* What is wrong with a picture, 0 nothing to 1 and over. `far`, `past`: whom it is about, and who stands before them (bits of view.who).
 * t: the lens' tangent. all: a view of everybody. */
static f32 view_wrong(const f32* eye, const f32* d, f32 t, u32 far, u32 past, int all)
{
    f32 r[3], u[3], wrong = 0.0f, hides = 1.0f, most = 0.0f;
    const f32 tx = 1.3333f * t, low = view_low();
    shot_axes(d, r, u);
    for (int i = 0; i < view.n; i++) {
        ViewBody* v = &view.who[i];
        view_from(v, eye, d, r, u);
        for (int k = 0; k < v->b->n; k++) {        /* (in him, or right before him) */
            const BulkPart* p = &v->b->part[k];
            int in = 1;
            for (int j = 0; j < BULK_PLANES && in; j++) in = v->e[j] > p->lo[j] - 2.0f && v->e[j] < p->hi[j] + 2.0f;
            if (in) return 3.0f;
        }
    }
    for (int i = 0; i < view.n; i++) {
        ViewBody* v = &view.who[i];
        const f32 x0 = fmaxf(v->box[0] / tx, -3.0f), x1 = fminf(v->box[1] / tx, 3.0f), y0 = fmaxf(v->box[2] / t, -3.0f), y1 = fminf(v->box[3] / t, 3.0f);
        int hit = 0, in = 0, free = 0, his = 0, head = 0, over = 0, bar = 0, face = 0, on[4] = { VIEW_GRID, -1, VIEW_GRID, -1 };
        v->shown = v->inside = v->face = v->tall = 0.0f; v->hid = 1.0f;
        if (!v->n || x1 <= x0 || y1 <= y0) continue;
        for (int k = 0; k < VIEW_GRID * VIEW_GRID; k++) {
            const f32 x = x0 + (x1 - x0) * ((f32)(k % VIEW_GRID) + 0.5f) / VIEW_GRID, y = y0 + (y1 - y0) * ((f32)(k / VIEW_GRID) + 0.5f) / VIEW_GRID;
            const BulkPart* part = NULL;
            f32 to[3];
            for (int j = 0; j < 3; j++) to[j] = x * tx * r[j] + y * t * u[j] - d[j];
            const f32 way = view_meets(v, x * tx, y * t, to, &part);
            if (way >= 1e9f) continue;
            const int seen = fabsf(x) <= 1.0f && fabsf(y) <= 1.0f;
            hit++; in += seen;
            int by = -1;
            for (int j = 0; j < view.n && by < 0 && seen; j++) if (j != i && view_meets(&view.who[j], x * tx, y * t, to, NULL) < way) by = j;
            free += seen && by < 0; his += seen && by >= 0 && by == v->own;
            if (seen) { const int kx = k % VIEW_GRID, ky = k / VIEW_GRID; if (kx < on[0]) on[0] = kx; if (kx > on[1]) on[1] = kx; if (ky < on[2]) on[2] = ky; if (ky > on[3]) on[3] = ky; }
            if (eye[1] + way * to[1] < v->line) continue;
            head++; face += seen; over += y > 1.0f && fabsf(x) <= 1.0f; bar += seen && y > low + 0.03f && view_bars(x) > 0.5f;
        }
        if (!hit) continue;
        const f32 area = 0.25f * (x1 - x0) * (y1 - y0) / (VIEW_GRID * VIEW_GRID), shown = in * area;     /* (his share of the picture) */
        v->shown = shown; v->inside = (f32)in / hit; v->face = head ? (f32)face / head : 0.0f; v->hid = 1.0f - (f32)free / hit;
        if (in) v->tall = fmaxf((f32)(on[3] - on[2] + 1) * (y1 - y0), 0.8f * (f32)(on[1] - on[0] + 1) * (x1 - x0)) * 0.5f / VIEW_GRID;
        if (!(far & 1u << i)) wrong = fmaxf(wrong, (shown - 0.30f) / 0.25f);             /* (a back that fills it) */
        if (!v->trainer && in && shown > 0.002f) wrong = fmaxf(wrong, ((f32)his / in - 0.12f) / 0.20f);
        if (far & 1u << i) { const f32 h = 1.0f - (f32)free / hit; hides = fminf(hides, h); most = fmaxf(most, h); }
        if (head && ((!v->trainer && far & 1u << i) || (!(far & 1u << i) && (v->trainer || past & 1u << i) && shown > 0.025f)))
            wrong = fmaxf(wrong, fmaxf(((f32)over / head - 0.05f) / 0.25f, ((f32)bar / head - 0.12f) / 0.30f));
    }
    return far ? fmaxf(wrong, ((all ? most : hides) - (all ? 0.45f : 0.25f)) / 0.35f) : wrong;
}

static f32 view_men(const f32* d, f32 t, f32* edge);
int colo_camera_17(void);
static void view_two(void)
{
    view.two = 0;
    for (int k = 0; k < 12; k++) {
        const gptr seq = k % 3 ? rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)) : 0, model = seq && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0;
        if (model && (fabsf(rdf32(model + 0x20)) > 1.0f || (k % 3 == 2 && (model == bshot.who[0] || rd8(seq + 6))))) view.two = 1;
    }
}
/* The view past a Pokemon at hand, if it is not the game's own: `from` to `until` of its path (0 to 1 is all of it), `off` beside it */
static struct { int on; f32 a[3], way[3], off[3], from, until, open; } track;      /* (open: how much of the game's lens) */
static void track_none(void) { track.on = 0; }
static int track_eye(f32* raw)
{
    f32 s = 0.0f, n = 1e-6f, miss = 0.0f;
    if (!track.on) return 0;
    for (int k = 0; k < 3; k++) { s += (raw[k] - track.a[k]) * track.way[k]; n += track.way[k] * track.way[k]; }
    s = fminf(1.0f, fmaxf(0.0f, s / n));
    for (int k = 0; k < 3; k++) miss = fmaxf(miss, fabsf(raw[k] - track.a[k] - s * track.way[k]));
    if (miss > 1.0f) { track.on = 0; return 0; }
    s = track.from + s * (track.until - track.from);
    for (int k = 0; k < 3; k++) raw[k] = track.a[k] + s * track.way[k] + track.off[k];
    if (track.open < 1.0f) raw[6] = atanf(track.open * tanf(0.00872664626f * raw[6])) / 0.00872664626f;
    return 1;
}
int colo_wait_views(void);
/* how wrong that view is from the place `s` of its path; men: how much a trainer is half hidden behind a Pokemon there (view_men) */
static int track_step = 1;      /* (every so-manieth point of a body, while many places are looked at) */
static f32 track_v[7];          /* (the view it looked at) */
static f32 track_wrong(const f32* t, f32 lens, f32 s, u32 far, u32 past, f32* men)
{
    ShotWho w = { .whole = 1, .step = track_step, .limbs = 0.3f };
    f32 raw[7], d[3], *const v = track_v, dist = 0.0f, floor = 1e9f;
    for (int k = 0; k < 3; k++) { raw[k] = track.a[k] + s * track.way[k] + track.off[k]; raw[k + 3] = t[k]; d[k] = raw[k] - t[k]; dist += d[k] * d[k]; }
    dist = sqrtf(dist);
    for (int k = 0; k < 3; k++) d[k] /= dist;
    for (int i = 0; i < bshot.n; i++) if ((w.h[w.n] = hull_now(bshot.who[i]))) { floor = fminf(floor, rdf32(bshot.who[i] + 0x1C)); w.n++; }
    *men = 0.0f;
    if (!w.n) return 0.0f;
    if (colo_wait_views() ? colo_arena_reach(t, d, floor, dist) < 0.95f * dist : (s < 0.0f || s > 1.0f) && colo_arena_reach(t, d, floor, dist) < dist - 0.01f) return 2.0f;      /* (behind a wall) */
    if (w.n > 1) w.whole = w.n;
    ShotFit f;
    shot_tops(&w, raw, d, dist, lens, floor);
    shot_fit(&w, raw, d, dist, lens, floor, &f);
    shot_view(raw, f.d, f.back, f.wide, fminf(f.x[1], fmaxf(f.x[0], 0.0f)) / (f.back * f.wide), fminf(f.y[1], fmaxf(f.y[0], 0.0f)) / (f.back * f.wide), floor, v);
    const f32 wrong = view_wrong(v, f.d, v[6], far, past, 0);
    if (wrong < VIEW_FINE && colo_camera_17()) *men = view_men(f.d, v[6], NULL);
    return wrong;
}
/* How far into the picture the heads come that it looks past, over the whole of it: so it stands high enough for them from its beginning, and does
 * not rise as one comes in */
static void track_aside(const f32* t, f32 lens, f32 from, f32 until, u32 far, u32 past)
{
    int fine = 1;
    for (int j = 0; j < 5; j++) {
        const f32 s = from + 0.25f * (f32)j * (until - from);
        f32 eye[3], d[3], r[3], u[3], dist = 0.0f;
        for (int k = 0; k < 3; k++) { eye[k] = track.a[k] + s * track.way[k] + track.off[k]; d[k] = eye[k] - t[k]; dist += d[k] * d[k]; }
        for (int k = 0; k < 3; k++) d[k] /= sqrtf(dist);
        shot_axes(d, r, u);
        for (int i = 0; i < bshot.n; i++) {
            const Hull* h = bshot.past >> i & 1 ? hull_now(bshot.who[i]) : NULL;
            if (h) bshot.aside[i] = fminf(bshot.aside[i], shot_aside(h, eye, d, r, lens));
        }
    }
    f32 men;
    for (int j = 0; j < 5 && fine && past; j++) fine = track_wrong(t, lens, from + 0.25f * (f32)j * (until - from), far, past, &men) < VIEW_FINE;
    for (int i = 0; i < 4 && !fine; i++) bshot.aside[i] = 9.0f;        /* (then as it comes) */
}
static int wait_track(gptr aim, gptr start, gptr end, f32 fov);     /* (battlewait.inc) */
/* The game begins a view past a Pokemon: from a to b, at t. 0: there is no good one of its kind here, it takes another. */
int colo_battle_track(gptr aim, gptr start, gptr end, f32 fov)
{
    enum { STEPS = 8, OUT = 8, ALL = STEPS + 2 * OUT + 1, LEAST = 3 };      /* (places on its path and beyond each end; the shortest stretch) */
    static int off = -1;
    const f32 lens = tanf(0.00872664626f * fov);
    f32 t[3], a[3], b[3], d[3], r[3], u[3], dist = 0.0f, was[ALL], men[ALL];
    u32 far = 0, past = 0, man = 0;
    if (off < 0) off = getenv("COLO_BATTLE_VIEWS") && !atoi(getenv("COLO_BATTLE_VIEWS"));
    track.on = 0;
    if (off || colo_dynamax_giant_height() > 0.0f) return 1;
    if (colo_wait_views()) return wait_track(aim, start, end, fov);
    view_gather();
    for (int k = 0; k < 3; k++) { t[k] = rdf32(aim + 4 * k); a[k] = rdf32(start + 4 * k); b[k] = rdf32(end + 4 * k); }
    for (int k = 0; k < 3; k++) { track.a[k] = a[k]; track.way[k] = b[k] - a[k]; track.off[k] = 0.0f; d[k] = 0.5f * (a[k] + b[k]) - t[k]; dist += d[k] * d[k]; }
    dist = sqrtf(dist);
    for (int k = 0; k < 3; k++) d[k] /= dist;
    shot_axes(d, r, u);
    for (int i = 0; i < view.n; i++) {
        const ViewBody* w = &view.who[i];
        const f32 q[3] = { w->feet[0] - t[0], w->feet[1] + 5.0f - t[1], w->feet[2] - t[2] }, z = dist - (q[0] * d[0] + q[1] * d[1] + q[2] * d[2]);
        const int in = z > 2.0f && fabsf(q[0] * r[0] + q[2] * r[2]) < 1.3333f * lens * z;
        if (w->feet[0] * t[0] > 0.0f) { if (w->trainer) man |= 1u << i; else if (in) far |= 1u << i; }
        else if (!w->trainer) past |= 1u << i;
    }
    if (far && !past && colo_camera_17()) return 0;      /* (nobody left on this side: it would show bare ground and the back of a trainer, and the others far off) */
    if (!far) far = man;                /* (between two of a side: a view of their trainer) */
    if (!far) return 1;
    colo_battle_shot(0, -1.0f, 0);
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < view.n; i++) if ((pass ? past : far) >> i & 1 && bshot.n < 4) {
        colo_battle_shot_with(view.who[i].model);
        if (pass) bshot.past |= 1u << (bshot.n - 1);
    }
    for (int i = 0; i < ALL; i++) was[i] = -1.0f;
#define TRACK_AT(i) (was[i] < 0.0f ? was[i] = track_wrong(t, lens, ((f32)(i) - OUT) / STEPS, far, past, &men[i]) : was[i])
#define TRACK_OK(i) (TRACK_AT(i) < VIEW_FINE && (calm || men[i] < 0.6f))
    /* Its own path, or the longest stretch of it, or of the line it lies on, the nearest to it; first one along which no trainer looks out from behind
     * a Pokemon, else (calm) any that is right */
    int best = -1, most = 0;
    for (int calm = 0; calm < 2 && best < 0; calm++) {
        int own = 1;
        for (int i = OUT; i <= OUT + STEPS && own; i += 2) own = TRACK_OK(i);
        if (own) { track_aside(t, lens, 0.0f, 1.0f, far, past); return 1; }
        for (int wide = 0; wide < 2 && best < 0; wide++) {
            const int lo = wide ? 0 : OUT, hi = wide ? ALL - 1 : OUT + STEPS;
            f32 score = -1e9f;
            for (int i = lo; i <= hi;) {
                int n = 0;
                while (i + n <= hi && n <= STEPS && TRACK_OK(i + n)) n++;
                for (int k = LEAST + 1; k <= n; k++) for (int j = 0; j + k <= n; j++) {
                    const f32 mid = (f32)(i + j) + 0.5f * (f32)(k - 1) - (f32)OUT - 0.5f * (f32)STEPS, q = (f32)k - 0.7f * fabsf(mid);
                    if (q > score) { score = q; best = i + j; most = k; }
                }
                i += n + 1;
            }
        }
    }
#undef TRACK_OK
#undef TRACK_AT
    if (best < 0) { colo_battle_shot(0, -1.0f, 0); return 0; }
    track.on = 1; track.open = 1.0f;
    track.from = ((f32)best - OUT) / STEPS; track.until = ((f32)(best + most - 1) - OUT) / STEPS;
    track_aside(t, lens, track.from, track.until, far, past);
    if (shot_logs()) colo_log("battle view: past a Pokemon, %.2f to %.2f of its path\n", (double)track.from, (double)track.until);
    return 1;
}

/* ---- one alone (the views of the texts, a send-out, a faint, and two of the waiting ones) ----
 * XD turns them by chance, 12 to 78 degrees off its front. Its trainer stands 28 units behind it (39 in a double battle), so from some of those
 * sides exactly behind: with the later games' bodies a head and shoulders look out over its back as if they rode on it, or two legs under a flying
 * one as if they were its own. And some hold a claw, a shield or a shell before their face (colo_face_hidden). Such a view is looked at when it
 * begins, all along its way: the trainers have to stand clear beside the Pokemon, or behind them altogether, or out of the picture (not half out of it). If they do not, or
 * the face is hidden, it is turned about the Pokemon by the least angle that cures it, on the same side of it, and swings less where there is no room for
 * all of its swing. Every other view stays as the game has it. */
enum { ONE_SIDES = 25 };                                  /* (from 10 degrees beyond the front to 100 on the game's side of it; in the last view of a battle 60 to both) */
static f32 one_big, one_long, one_mid[2];                 /* (one_large; the first two only while a view of one alone is chosen, 0 for every other) */
#define ONE_STEP 0.0872664626f
int colo_camera_17(void)   /* COLO_CAMERA_17=0: these views as the game has them */
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_CAMERA_17"); on = !e || strcmp(e, "0"); }
    return on;
}
/* whether he is before that ray's first `way`: 1 in the space between his outermost points or close to it (a trainer whose feet touch a Pokemon's ears in the
 * picture stands on them), 2 well within that space (they are the corners of each part; his skin lies a little inside) */
static int view_covers(const ViewBody* v, f32 x, f32 y, const f32* to, f32 way)
{
    f32 go[BULK_PLANES];
    int have = 0, met = 0;
    const f32 mx = 0.1f * (v->box[1] - v->box[0]), my = 0.1f * (v->box[3] - v->box[2]);
    if (x < v->box[0] - mx || x > v->box[1] + mx || y < v->box[2] - my || y > v->box[3] + my) return 0;
    for (int i = 0; i < v->n; i++) {
        const f32 a = x - v->x[i], b = y - v->y[i];
        if (a * a + b * b > 1.5f * v->r2[i]) continue;
        const BulkPart* p = &v->b->part[v->i[i]];
        f32 from[2] = { 0.0f, 0.0f }, until[2] = { way, way };
        if (!have) for (int k = 0; k < BULK_PLANES; k++) go[k] = bulk_dir[k][0] * to[0] + bulk_dir[k][1] * to[1] + bulk_dir[k][2] * to[2];
        have = 1;
        for (int k = 0; k < BULK_PLANES && from[0] < until[0]; k++) {
            const f32 s = fabsf(go[k]) > 1e-6f ? go[k] : 1e-6f, thin = 0.09f * (p->hi[k] - p->lo[k]);
            const f32 p0 = (p->lo[k] - v->e[k]) / s, p1 = (p->hi[k] - v->e[k]) / s, in = thin / fabsf(s), near = 1.2f / fabsf(s);
            from[0] = fmaxf(from[0], fminf(p0, p1) - near); until[0] = fminf(until[0], fmaxf(p0, p1) + near);
            from[1] = fmaxf(from[1], fminf(p0, p1) + in); until[1] = fminf(until[1], fmaxf(p0, p1) - in);
        }
        if (from[0] < until[0]) met = 1;
        if (from[1] < until[1]) return 2;
    }
    return met;
}
/* how much of the trainers the Pokemon cover, after view_wrong: 0: nothing or all, 1: a part. edge: one whom the picture's left or right edge cuts through the middle, whose
 * head is over its upper edge (beside a small Pokemon: a pair of legs), or who has the bar of the one it is about before their head */
static f32 view_men(const f32* d, f32 t, f32* edge)
{
    f32 r[3], u[3], wrong = 0.0f;
    const f32 tx = 1.3333f * t;
    shot_axes(d, r, u);
    for (int i = 0; i < view.n; i++) {
        const ViewBody* v = &view.who[i];
        const f32 x0 = fmaxf(v->box[0] / tx, -1.0f), x1 = fminf(v->box[1] / tx, 1.0f), y0 = fmaxf(v->box[2] / t, -1.0f), y1 = fminf(v->box[3] / t, 1.0f);
        const f32 low = abs(view.bar) == 2 ? 0.30f : 0.557f, side = view.bar < 0 ? -1.0f : 1.0f;
        int in = 0, some = 0, all = 0, under = 0;
        if (!v->trainer || !v->n || x1 <= x0 || y1 <= y0) continue;
        for (int k = 0; k < VIEW_GRID * VIEW_GRID; k++) {
            const f32 x = tx * (x0 + (x1 - x0) * ((f32)(k % VIEW_GRID) + 0.5f) / VIEW_GRID), y = t * (y0 + (y1 - y0) * ((f32)(k / VIEW_GRID) + 0.5f) / VIEW_GRID);
            f32 to[3];
            for (int j = 0; j < 3; j++) to[j] = x * r[j] + y * u[j] - d[j];
            const f32 way = view_meets(v, x, y, to, NULL);
            int by = 0;
            if (way >= 1e9f) continue;
            for (int j = 0; j < view.n && by < 2; j++) if (!view.who[j].trainer) { const int c = view_covers(&view.who[j], x, y, to, way); if (c > by) by = c; }
            in++; some += by > 0; all += by > 1;
            under += view.bar && y > low * t && y < (low + 0.21f) * t && side * x > 0.22f * tx && side * x < 0.906f * tx;
        }
        const f32 share = 0.25f * (x1 - x0) * (y1 - y0) * (f32)in / (VIEW_GRID * VIEW_GRID), minds = (1.0f - 0.7f * one_long) * (1.0f - one_big * (1.0f - fminf(1.0f, share / 0.006f)));
        if (share < 0.0008f) continue;           /* (a speck, or a trainer's boots at the edge. Beside a large one they count as they are large in the picture; a long one lies all round them) */
        const f32 none = bshot.won && v->model == bshot.who[1] ? 1.0f : 0.94f - (f32)all / in;        /* (the winner: not behind it altogether either) */
        wrong = fmaxf(wrong, minds * fminf(1.0f, fminf((f32)some / in - 0.08f, none) / 0.08f));
        const f32 cut = 1.0f - (x1 - x0) * tx / fmaxf(1e-3f, v->box[1] - v->box[0]), over = (v->box[3] - t) / fmaxf(1e-3f, v->box[3] - v->box[2]);
        if (edge && 2 * all < in) *edge = fmaxf(*edge, fminf(1.0f, fmaxf(fmaxf(over - 0.1f, fminf(cut - 0.1f, 0.92f - cut)), fminf((f32)under / in - 0.15f, 0.9f - (f32)under / in)) / 0.1f));
    }
    return wrong;
}
/* The game's eye and lens `s` of the way on through the view that begins (0: now), from its camera's state (camera.cpp: CameraWork, type 7): a turn,
 * a move, or both. to: the eye, and [3] the lens' angle */
static void one_way(const f32* raw, f32 s, f32* to)
{
    const gptr work = rd32(0x804E84B0u);
    memcpy(to, raw, 3 * sizeof *to);
    to[3] = raw[6];
    if (!work || rd8(work) != 7) return;
    if (rd8(work + 0x54)) to[3] += s * (rdf32(work + 0x74) - rdf32(work + 0x70));
    if (rd8(work + 0x108)) for (int k = 0; k < 3; k++) to[k] += s * (rdf32(work + 0x130 + 4 * k) - rdf32(work + 0x124 + 4 * k));
    if (!rd8(work + 0x14C)) return;
    const f32 on[2] = { rdf32(work + 0x1C), rdf32(work + 0x24) };       /* (it turns about its feet, not about what it looks at) */
    const f32 x = to[0] - on[0], z = to[2] - on[1], far = sqrtf(x * x + z * z), turn = atan2f(raw[0] - on[0], raw[2] - on[1]) + s * (rdf32(work + 0x178) - rdf32(work + 0x16C));
    to[0] = on[0] + far * sinf(turn); to[2] = on[1] + far * cosf(turn);
}
/* the side of a Pokemon an eye is at, as it turns about the aim: 0 its front, and to that side */
static f32 one_side(const f32* eye, const f32* at, f32 turned)
{
    const f32 c = cosf(turned), s = sinf(turned), x = eye[0] - at[0], z = eye[2] - at[2];
    return atan2f(c * x - s * z, s * x + c * z);
}
static void one_turn(f32* eye, const f32* at, f32 turned, f32 side)
{
    const f32 x = eye[0] - at[0], z = eye[2] - at[2], far = sqrtf(x * x + z * z);
    eye[0] = at[0] + far * sinf(turned + side); eye[2] = at[2] + far * cosf(turned + side);
}
/* A large one. XD's eye stands 20 to 62 units from its feet and 1 to 20 over them, with a lens of up to 85 degrees; its own Pokemon are 5 to 30 high, so that is the
 * height of their middle, and a third to a half of the picture. The later games' largest are up to 110 high and 230 long: from there a knee or one arm was right
 * before the lens, and the head far above it. One that a lens of 56 degrees would not hold from XD's distances is seen as XD sees the others: from the height of
 * its middle, with that lens, and from as far as it needs, where the arena has the room. */
#define ONE_LENS 0.53f
#define ONE_UP 0.02f        /* (it looks up by a degree at most, and down by 7) */
#define ONE_DOWN 0.12f
#define ONE_SHOWS 2.5f       /* (what a tenth of that is worth, as a fault: a quarter) */
/* A large one is shown by its length: from the front its head and chest are before all the rest of it, so the side counts from which its outline is wide (one_shows), and
 * one that is much longer than high and than wide (`one_long`: the serpents and dragons, a whale) may be seen from 90 degrees off its front, the others from 60. It stands in
 * the middle of the picture (`one_mid`: how far, in units to the right and up, that is from what the game aims at), and what of it is under the text's box counts too */
/* (how high it stands) */
static f32 one_large(const f32* raw, Hull* h)
{
    ShotWho w = { .n = 1, .whole = 1, .step = 1, .limbs = 0.95f };
    f32 low = 1e9f, high = -1e9f, foot = 1e9f, top = -1e9f, need = 0.0f, wide[2] = { 1e9f, -1e9f }, deep[2] = { 1e9f, -1e9f };
    w.h[0] = h;
    const f32 turned = rdf32(bshot.who[0] + 0x28), c = cosf(turned), s = sinf(turned);
    for (u32 i = 0; i < h->n; i++) {
        const f32 y = h->world[i][1], x = c * h->world[i][0] - s * h->world[i][2], z = s * h->world[i][0] + c * h->world[i][2];
        foot = fminf(foot, y); top = fmaxf(top, y);
        wide[0] = fminf(wide[0], x); wide[1] = fmaxf(wide[1], x);
        deep[0] = fminf(deep[0], z); deep[1] = fmaxf(deep[1], z);
        if (!h->limb[i]) { low = fminf(low, y); high = fmaxf(high, y); }
    }
    bshot.waist = low < high ? 0.5f * (low + high) : raw[1];
    /* A faint (the effect's flags) is seen from right beside it, or a little from behind: of one with wings the nearer one is all there is, as it comes down over
     * the head, of Tinkaton her hammer. So it is looked at as it lies in the end */
    const gptr effect = rd32(0x804EB690u);
    bshot.faints = effect && rd32(effect + 8) == 0x86A && rd8(effect + 0xE) == 4;
    for (int j = 0; j < 5; j++) {
        f32 eye[4], d[3] = { 0.0f, 0.0f, 0.0f }, r[3], u[3], to[4];
        one_way(raw, 0.25f * (f32)j, eye);
        const f32 x = eye[0] - raw[3], z = eye[2] - raw[5], far = fmaxf(1e-3f, sqrtf(x * x + z * z));
        d[0] = x / far; d[2] = z / far;
        shot_axes(d, r, u);
        need = fmaxf(need, shot_need(&w, raw + 3, d, r, u, ONE_LENS, to));
    }
    const f32 far = fminf(1.0f, fmaxf(0.0f, (need - 40.0f) / 14.0f)), tall = fminf(1.0f, fmaxf(0.0f, (top - foot - 26.0f) / 10.0f));
    const f32 many = fminf(1.0f, fmaxf(0.0f, ((deep[1] - deep[0]) / fmaxf(1.0f, fmaxf(wide[1] - wide[0], top - foot)) - 1.25f) / 0.35f));
    bshot.large = far * far * (3.0f - 2.0f * far);
    one_big = bshot.large;
    one_long = bshot.large * many * many * (3.0f - 2.0f * many);
    bshot.tall = fmaxf(bshot.large, tall * tall * (3.0f - 2.0f * tall));
    bshot.far = 0.0f;
    return top - foot;
}
/* its eye (and lens, an angle) from there; the distance it would need (0: not a large one). The fit (shot_view) moves the eye with its aim until the body is in
 * the picture: so it stands at the height of the body's middle if it looks at its aim straight ahead. XD's looks up at a large one by up to 40 degrees */
static f32 one_stands(const f32* raw, Hull* h, f32 far, f32* eye, f32* lens, f32* mid)
{
    for (int k = 0; k < 3 && bshot.step > 0.0f; k++) eye[k] = raw[k + 3] + bshot.step * (eye[k] - raw[k + 3]);
    const f32 off[2] = { eye[0] - raw[3], eye[2] - raw[5] }, own = fmaxf(1e-3f, sqrtf(off[0] * off[0] + off[1] * off[1])), up = eye[1] - raw[4];
    const f32 rise = up + bshot.tall * (fminf(ONE_DOWN * own, fmaxf(-ONE_UP * own, up)) - up);
    eye[1] = raw[4] + rise;
    if (bshot.large <= 0.0f) return 0.0f;
    ShotWho w = { .n = 1, .whole = 1, .step = 1, .limbs = 0.95f };
    f32 d[3], r[3], u[3], to[4];
    const f32 x = eye[0] - raw[3], z = eye[2] - raw[5], flat = fmaxf(1e-3f, sqrtf(x * x + z * z)), t = tanf(0.00872664626f * *lens), t1 = t + bshot.large * (fminf(t, ONE_LENS) - t);
    d[0] = x / flat; d[1] = 0.0f; d[2] = z / flat;
    if (h) { w.h[0] = h; shot_axes(d, r, u); far = shot_need(&w, raw + 3, d, r, u, t1, to); } else far *= ONE_LENS / t1;
    const f32 go = far > flat ? fmaxf(flat, colo_arena_reach(raw + 3, d, rdf32(bshot.who[0] + 0x1C), far)) : far > 0.0f ? fminf(flat, 1.35f * far) : flat, by = 1.0f + bshot.large * (go / flat - 1.0f);
    if (h && mid) for (int k = 0; k < 2; k++) mid[k] = 0.5f * bshot.large * (to[2 * k] - to[2 * k + 1]);
    eye[0] = raw[3] + x * by; eye[1] = raw[4] + rise * by; eye[2] = raw[5] + z * by;
    *lens = atanf(t1) / 0.00872664626f;
    return far;
}
static void one_aside(f32* eye, f32* at, const f32* mid)     /* (so far to the right and up, both) */
{
    f32 d[3] = { eye[0] - at[0], eye[1] - at[1], eye[2] - at[2] }, r[3], u[3];
    const f32 far = fmaxf(1e-3f, sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
    for (int k = 0; k < 3; k++) d[k] /= far;
    shot_axes(d, r, u);
    for (int k = 0; k < 3; k++) { const f32 by = mid[0] * r[k] + mid[1] * u[k]; eye[k] += by; at[k] += by; }
}
/* how much of its length a large one shows from each side: what its outline lacks there of nine tenths of the widest one, 0 for one that is higher than wide anyway */
static void one_shows(const Hull* h, const f32* at, int n, f32 high, f32* lacks)
{
    const f32 turned = rdf32(bshot.who[0] + 0x28);
    f32 most = 1e-3f;
    for (int j = 0; j < n; j++) {
        const f32 c = cosf(turned + at[j]), s = sinf(turned + at[j]);
        f32 lo = 1e9f, hi = -1e9f;
        for (u32 i = 0; i < h->n; i++) { const f32 x = c * h->world[i][0] - s * h->world[i][2]; lo = fminf(lo, x); hi = fmaxf(hi, x); }
        lacks[j] = hi - lo;
        most = fmaxf(most, lacks[j]);
    }
    const f32 flat = fminf(1.0f, fmaxf(0.0f, (most / fmaxf(1.0f, high) - 0.8f) / 0.5f));
    for (int j = 0; j < n; j++) lacks[j] = flat * flat * (3.0f - 2.0f * flat) * fmaxf(0.0f, 0.9f - lacks[j] / most);
}
/* how much of it is under the text's box (the left of the picture's lower edge) */
static f32 one_boxed(const ViewBody* v, f32 t)
{
    f32 in = 0.0f, all = 1e-6f;
    for (int i = 0; i < v->n; i++) {
        const f32 x = v->x[i] / (1.3333f * t), y = v->y[i] / t;
        if (fabsf(x) > 1.0f || fabsf(y) > 1.0f) continue;
        all += v->r2[i];
        if (x > -0.93f && x < 0.12f && y < -0.55f) in += v->r2[i];
    }
    return in / all;
}
/* the winner's other one that still stands: 0 it is free beside the two, or wholly behind them or out of the picture; 1 a part of it is (after view_wrong) */
static f32 one_mate(const f32* d, f32 t)
{
    f32 r[3], u[3], wrong = 0.0f;
    const f32 tx = 1.3333f * t;
    shot_axes(d, r, u);
    for (int i = 0; i < view.n; i++) {
        const ViewBody* v = &view.who[i];
        const f32 x0 = fmaxf(v->box[0], -tx), x1 = fminf(v->box[1], tx), y0 = fmaxf(v->box[2], -t), y1 = fminf(v->box[3], t);
        int in = 0, by = 0;
        if (v->trainer || v->model == bshot.who[0] || !v->n || x1 <= x0 || y1 <= y0) continue;
        for (int k = 0; k < VIEW_GRID * VIEW_GRID; k++) {
            const f32 x = x0 + (x1 - x0) * ((f32)(k % VIEW_GRID) + 0.5f) / VIEW_GRID, y = y0 + (y1 - y0) * ((f32)(k / VIEW_GRID) + 0.5f) / VIEW_GRID;
            const f32 to[3] = { x * r[0] + y * u[0] - d[0], x * r[1] + y * u[1] - d[1], x * r[2] + y * u[2] - d[2] }, way = view_meets(v, x, y, to, NULL);
            int hid = 0;
            if (way >= 1e9f) continue;
            for (int j = 0; j < view.n && !hid; j++) hid = j != i && view_meets(&view.who[j], x, y, to, NULL) < way;
            in++; by += hid;
        }
        if (0.25f * (x1 - x0) * (y1 - y0) * (f32)in / (tx * t * VIEW_GRID * VIEW_GRID) < 0.0008f) continue;
        const f32 hid = (f32)by / in, cut = 1.0f - (x1 - x0) / fmaxf(1e-3f, v->box[1] - v->box[0]);
        wrong = fmaxf(wrong, fminf(1.0f, fmaxf(fminf(hid - 0.06f, 0.96f - hid), fminf(cut - 0.1f, 0.96f - cut) * (1.0f - hid)) / 0.12f));
    }
    return wrong;
}
/* What is wrong with it from there: [0] the trainers, [1] its face, [2] anything else (view_wrong, a wall), [3] a large one: how much nearer than it needs the walls keep the eye,
 * and what of it the text's box hides, [4] a trainer half out of the picture or without his head, or it is behind the bar; [0] with the winner their other one too */
static void one_wrong(const f32* raw, const f32* from, f32 side, int me, f32* wrong)
{
    extern f32 colo_face_hidden(gptr model, f32 side), colo_eyes_hidden(gptr model, f32 side), colo_faint_hidden(gptr model, f32 side);
    ShotWho w = { .n = 1, .whole = 1, .step = 1, .limbs = 0.95f };
    f32 at[7], d[3], v[7], dist = 0.0f, eye[4] = { from[0], from[1], from[2], from[3] }, mid[2] = { 0.0f, 0.0f };
    u32 whom = 1u << me;
    w.h[0] = view.who[me].h;
    if (bshot.step > 0.0f) eye[3] = fmaxf(eye[3], 44.0f);             /* (about what one_tight will find) */
    const f32 need = one_stands(raw, w.h[0], 0.0f, eye, &eye[3], mid), gone = sqrtf((eye[0] - raw[3]) * (eye[0] - raw[3]) + (eye[2] - raw[5]) * (eye[2] - raw[5]));
    const f32 lens = tanf(0.00872664626f * eye[3]), floor = rdf32(bshot.who[0] + 0x1C);
    wrong[3] = need > gone ? bshot.large * (need / gone - 1.0f) : 0.0f;
    for (int k = 0; k < 3; k++) { at[k] = eye[k]; at[k + 3] = raw[k + 3]; d[k] = eye[k] - raw[k + 3]; dist += d[k] * d[k]; }
    if (!bshot.won) one_aside(at, at + 3, mid);
    dist = sqrtf(dist);
    for (int k = 0; k < 3; k++) d[k] /= dist;
    wrong[1] = bshot.faints ? 1.8f * colo_faint_hidden(bshot.who[0], side) : fmaxf(colo_face_hidden(bshot.who[0], side), colo_eyes_hidden(bshot.who[0], side));
    wrong[2] = colo_arena_reach(at + 3, d, floor, dist) < dist - 0.01f ? 2.0f : 0.0f;
    for (int i = 0; i < view.n && bshot.won; i++) if (view.who[i].model == bshot.who[1]) { w.h[w.n++] = view.who[i].h; w.whole = 2; w.limbs = SHOT_WON; whom |= 1u << i; }
    if (!bshot.won) dist *= shot_nearer(&w, at, d, dist, lens);
    for (int k = 0; k < 3; k++) at[k] = at[k + 3] + dist * d[k];
    ShotFit f;
    shot_tops(&w, at, d, dist, lens, floor);
    shot_fit(&w, at, d, dist, lens, floor, &f);
    shot_view(at, f.d, f.back, f.wide, fminf(f.x[1], fmaxf(f.x[0], 0.0f)) / (f.back * f.wide), fminf(f.y[1], fmaxf(f.y[0], 0.0f)) / (f.back * f.wide), floor, v);
    wrong[2] = fmaxf(wrong[2], view_wrong(v, f.d, v[6], whom, 0, bshot.won));
    wrong[4] = 0.0f;
    wrong[0] = view_men(f.d, v[6], &wrong[4]);
    if (bshot.won) wrong[0] = fmaxf(wrong[0], one_mate(f.d, v[6]));
    else if (bshot.large > 0.0f) wrong[3] += 0.5f * bshot.large * one_boxed(&view.who[me], v[6]);
}
/* The last view of a battle: XD's lens is made for one of its own alone and aims at him; the two of them, small or far, filled a quarter of the picture at one of its
 * edges. So it aims at the middle of both as they are in the picture on all of its way (`mid`, tangents), and closes until they fill four fifths of it, by half at most */
int colo_model_edges(gptr model, const f32* feet, const f32* eye, const f32* r, const f32* u, const f32* d, f32 limbs, f32* edge);
static f32 one_middle(const f32* eye, f32* at, f32* d, f32* r, f32* u)
{
    f32 dist = 0.0f, to = 0.0f;
    for (int k = 0; k < 3; k++) { d[k] = eye[k] - at[k]; dist += d[k] * d[k]; }
    dist = sqrtf(dist);
    for (int k = 0; k < 3; k++) d[k] /= dist;
    shot_axes(d, r, u);
    for (int k = 0; k < 3; k++) { at[k] += dist * (bshot.mid[0] * r[k] + bshot.mid[1] * u[k]); d[k] = eye[k] - at[k]; to += d[k] * d[k]; }
    to = sqrtf(to);
    for (int k = 0; k < 3; k++) d[k] /= to;
    shot_axes(d, r, u);
    return to;
}
static void one_tight(const f32* raw, int me, f32 turned)
{
    ShotWho w = { .n = 0, .step = 1, .limbs = SHOT_WON };
    f32 most = 0.0f, lens = 1.0f, out[4] = { -9.0f, -9.0f, -9.0f, -9.0f };
    for (int i = 0; i < view.n; i++) if (i == me || view.who[i].model == bshot.who[1]) w.h[w.n++] = view.who[i].h;
    w.whole = w.n;
    for (int j = 0; j < 10; j++) {
        f32 eye[4], at[3] = { raw[3], raw[4], raw[5] }, d[3], r[3], u[3], to[4], feet[3];
        one_way(raw, 0.25f * (f32)(j % 5), eye);
        if (bshot.turned) one_turn(eye, raw + 3, turned, bshot.round[2] + 0.25f * (f32)(j % 5) * bshot.round[3]);
        one_stands(raw, NULL, bshot.far, eye, &eye[3], NULL);
        const f32 dist = one_middle(eye, at, d, r, u);
        for (int i = 0; i < w.n && j < 5; i++) {
            for (int k = 0; k < 3; k++) feet[k] = rdf32(w.h[i]->model + 0x18 + 4 * (u32)k);
            if (colo_model_edges(w.h[i]->model, feet, eye, r, u, d, SHOT_WON, to)) for (int k = 0; k < 4; k++) out[k] = fmaxf(out[k], fminf(3.0f, to[k]));
        }
        if (j < 5) lens = fminf(lens, tanf(0.00872664626f * eye[3]));
        if (j == 4 && out[0] > -9.0f) { bshot.mid[0] = 0.5f * (out[0] - out[1]); bshot.mid[1] = 0.5f * (out[2] - out[3]); }
        if (j > 4) most = fmaxf(most, shot_need(&w, at, d, r, u, tanf(0.00872664626f * eye[3]), to) / dist);
    }
    bshot.tight = fminf(1.0f, fmaxf(0.5f, 1.25f * most));
    if (bshot.step > 0.0f && out[0] > -9.0f) bshot.tight = fmaxf(0.5f, 0.6f * fmaxf(out[2] + out[3], 0.75f * (out[0] + out[1])) / lens);
}
/* A view of one alone while the players choose goes round it, slowly and evenly from its first picture to its last: half of XD's stood still or came a
 * little nearer, and what moved in them was the hold, up and down with the wings. ROAM_TURN in ROAM_TIME (they are over after three and a half to six
 * seconds), to the side where there is room for it; where XD's own turn is wider it is that one, as evenly. COLO_WAIT_ROUND=0: as XD turns it */
#define ROAM_TURN 0.4538f   /* (26 degrees) */
#define ROAM_MOST 0.6981f
#define ROAM_TIME 360.0f    /* (ticks) */
static f32 one_later;       /* (a look ahead: so many ticks) */
static int one_roams(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_WAIT_ROUND"); on = !e || atoi(e); }
    return on && bshot.roams && !bshot.won && !bshot.faints && colo_wait_views();
}
static void one_look(const f32* raw)
{
    const f32 turned = rdf32(bshot.who[0] + 0x28), side = one_side(raw, raw + 3, turned);
    f32 on = side < 0.0f ? -1.0f : 1.0f, him = 0.0f, end = side, eye[4], w[5], was[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, hid = 0.0f, half = 1.0f, bad[ONE_SIDES], at[ONE_SIDES], lacks[ONE_SIDES];
    int me = -1, post = 0;
    bshot.turned = 0; bshot.large = bshot.tall = bshot.far = bshot.mid[0] = bshot.mid[1] = bshot.step = one_big = one_long = one_mid[0] = one_mid[1] = 0.0f; bshot.tight = 1.0f;
    view_gather_for(bshot.who[0]);
    for (int i = 0; i < view.n; i++) if (view.who[i].model == bshot.who[0]) me = i;
    if (me < 0 || view.who[me].trainer) return;
    int moves = 0;
    Hull* body = shot_still(view.who[me].h, 3, bshot.size[0], bshot.faints, &moves);      /* (all of its idle motion, not the pose of this moment) */
    /* The winner beside a little one of theirs, from its side, was a figure and a speck in the corner. So the eye steps up to it, ten units and three times its height
     * from it, and comes round to where they stand behind it */
    const f32 high = one_large(raw, body), little = bshot.won ? fminf(1.0f, fmaxf(0.0f, (10.0f - high) / 4.0f)) : 0.0f;
    if (little > 0.0f) {
        for (int k = 0; k < 3; k++) half += (raw[k] - raw[k + 3]) * (raw[k] - raw[k + 3]);
        bshot.step = 1.0f + little * (fminf(1.0f, (10.0f + 3.0f * high) / sqrtf(half - 1.0f)) - 1.0f);
        half = 1.0f;
        for (int k = 0; k < 3; k++) eye[k] = 2.0f * raw[k + 3] - rdf32(bshot.who[1] + 0x18 + 4 * (u32)k);
        him = one_side(eye, raw + 3, turned);
        on = him < 0.0f ? -1.0f : 1.0f;
    }
    for (int j = 0; j < 5; j++) {
        one_way(raw, 0.25f * (f32)j, eye);
        end = side + remainderf(one_side(eye, raw + 3, turned) - side, 6.28318531f);
        one_wrong(raw, eye, end, me, w);
        post |= rim_post(eye, raw + 3);
        if (w[1] > was[1]) { hid = was[1]; was[1] = w[1]; } else hid = fmaxf(hid, w[1]);
        for (int k = 0; k < 4; k++) was[k] = fmaxf(was[k], w[k]);
        if (j > 2) half = fminf(half, w[4]);                          /* (it moves for a second and rests there) */
    }
    was[1] = hid;                                                     /* (one of the five moments does not count) */
    /* the last view of a battle shows its face: from 60 degrees to 60 on the other side, from the nearest of the game's within 45 */
    const int first = bshot.won ? 12 : 2, last = bshot.won ? 25 : 23;
    const int roams = one_roams();
    const f32 mild = roams ? 0.4f : 1.0f;                             /* (one that goes round it shows the rest of it as it goes) */
    const f32 xd = on * (end - side), way = bshot.won && fabsf(end - side) > 0.6f ? on * copysignf(0.6f, end - side) : roams ? copysignf(fminf(ROAM_MOST, fmaxf(ROAM_TURN, fabsf(xd))), xd) : xd;
    const f32 mine = bshot.won ? fminf(0.7854f, fmaxf(-0.7854f, on * side + 0.5f * on * (end - side))) : on * side + 0.5f * (roams ? xd : way);
    if (!roams && was[0] < 0.6f && was[1] <= 0.55f && bshot.tall <= 0.0f && half < 0.9f && little <= 0.0f && !post && (!bshot.won || fmaxf(fabsf(side), fabsf(end)) < 1.05f)) { if (bshot.won) one_tight(raw, me, turned); return; }
    /* every side there is, at half its way; how much is wrong with each */
    one_way(raw, 0.5f, eye);
    for (int j = 0; j < last; j++) { at[j] = on * ONE_STEP * (f32)(j - first); lacks[j] = 0.0f; }
    if (bshot.large > 0.0f && !bshot.won) one_shows(body, at, last, high, lacks);
    for (int j = 0; j < last; j++) {
        f32 e[4] = { eye[0], eye[1], eye[2], eye[3] };
        const f32 off = (f32)(j - first);
        one_turn(e, raw + 3, turned, at[j]);
        one_wrong(raw, e, at[j], me, w);
        bad[j] = fmaxf(w[0] < 0.3f ? 0.0f : w[0], fmaxf(w[1] < 0.45f ? 0.0f : 2.0f * w[1], w[2] <= fmaxf(was[2], VIEW_FINE) ? 0.0f : w[2]));
        bad[j] += (rim_post(e, raw + 3) ? 0.8f : 0.0f) + 0.08f * fmaxf(0.0f, off - 16.0f - 2.0f * one_long);           /* (XD goes to 78 degrees; with a large one to 60, a long one to 90) */
        if (!bshot.won) bad[j] += mild * ((bshot.large - one_long) * 0.12f * fmaxf(0.0f, off - 12.0f) + bshot.large * ONE_SHOWS * lacks[j]);
        bad[j] += fmaxf(0.0f, w[3] - 0.1f * (1.0f - bshot.large)) + 0.2f * w[4] + 0.6f * little * fmaxf(0.0f, fabsf(at[j] - him) - 0.3f);
    }
    /* where its swing goes with the least turn; a shorter one costs as much as turning it by what it lacks */
    f32 best = 1e9f, from = side, until = end;
    for (int n = (int)(fabsf(way) / ONE_STEP + 0.999f), m = n, back = 0; m >= 0; back = roams && !back && m, m -= !back) {
        const f32 ahead = m == n ? way : way < 0.0f ? -ONE_STEP * (f32)m : ONE_STEP * (f32)m, go = back ? -ahead : ahead;      /* (back: the same way round the other way) */
        for (int j = 0; j < last; j++) {                    /* (j: the lowest of the sides it passes) */
            const f32 lo = on * at[j], begin = go < 0.0f ? lo - go : lo, off = fabsf(begin + 0.5f * go - mine);
            f32 worst = 0.0f;
            if (j + m >= last) break;
            for (int k = j; k <= j + m; k++) worst = fmaxf(worst, bad[k]);
            const f32 cost = off + (roams ? 2.0f : 0.8f) * (fabsf(way) - fabsf(go)) + 3.0f * worst + (back ? 0.02f : 0.0f);
            if (cost < best) { best = cost; from = on * begin; until = on * (begin + go); }
        }
    }
    one_big = one_long = 0.0f;
    bshot.turned = 1;
    bshot.round[0] = side; bshot.round[1] = end - side; bshot.round[2] = from; bshot.round[3] = until - from;
    for (int j = 0; j < 5 && bshot.large > 0.0f; j++) {              /* as far as it needs on all of its way */
        f32 e[4] = { eye[0], eye[1], eye[2], eye[3] }, mid[2];
        one_turn(e, raw + 3, turned, from + 0.25f * (f32)j * (until - from));
        const f32 far = one_stands(raw, body, 0.0f, e, &e[3], mid);
        bshot.far = fmaxf(bshot.far, far * tanf(0.00872664626f * e[3]) / ONE_LENS);     /* (with that lens: the game's may still be the last view's now) */
        for (int k = 0; k < 2; k++) one_mid[k] += 0.2f * mid[k];
    }
    if (bshot.won) one_tight(raw, me, turned);
    if (shot_logs()) colo_log("battle view: one from %.0f to %.0f of its front, not %.0f to %.0f (trainers %.2f, face %.2f; large %.2f: %.0f away, %.0f high%s)\n", (double)(57.29578f * from), (double)(57.29578f * until),
                              (double)(57.29578f * side), (double)(57.29578f * end), (double)was[0], (double)was[1], (double)bshot.large, (double)bshot.far, (double)bshot.waist, bshot.faints ? "; a faint" : bshot.won ? "; the winner" : "");
}
/* The game's eye in a view of one alone; 1 if it is moved */
static int one_eye(f32* raw, int cut)
{
    extern int colo_camera_17(void);
    if ((bshot.n != 1 && !bshot.won) || bshot.scale > 0.0f || bshot.res || bshot.past || bshot.flows || !colo_camera_17()) return 0;
    if (cut) { one_look(raw); bshot.begun = colo_retrace_count(); }
    if (bshot.won) raw[6] = atanf(bshot.tight * tanf(0.00872664626f * raw[6])) / 0.00872664626f;
    if (bshot.turned) {
        const f32 turned = rdf32(bshot.who[0] + 0x28), side = bshot.round[0] + remainderf(one_side(raw, raw + 3, turned) - bshot.round[0], 6.28318531f), way = bshot.round[1];
        const f32 on = one_roams() ? fminf(1.0f, ((f32)(colo_retrace_count() - bshot.begun) + one_later) / ROAM_TIME) * bshot.round[3] : fabsf(way) > 0.03f ? fminf(1.0f, fmaxf(0.0f, (side - bshot.round[0]) / way)) * bshot.round[3] : side - bshot.round[0];
        one_turn(raw, raw + 3, turned, bshot.round[2] + on);
        one_stands(raw, NULL, bshot.far, raw, raw + 6, NULL);
        if (!bshot.won) one_aside(raw, raw + 3, one_mid);
    }
    if (bshot.won) { f32 d[3], r[3], u[3]; one_middle(raw, raw + 3, d, r, u); }
    return bshot.turned || bshot.won;
}

/* ---- the last view of a battle ----
 * The game ends on one of its waiting views, whichever comes: of 65 battles a third ended on the loser, or on a back, a leg or a dot in the field. Once it is known who has
 * won (host/xd/online.c), it is one of the two that show one alone: a Pokemon of theirs that still stands, and they beside it, the whole of them or at least
 * from the waist up. It is turned for that like any other of those, and stands back or looks up as far as both need. Not where a giant is out, nor
 * where they have nobody left on the field; nor in the story, whose battles go on with what the trainer says. */
#ifndef BATTLE_WON
extern int colo_online_won(void);
#define BATTLE_WON colo_online_won()
#endif
/* the sequence of that Pokemon, 0: the battle goes on (or: as the game has it). begins: the view begins now; else only if it has not yet */
gptr colo_closing_view(int begins)
{
    static int begun;
    const int side = colo_camera_17() ? BATTLE_WON : -1;
    if (side < 0) { begun = 0; return 0; }
    if ((begun && !begins) || colo_dynamax_giant_height() > 0.0f) return 0;
    for (int k = 0; k < 12; k++) {
        const gptr seq = k % 3 ? rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)) : 0, model = seq && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0;
        const gptr trainer = rd32(0x80478170u + 16 * (k / 3));
        if (!model || !rd8(seq + 6) || (rdf32(model + 0x18) > 0.0f) != side || !trainer || rd32(trainer + 8) != 1 || !rd32(trainer + 0x94) || !rd8(trainer + 6)) continue;
        begun = 1;
        return seq;
    }
    return 0;
}
/* the view of that Pokemon has begun: its trainer is to be in it */
void colo_battle_shot_won(void)
{
    for (int k = 0; k < 12 && bshot.n == 1; k++) {
        const gptr seq = k % 3 ? rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)) : 0, trainer = rd32(0x80478170u + 16 * (k / 3));
        if (!seq || !trainer || rd32(seq + 8) != 1 || rd32(seq + 0x94) != bshot.who[0]) continue;
        colo_battle_shot_with(rd32(trainer + 0x94));
        bshot.won = 1;
    }
}
