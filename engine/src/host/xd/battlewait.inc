/* The views while the players choose (included by battleshot.inc; patches/series-xd/963-xd-waiting-views.patch).
 *
 * They follow each other every three or four seconds for as long as a choice takes: here up to a minute, so they are what is seen most. XD's have a path, an
 * aim and a lens for Pokemon ten units high and ask nothing about who is out:
 *  - Past a Pokemon (battleCamera.cpp, patterns 5 to 9): moved to where he hides nobody (battleview.inc), he was wholly out of the picture and the one beyond a dot over bare
 *    ground. Such a view is right only if one of the near side reads as himself in it (his head, or half of him), his trainer does not stand
 *    before the lens, the one beyond is large enough to be known, and no edge of the floor lies before the lens. The lens closes for that, and the same
 *    view past the other side is looked at too. With nobody of the near side in it, it is a view of the far side, and that has to be large. If none is right,
 *    the view is one of the two of one alone.
 *  - Of the whole field (0 to 4): the lens closes on those who are out, and on the trainers too as long as the Pokemon do not get small by it. A trainer nearer to the lens than
 *    its own Pokemon does not belong in it: the view comes round the field by the least that puts it beside or behind them.
 *  - Nobody out, or nobody on one side (colo_wait_one): the trainers from the front, by turns; or the one who has to choose and the Pokemon that stands.
 * COLO_WAIT_VIEWS=0: as before. */
#define WAIT_FAR 0.17f       /* the least height, of the picture's, of the one beyond in a view past a Pokemon */
#define WAIT_ONE 0.33f       /* the same in a view of one side: of one alone, */
#define WAIT_TWO 0.22f       /* and of the larger of two */
#define WAIT_BOTH 0.09f      /* the least of any beyond, in either */
#define WAIT_LITTLE (view.two ? 0.042f : 0.06f)      /* the least of the smallest in a wide view, */
#define WAIT_LARGE 0.125f    /* and of the largest */
enum { WAIT_STEPS = 8, WAIT_OUT = 8, WAIT_ALL = WAIT_STEPS + 2 * WAIT_OUT + 1, WAIT_LEAST = 3, WAIT_OPENS = 5, WAIT_MOST = 48 };
int colo_wait_views(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_WAIT_VIEWS"); on = (!e || strcmp(e, "0")) && colo_camera_17(); }
    return on;
}
static const f32 wait_open[WAIT_OPENS] = { 1.0f, 0.78f, 0.6f, 0.47f, 0.36f };     /* (the lens' tangent, of the game's) */
static struct {
    f32 t[3], a[3], b[3], lens, was[2][WAIT_OPENS][WAIT_ALL], men[2][WAIT_OPENS][WAIT_ALL];
    u32 side[2];              /* the Pokemon of the side the game looks at, and of the other (bits of view.who) */
    int spent;
    struct { f32 x, z, r, top; } at[VIEW_WHO];
} waits;
/* that view, or the same past the other side: where it is, whom it is about */
static void wait_side(int turn, f32* t)
{
    const f32 m = turn ? -1.0f : 1.0f;
    for (int k = 0; k < 3; k++) { const f32 s = k ? 1.0f : m; t[k] = s * waits.t[k]; track.a[k] = s * waits.a[k]; track.way[k] = s * (waits.b[k] - waits.a[k]); track.off[k] = 0.0f; }
    bshot.past = 0;
    for (int i = 0; i < bshot.n; i++) for (int j = 0; j < view.n; j++) if (view.who[j].model == bshot.who[i] && waits.side[!turn] >> j & 1) bshot.past |= 1u << i;
}
static void wait_measure(void)
{
    for (int i = 0; i < view.n; i++) {
        const Hull* h = view.who[i].h;
        f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        for (u32 k = 0; k < h->n; k++) if (!h->limb[k] || h->head[h->from[k]]) for (int j = 0; j < 3; j++) { lo[j] = fminf(lo[j], h->world[k][j]); hi[j] = fmaxf(hi[j], h->world[k][j]); }
        waits.at[i].x = 0.5f * (lo[0] + hi[0]); waits.at[i].z = 0.5f * (lo[2] + hi[2]);
        waits.at[i].r = 0.25f * (hi[0] - lo[0] + hi[2] - lo[2]); waits.at[i].top = hi[1] - fminf(lo[1], view.who[i].feet[1]);
    }
}
/* Whether it can be right from there at all, by upright cylinders: saves the look at it from most places */
static int wait_may(const f32* t, f32 lens, const f32* eye, u32 far, u32 past)
{
    const f32 dx = t[0] - eye[0], dz = t[2] - eye[2], n = fmaxf(1e-3f, hypotf(dx, dz));
    f32 x[VIEW_WHO], w[VIEW_WHO], lo = 1e9f, hi = -1e9f, size = 0.0f, half = 1.3333f * lens;
    int in = 0, tip = 0, two = 0;
    for (int i = 0; i < view.n; i++) {
        const f32 qx = waits.at[i].x - eye[0], qz = waits.at[i].z - eye[2], z = (qx * dx + qz * dz) / n;
        x[i] = 99.0f; w[i] = 0.0f;
        if (z > waits.at[i].r + 1.0f) { x[i] = (qx * dz - qz * dx) / (n * z); w[i] = waits.at[i].r / z; }
        if (!(far >> i & 1)) continue;
        if (x[i] > 9.0f) return 0;
        two++; lo = fminf(lo, x[i] - w[i]); hi = fmaxf(hi, x[i] + w[i]); size = fmaxf(size, fmaxf(waits.at[i].top, 1.2f * waits.at[i].r) / (2.0f * z));
    }
    half = fmaxf(half, 0.6f * (hi - lo));
    const f32 mid = fminf(fmaxf(0.0f, hi - 0.84f * half), lo + 0.84f * half);
    size *= 1.3333f / half;
    for (int i = 0; i < view.n; i++) {
        if (far >> i & 1) continue;
        const f32 off = fabsf(x[i] - mid);
        if (view.who[i].trainer) { if (view.who[i].feet[0] * t[0] <= 0.0f && off - w[i] < 1.08f * half) return 0; }
        else if (past >> i & 1) { in |= off < half; tip |= off - w[i] < half; }
    }
    return in ? size > 0.8f * WAIT_FAR : !tip && size > 0.8f * (two > 1 ? WAIT_TWO : WAIT_ONE);
}
/* What else is wrong with a view past somebody, after view_wrong (under VIEW_FINE: nothing) */
static f32 wait_tells(const f32* t, u32 far, u32 past)
{
    f32 large = 0.0f, small = 9.0f, reads = 0.0f, man = 0.0f, hid = 0.0f, whole = 1.0f;
    int out = 1, two = 0;
    for (int i = 0; i < view.n; i++) {
        const ViewBody* v = &view.who[i];
        if (far >> i & 1) { two++; large = fmaxf(large, v->tall); small = fminf(small, v->tall); hid = fmaxf(hid, v->hid); whole = fminf(whole, v->inside); }
        else if (past >> i & 1) {
            if (v->shown < 0.003f) continue;
            out = 0;
            reads = fmaxf(reads, fminf(v->shown / 0.02f, fmaxf(v->face / 0.6f, v->inside / 0.5f)));
        } else if (v->trainer && v->feet[0] * t[0] <= 0.0f) man = fmaxf(man, v->shown);
    }
    const f32 least = !out ? WAIT_FAR : two > 1 ? WAIT_TWO : WAIT_ONE;
    return VIEW_FINE * fmaxf(fmaxf(fmaxf(least / fmaxf(0.01f, large), WAIT_BOTH / fmaxf(0.01f, small)), out ? 0.0f : 1.0f / fmaxf(0.05f, reads)), fmaxf(man / 0.002f, fmaxf(hid / 0.4f, (1.0f - whole) / 0.06f)));
}
/* How much of one of them something hides that hangs there or stands higher than a fence (rim_hung): the worst one's share, his head for more than half of it. Thin things
 * take little of the picture and yet can lie right across a face */
static f32 hung_hides(const f32* eye)
{
    const HungBox* box;
    const int boxes = hung_here(&box);
    f32 most = 0.0f;
    for (int i = 0; i < view.n && boxes; i++) {
        const Hull* h = view.who[i].h;
        const f32 floor = view.who[0].feet[1], from[3] = { eye[0], eye[1] - floor, eye[2] };
        int all = 0, hid = 0, head = 0, face = 0;
        if (view.who[i].trainer) continue;
        for (u32 k = 0; k < h->n; k += 1 + h->n / 96) {
            const int on = h->head[h->from[k]];
            if (h->limb[k] && !on) continue;
            const f32 way[3] = { h->world[k][0] - eye[0], h->world[k][1] - eye[1], h->world[k][2] - eye[2] };
            int no = 0;
            for (int j = 0; j < boxes && !no; j++) no = hung_meets(box + j, from, way) < 0.97f;
            all++; hid += no; head += on; face += on && no;
        }
        if (all) most = fmaxf(most, fmaxf((f32)hid / all, head ? 0.6f * (f32)face / head : 0.0f));
    }
    return most;
}
#define HUNG_HIDES 0.25f     /* (so much of one is not right) */
/* how far from the lens the near side of the nearest Pokemon in the picture is */
static f32 hung_until(const f32* v)
{
    f32 d[3], n = 0.0f, near = 1e9f;
    for (int k = 0; k < 3; k++) { d[k] = v[k + 3] - v[k]; n += d[k] * d[k]; }
    for (int i = 0; i < view.n; i++) {
        f32 lo[3], hi[3], deep = 0.0f;
        if (view.who[i].trainer || !colo_model_box(view.who[i].model, lo, hi)) continue;
        for (int k = 0; k < 3; k++) deep += (0.5f * (lo[k] + hi[k]) - v[k]) * d[k] / sqrtf(n);
        const f32 half = 0.5f * fmaxf(hi[0] - lo[0], hi[2] - lo[2]);
        if (deep > half) near = fminf(near, deep - half);
    }
    return near < 1e9f ? near : 60.0f;
}
/* 1 and more: what hangs there takes too much of that view, or somebody in it */
static f32 hung_wrong(const f32* v)
{
    const HungBox* box;
    if (!hung_here(&box)) return 0.0f;
    return fmaxf(hung_before(v, view.who[0].feet[1], hung_until(v)) / (2.0f * RIM_MOST), hung_hides(v) / HUNG_HIDES);
}
static f32 wait_wrong(int turn, int open, int i)
{
    f32* was = &waits.was[turn][open][i];
    if (*was >= 0.0f) return *was;
    const u32 far = waits.side[turn], past = waits.side[!turn];
    const f32 s = ((f32)i - WAIT_OUT) / WAIT_STEPS, lens = waits.lens * wait_open[open];
    f32 t[3], eye[3];
    wait_side(turn, t);
    for (int k = 0; k < 3; k++) eye[k] = track.a[k] + s * track.way[k];
    *was = 3.0f;
    if (eye[1] < 0.5f || waits.spent >= WAIT_MOST || rim_beyond(eye) || !wait_may(t, lens, eye, far, past)) return *was;
    waits.spent++;
    f32 wrong = track_wrong(t, lens, s, far, past, &waits.men[turn][open][i]);
    if (wrong < VIEW_FINE) wrong = fmaxf(wrong, wait_tells(t, far, past));
    for (int j = 0; j < view.n && wrong < VIEW_FINE; j++) if (far >> j & 1) wrong = fmaxf(wrong, VIEW_FINE * rim_share(track_v, view.who[j].feet) / RIM_MOST);
    if (wrong < VIEW_FINE) wrong = fmaxf(wrong, VIEW_FINE * rim_before(track_v, view.who[0].feet[1], 0.0f, 60.0f, 26.0f) / RIM_MOST);
    if (wrong < VIEW_FINE) wrong = fmaxf(wrong, VIEW_FINE * hung_wrong(track_v));
    return *was = wrong;
}
/* how long a search took, for the view log */
static double wait_clock(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return 1e3 * (double)t.tv_sec + 1e-6 * (double)t.tv_nsec; }
/* The same for this thread's own work: on a busy machine the first also counts the time others had. */
static double wait_work(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return 1e3 * (double)t.tv_sec + 1e-6 * (double)t.tv_nsec; }
/* The game begins a view past a Pokemon (colo_battle_track); 0: there is none that is right */
static int wait_track_on(gptr aim, gptr start, gptr end, f32 fov)
{
    int turn = 0, open = 0, best = -1, most = 0;
    f32 t[3];
    track.on = 0;
    waits.spent = 0;
    view_gather();
    for (int k = 0; k < 3; k++) { waits.t[k] = rdf32(aim + 4 * k); waits.a[k] = rdf32(start + 4 * k); waits.b[k] = rdf32(end + 4 * k); }
    waits.lens = tanf(0.00872664626f * fov);
    waits.side[0] = waits.side[1] = 0;
    for (int i = 0; i < view.n; i++) if (!view.who[i].trainer) waits.side[view.who[i].feet[0] * waits.t[0] <= 0.0f] |= 1u << i;
    if (!waits.side[0] || !waits.side[1]) return 0;
    wait_measure();
    for (int i = 0; i < view.n; i++) if (waits.side[0] >> i & 1) waits.t[1] = fmaxf(waits.t[1], 0.42f * waits.at[i].top);     /* (at his middle: XD's 0 leaves the lower half to the ground) */
    colo_battle_shot(0, -1.0f, 0);
    for (int i = 0; i < view.n; i++) if (!view.who[i].trainer && bshot.n < 4) colo_battle_shot_with(view.who[i].model);
    for (int j = 0; j < 2 * WAIT_OPENS; j++) for (int i = 0; i < WAIT_ALL; i++) { waits.was[j / WAIT_OPENS][j % WAIT_OPENS][i] = -1.0f; waits.men[j / WAIT_OPENS][j % WAIT_OPENS][i] = 0.0f; }
    /* On its own path, else on the line it lies on; past this side, else past the other; with as much of the lens as goes; and before all that where
     * no trainer looks out from behind a Pokemon */
    track_step = 3;
    for (int c = 0; c < 8 * WAIT_OPENS && best < 0; c++) {
        const int calm = c >= 4 * WAIT_OPENS, wide = c / (2 * WAIT_OPENS) & 1, lo = wide ? 0 : WAIT_OUT, hi = wide ? WAIT_ALL - 1 : WAIT_OUT + WAIT_STEPS;
        f32 score = -1e9f;
        turn = c / WAIT_OPENS & 1; open = c % WAIT_OPENS;
        for (int i = lo; i <= hi;) {
            int n = 0;
            while (i + n <= hi && n <= WAIT_STEPS && wait_wrong(turn, open, i + n) < VIEW_FINE && (calm || waits.men[turn][open][i + n] < 0.6f)) n++;
            for (int k = WAIT_LEAST + 1; k <= n; k++) for (int j = 0; j + k <= n; j++) {
                const f32 mid = (f32)(i + j) + 0.5f * (f32)(k - 1) - (f32)WAIT_OUT - 0.5f * (f32)WAIT_STEPS, q = (f32)k - 0.7f * fabsf(mid);
                if (q > score) { score = q; best = i + j; most = k; }
            }
            i += n + 1;
        }
    }
    track_step = 1;
    if (best < 0) {
        if (shot_logs()) colo_log("battle view: none past a Pokemon is right (%d looked at)\n", waits.spent);
        colo_battle_shot(0, -1.0f, 0);
        return 0;
    }
    wait_side(turn, t);
    for (int k = 0; k < 3; k++) { wrf32(aim + 4 * k, t[k]); wrf32(start + 4 * k, track.a[k]); wrf32(end + 4 * k, track.a[k] + track.way[k]); }
    track.from = ((f32)best - WAIT_OUT) / WAIT_STEPS; track.until = ((f32)(best + most - 1) - WAIT_OUT) / WAIT_STEPS;
    track.open = wait_open[open];
    track.on = open || track.from != 0.0f || track.until != 1.0f;
    track_aside(t, waits.lens * track.open, track.from, track.until, waits.side[turn], waits.side[!turn]);
    if (shot_logs()) colo_log("battle view: past a Pokemon, %.2f to %.2f of its path, the lens to %.2f%s (%d looked at)\n", (double)track.from, (double)track.until, (double)track.open, turn ? ", past the other side" : "", waits.spent);
    return 1;
}

static int wait_track(gptr aim, gptr start, gptr end, f32 fov)
{
    const double from = shot_logs() ? wait_clock() : 0.0, work = shot_logs() ? wait_work() : 0.0;
    const int on = wait_track_on(aim, start, end, fov);
    if (shot_logs()) colo_log("battle view: one past a Pokemon looked for in %.2f ms, %.2f of them its own work\n", wait_clock() - from, wait_work() - work);
    return on;
}

/* ---- the whole field ---- */
int colo_trainer_behind(void);       /* (modelpose.inc) */
/* A trainer (of these: bits of view.who) stands wrong in the picture from this eye (r, u, d: right, up, back; t: the tangent of its lens): nearer than a Pokemon, its own or not, and not
 * clear of all of it by a fortieth of the picture's width, or right under it; between its two and nearer than both; or nearer than the nearest of its own by more than this share of the
 * way (`most`) */
static int view_man_wrong(const f32* eye, const f32* r, const f32* u, const f32* d, f32 t, u32 men, f32 most)
{
    f32 e[VIEW_WHO][4], off[VIEW_WHO];
    int in[VIEW_WHO];
    if (!colo_trainer_behind()) return 0;
    for (int i = 0; i < view.n; i++) { off[i] = hypotf(view.who[i].feet[0] - eye[0], view.who[i].feet[2] - eye[2]); in[i] = -1; }
    for (int i = 0; i < view.n; i++) {
        f32 near = 1e9f, side[2] = { 1e9f, -1e9f };
        int own = 0;
        if (!view.who[i].trainer || !(men >> i & 1)) continue;
        for (int q = -1; q < view.n; q++) {      /* (the trainer first) */
            const int k = q < 0 ? i : q, his = q >= 0 && view.who[k].own == i;
            if (q >= 0 && (view.who[k].trainer || (!his && off[i] > off[k] - 2.0f))) continue;
            if (in[k] < 0) in[k] = colo_model_edges(view.who[k].model, view.who[k].feet, eye, r, u, d, 1.0f, e[k]) && e[k][0] > -1.3333f * t && -e[k][1] < 1.3333f * t && e[k][2] > -t && -e[k][3] < t;
            if (q < 0) { if (!in[i]) break; continue; }
            if (!in[k]) continue;
            if (his) { const f32 x = 0.5f * (e[k][0] - e[k][1]); near = fminf(near, off[k]); side[0] = fminf(side[0], x); side[1] = fmaxf(side[1], x); own++; }
            if (off[i] > off[k] - 2.0f) continue;                /* (the trainer is behind it) */
            if (fmaxf(-e[i][1] - e[k][0], -e[k][1] - e[i][0]) < 0.0667f * t && -e[i][3] < e[k][2] && -e[k][3] - e[i][2] < 1.5f * (e[i][2] + e[i][3])) return 1;
        }
        const f32 x = in[i] > 0 ? 0.5f * (e[i][0] - e[i][1]) : 0.0f;
        if (own && off[i] < near && (1.0f - off[i] / near > most || (own > 1 && x > side[0] && x < side[1]))) return 1;
    }
    return 0;
}
static void wide_round(const f32* eye, f32 by, f32* to)
{
    const f32 c = cosf(by), s = sinf(by);
    to[0] = c * eye[0] - s * eye[2]; to[1] = eye[1]; to[2] = s * eye[0] + c * eye[2];
}
/* The share of a wide view that is taken by what stands between the near side of the nearest of them and his middle. A wall behind which an eye stands is
 * left out of the picture only as far as that near side (colo_arena_near): the fence of 101 runs right behind a very large one, and was drawn before him */
static f32 wide_before(const f32* v)
{
    f32 d[3], n = 0.0f, from = 1e9f, until = 0.0f;
    for (int k = 0; k < 3; k++) { d[k] = v[k + 3] - v[k]; n += d[k] * d[k]; }
    for (int i = 0; i < view.n; i++) {
        f32 lo[3], hi[3], deep = 0.0f;
        if (view.who[i].trainer || !colo_model_box(view.who[i].model, lo, hi)) continue;
        for (int k = 0; k < 3; k++) deep += (0.5f * (lo[k] + hi[k]) - v[k]) * d[k] / sqrtf(n);
        const f32 near = deep - 0.6f * fmaxf(hi[0] - lo[0], hi[2] - lo[2]);      /* (half of him, and a fifth of that: he moves) */
        if (near < from) { from = near; until = deep; }
    }
    return rim_before(v, view.who[0].feet[1], fmaxf(0.0f, from), until, 34.0f);      /* (as high as that fence is) */
}
/* How it is framed from these three places of its way, with the trainers or without: its aim, its lens (a tangent). A trainer who stands nearer to the lens than
 * the first of its own Pokemon, and in a view without them both, is wholly out of it. least, large: the smallest Pokemon in it and
 * the largest, of the picture's height. quick: only from the middle one, and only how large they are. 0: not right */
static int wide_fits(f32 way[3][3], int men, int quick, f32* aim, f32* lens, f32* least, f32* large)
{
    f32 out[4], edge[3][VIEW_WHO][4], d[3], r[3], u[3], t = 0.0f, at[3] = { 0.0f, 0.0f, 0.0f };
    const f32 top = view.two ? 0.25f : 0.50f;
    const int first = quick, last = quick ? 1 : 2, passes = quick ? 2 : 3;
    u32 all = 0, held = 0;
    for (int i = 0; i < view.n; i++) {
        const ViewBody* v = &view.who[i];
        int behind = 1;
        for (int j = 0; j < 3 && v->trainer; j++) {
            f32 near = 1e9f;
            for (int k = 0; k < view.n; k++) if (!view.who[k].trainer && view.who[k].own == i) near = fminf(near, hypotf(view.who[k].feet[0] - way[j][0], view.who[k].feet[2] - way[j][2]));
            behind &= near > 1e8f || hypotf(v->feet[0] - way[j][0], v->feet[2] - way[j][2]) > near;
        }
        if (v->trainer ? men && behind : 1) held |= 1u << i;
    }
    for (int pass = 0; pass < passes; pass++) {      /* (from the field's middle, then from the middle of those who are to be in it) */
        for (int k = 0; k < 4; k++) out[k] = -9.0f;
        for (int j = first; j <= last; j++) {
            f32 n = 0.0f;
            for (int k = 0; k < 3; k++) { d[k] = way[j][k] - at[k]; n += d[k] * d[k]; }
            for (int k = 0; k < 3; k++) d[k] /= sqrtf(n);
            shot_axes(d, r, u);
            for (int i = 0; i < view.n; i++) {
                const ViewBody* v = &view.who[i];
                f32* e = edge[j][i];
                if (!colo_model_edges(v->model, v->feet, way[j], r, u, d, 0.3f, e)) return 0;
                if (!v->trainer) all |= 1u << i;
                if (!(held >> i & 1)) continue;
                for (int k = 0; k < 4; k++) out[k] = fmaxf(out[k], fminf(3.0f, e[k]));
            }
        }
        if (!all) return 0;
        const f32 tall = out[2] + out[3];
        t = fmaxf(0.16f, fmaxf(0.5f * (out[0] + out[1]) / 1.09f, tall / (top + 0.92f)));
        if (pass == passes - 1) break;
        const f32 x = 0.5f * (out[0] - out[1]), y = fmaxf(0.5f * (out[2] - out[3]) + (view.two ? 0.14f * t : 0.0f), out[2] - top * t);
        f32 far = 0.0f;
        for (int k = 0; k < 3; k++) { d[k] = way[1][k] - at[k]; far += d[k] * d[k]; }
        far = sqrtf(far);
        for (int k = 0; k < 3; k++) d[k] /= far;
        shot_axes(d, r, u);
        for (int k = 0; k < 3; k++) at[k] += far * (x * r[k] + y * u[k]);
    }
    t = fmaxf(t, fmaxf(fmaxf(out[0], out[1]) / 1.12f, fmaxf(out[2] / (top + 0.03f), out[3] / 0.95f)));
    if (t > 0.65f) return 0;
    *least = *large = 9.0f;
    for (int j = first; j <= last; j++) {
        static const f32 middle[3];
        f32 v7[7], n = 0.0f, most = 0.0f;
        for (int k = 0; k < 3; k++) { v7[k] = way[j][k]; v7[k + 3] = at[k]; d[k] = way[j][k] - at[k]; n += d[k] * d[k]; }
        for (int k = 0; k < 3; k++) d[k] /= sqrtf(n);
        v7[6] = t;
        shot_axes(d, r, u);
        if (view_man_wrong(way[j], r, u, d, t, held, 1.0f)) return 0;        /* (with one of two left, that one had the trainer right at its shoulder) */
        for (int i = 0; i < view.n; i++) {
            const f32* e = edge[j][i];
            if (!view.who[i].trainer) { const f32 size = fmaxf(e[2] + e[3], 0.6f * (e[0] + e[1])) / (2.0f * t); *least = fminf(*least, size); most = fmaxf(most, size); }
            else if (!(held >> i & 1) && -e[1] < 1.3333f * t && e[0] > -1.3333f * t && e[2] > -t) return 0;
        }
        *large = fminf(*large, most);
        if (!quick && colo_arena_reach(at, d, view.who[0].feet[1], sqrtf(n)) < 0.95f * sqrtf(n)) return 0;     /* (a wall: it would be moved in, past those nearest to it) */
        if (!quick && (view_wrong(way[j], d, t, all, 0, 1) >= VIEW_FINE || rim_share(v7, middle) > RIM_MOST || rim_before(v7, view.who[0].feet[1], 0.0f, 60.0f, 26.0f) > 2.0f * RIM_MOST || wide_before(v7) > 2.0f * RIM_MOST || hung_wrong(v7) >= 1.0f)) return 0;
    }
    memcpy(aim, at, sizeof at);
    *lens = t;
    return 1;
}
/* how much nearer it has to be to stand inside the walls, or where the ground it sees is */
static f32 wide_room(f32 way[3][3])
{
    const f32 at[3] = { 0.0f, view.who[0].feet[1] + 8.0f, 0.0f };
    f32 in = 1.0f;
    for (int j = 0; j < 3; j++) {
        f32 d[3], n = 0.0f;
        for (int k = 0; k < 3; k++) { d[k] = way[j][k] - at[k]; n += d[k] * d[k]; }
        n = sqrtf(n);
        for (int k = 0; k < 3; k++) d[k] /= n;
        in = fminf(in, colo_arena_reach(at, d, view.who[0].feet[1], n) / n);
        const HungBox* box;
        const f32 from[3] = { 0.0f, 8.0f, 0.0f }, to[3] = { way[j][0], way[j][1] - view.who[0].feet[1] - 8.0f, way[j][2] };
        for (int i = hung_here(&box) - 1; i >= 0; i--) {            /* (before what hangs there, not in it or behind it) */
            const f32 s = hung_meets(box + i, from, to);
            if (s < 1.0f + 8.0f / n) in = fminf(in, s - 8.0f / n);
        }
    }
    return in > 0.97f ? 1.0f : in;
}
/* The game begins a wide view: from a to b, at the field's middle. 0: it takes another. */
static int wait_field_on(gptr aim, gptr start, gptr end, gptr fov)
{
    f32 a[3], b[3], way[3][3], t[3], lens, least, large;
    struct { f32 way[3][3], t[3], lens, least, worth; int men; } it = { .worth = 0.0f };
    static u32 tick;
    static int again;
    int out = 0;
    if (!colo_wait_views() || colo_dynamax_giant_height() > 0.0f) return 1;
    if (tick != colo_retrace_count()) { tick = colo_retrace_count(); again = 0; }
    view_gather();
    for (int i = 0; i < view.n; i++) out += !view.who[i].trainer;
    if (!out || again++ > 5) return 1;                       /* (nobody to be framed, as before a battle's first ones are out; or nothing else goes either) */
    for (int k = 0; k < 3; k++) { a[k] = rdf32(start + 4 * k); b[k] = rdf32(end + 4 * k); }
    const f32 x = 0.5f * (a[0] + b[0]);
    for (int j = 0; j < 24 && it.worth <= 0.0f; j++) {      /* (from an end of the field toward its side, 3 degrees at a time; from the side either way) */
        const f32 by = 0.0523598776f * (fabsf(x) < 1.0f ? (f32)(j & 1 ? -(j + 1) / 2 : j / 2) : x < 0.0f ? -(f32)j : (f32)j);
        int may[2] = { 0, 0 };
        f32 in = 1.0f;
        for (int c = 0; c < 3; c++) {                       /* with the trainers, without; and without on half of its way; nearer where a wall is before it */
            const f32 go = c < 2 ? 0.0f : 0.25f;
            f32 e[2][3];
            for (int k = 0; k < 3; k++) { e[0][k] = a[k] + go * (b[k] - a[k]); e[1][k] = b[k] + go * (a[k] - b[k]); }
            wide_round(e[0], by, way[0]); wide_round(e[1], by, way[2]);
            for (int k = 0; k < 3; k++) way[1][k] = 0.5f * (way[0][k] + way[2][k]);
            if (!c) in = wide_room(way);
            if (in < 0.45f) break;
            for (int i = 0; i < 9; i++) way[i / 3][i % 3] *= i % 3 == 1 ? fmaxf(in, 0.7f) : in;
            if (c < 2) may[c] = wide_fits(way, !c, 1, t, &lens, &least, &large) && least > 0.85f * WAIT_LITTLE && large > 0.85f * WAIT_LARGE;
            if (!may[c < 2 ? c : 1] || !wide_fits(way, !c, 0, t, &lens, &least, &large) || least < WAIT_LITTLE || large < WAIT_LARGE) continue;
            const f32 worth = fminf(least, 0.2f) * (c ? 1.0f : 1.35f);
            if (worth <= it.worth) continue;
            memcpy(it.way, way, sizeof way); memcpy(it.t, t, sizeof t);
            it.lens = lens; it.least = least; it.worth = worth; it.men = !c;
        }
        if (it.worth <= 0.0f) continue;
        for (int k = 0; k < 3; k++) { wrf32(aim + 4 * k, it.t[k]); wrf32(start + 4 * k, it.way[0][k]); wrf32(end + 4 * k, it.way[2][k]); }
        wrf32(fov, 114.59156f * atanf(it.lens));
        if (shot_logs()) colo_log("battle view: the field, round by %.0f degrees, a lens of %.0f, %s trainers, the smallest %.2f of the picture's height\n", (double)(57.29578f * by), (double)(114.59156f * atanf(it.lens)), it.men ? "with the" : "without", (double)it.least);
        return 1;
    }
    if (shot_logs()) colo_log("battle view: none of the field is right\n");
    colo_battle_shot(0, -1.0f, 0);
    return 0;
}

int colo_wait_field(gptr aim, gptr start, gptr end, gptr fov)
{
    const double from = shot_logs() ? wait_clock() : 0.0, work = shot_logs() ? wait_work() : 0.0;
    const int on = wait_field_on(aim, start, end, fov);
    if (shot_logs()) colo_log("battle view: a wide one looked for in %.2f ms, %.2f of them its own work\n", wait_clock() - from, wait_work() - work);
    return on;
}

/* ---- nobody there ----
 * The sequence of the one whom a waiting view is to be about alone, a Pokemon or a trainer; 0: any of the game's views. seq: whose turn the game thinks
 * it is; refused: how many patterns were not right, two and it is one alone */
gptr colo_wait_one(gptr seq, int refused)
{
    static int next;
    gptr man[2] = { 0, 0 }, one[2] = { 0, 0 };
    if (!colo_wait_views() || colo_dynamax_giant_height() > 0.0f) return 0;
    for (int k = 0; k < 12; k++) {
        const gptr s = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)), model = s && rd32(s + 8) == 1 ? rd32(s + 0x94) : 0;
        if (!model || !rd8(s + 6)) continue;
        const int side = rdf32(model + 0x18) < 0.0f;
        if (k % 3 == 0) { if (!man[side]) man[side] = s; }
        else if (!one[side] || s == seq) one[side] = s;
    }
    if (one[0] && one[1]) return refused < 2 ? 0 : seq == one[1] ? one[1] : one[0];
    next ^= 1;
    if (!one[0] && !one[1]) return man[next] ? man[next] : man[!next];
    const int empty = one[0] ? 1 : 0;
    return next && man[empty] ? man[empty] : one[!empty];
}
