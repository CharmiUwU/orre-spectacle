/* The body of a battle Pokemon as it is drawn: what the cameras of a battle with giants frame (included by pokemonscale.c;
 * host/gen8_dmxcam.inc asks). The outermost points of its hull (modelhull.inc) in POSE_DIRS directions while it stands (its
 * sequence's section 0), in its own frame (its feet and its facing) and per unit of its joint's scale, so they hold at
 * every size it is drawn at. Taken from POSE_SAMPLES of its drawings over about a second and a half, of each direction the
 * second largest (the reach of a wing beat, not a point that strayed for a moment); once for each look and once more for it
 * as a giant, then kept: a camera that frames a giant by it never breathes with it. A giant that still grows counts too
 * (its last shot of the entrance needs it), until enough samples of its full size have taken those samples' places. */
enum { POSE_DIRS = 42, POSE_SAMPLES = 16, POSE_STEP = 6, POSE_LOOKS = 24, STILL_PARTS = 3 };
/* Where one of the usual size is, over its whole idle motion (four seconds and a half of it, the longest is four): 32 cells along each side of a box about it, in
 * its own frame. For the views that are of somebody else: how much of the picture it takes right before the lens. Its outermost points alone say how far it
 * reaches, not that there is nothing between Lunala's wings. */
enum { MAP_CELLS = 32, MAP_SAMPLES = 44, MAP_JOINTS = 320 };
typedef struct { u16 n; f32 low[3], cell[3]; u32 in[MAP_CELLS][MAP_CELLS]; } BodyMap;      /* (in[y][z], a bit for each x) */
/* one drawing more of it: the points of its hull and the joint each hangs on. What hangs on one joint is filled from its middle out to each of its points */
static void map_add(BodyMap* m, const f32 (*p)[3], const u16* joint, u32 n)
{
    static f32 mid[MAP_JOINTS][4];
    f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    if (!n) return;
    memset(mid, 0, sizeof mid);
    for (u32 i = 0; i < n; i++) {
        for (int k = 0; k < 3; k++) { mid[joint[i]][k] += p[i][k]; lo[k] = fminf(lo[k], p[i][k]); hi[k] = fmaxf(hi[k], p[i][k]); }
        mid[joint[i]][3] += 1.0f;
    }
    if (!m->n) for (int k = 0; k < 3; k++) {     /* (with room for the rest of its motion: a wing that goes up or forward) */
        const f32 more = 0.2f * fmaxf(hi[k] - lo[k], 0.5f * fmaxf(hi[0] - lo[0], fmaxf(hi[1] - lo[1], hi[2] - lo[2])));
        m->low[k] = lo[k] - more; m->cell[k] = fmaxf(hi[k] - lo[k] + 2.0f * more, 1e-3f) / MAP_CELLS;
    }
    for (u32 i = 0; i < n; i++) {
        const f32* o = mid[joint[i]];
        f32 a[3], d[3], most = 0.0f;
        for (int k = 0; k < 3; k++) { a[k] = (o[k] / o[3] - m->low[k]) / m->cell[k]; d[k] = (p[i][k] - m->low[k]) / m->cell[k] - a[k]; most = fmaxf(most, fabsf(d[k])); }
        const int steps = 1 + (int)(1.5f * most);
        for (int s = 0; s <= steps; s++) {
            const int x = (int)(a[0] + d[0] * s / steps), y = (int)(a[1] + d[1] * s / steps), z = (int)(a[2] + d[2] * s / steps);
            if ((u32)x < MAP_CELLS && (u32)y < MAP_CELLS && (u32)z < MAP_CELLS) m->in[y][z] |= 1u << x;
        }
    }
    m->n++;
}
/* The share of the picture that it takes nearer than `until`. All of it in its own frame: the eye, the picture's axes (right, up, ahead) as long as a unit there, and
 * the lens' tangents. */
static f32 map_before(const BodyMap* m, const f32* eye, const f32 (*axis)[3], f32 tx, f32 ty, f32 until)
{
    enum { ACROSS = 12, DOWN = 8 };
    int hit = 0;
    for (int y = 0; y < DOWN; y++) for (int x = 0; x < ACROSS; x++) {
        const f32 a = ((x + 0.5f) * 2.0f / ACROSS - 1.0f) * tx, b = ((y + 0.5f) * 2.0f / DOWN - 1.0f) * ty;
        f32 from = 0.0f, to = until, at[3], go[3], most = 0.0f;
        for (int k = 0; k < 3 && from < to; k++) {
            at[k] = (eye[k] - m->low[k]) / m->cell[k];
            go[k] = (axis[2][k] + a * axis[0][k] + b * axis[1][k]) / m->cell[k];
            most = fmaxf(most, fabsf(go[k]));
            if (fabsf(go[k]) < 1e-9f) { if (at[k] < 0.0f || at[k] >= MAP_CELLS) to = -1.0f; continue; }
            const f32 u = -at[k] / go[k], w = (MAP_CELLS - at[k]) / go[k];
            from = fmaxf(from, fminf(u, w)); to = fminf(to, fmaxf(u, w));
        }
        const f32 step = 0.8f / fmaxf(most, 1e-9f);
        for (f32 s = from + 0.5f * step; s < to; s += step) {
            const int i = (int)(at[0] + s * go[0]), j = (int)(at[1] + s * go[1]), k = (int)(at[2] + s * go[2]);
            if ((u32)i < MAP_CELLS && (u32)j < MAP_CELLS && (u32)k < MAP_CELLS && m->in[j][k] >> i & 1u) { hit++; break; }
        }
    }
    return hit / (f32)(ACROSS * DOWN);
}
typedef struct {
    u32 pkx, used;
    u8 n[2], grown, full;                        /* samples held: at its own size, as a giant; of those while it grew; at full size */
    f32 s[2][POSE_SAMPLES][POSE_DIRS], p[2][POSE_SAMPLES][POSE_DIRS][3];
    f32 best[2][POSE_DIRS][3];
    f32 core[2][2][3]; u16 cores[2];             /* the box of head and trunk alone, the mean of its drawings, and of how many; 0: not told apart */
    f32 perch;                                   /* a giant on a thin column: how much of its height that takes, 0: it stands on the ground */
    BodyMap map;                                 /* at its own size: where it is in its whole idle motion */
    u32 stills, ahead, tried;                           /* and how far its trunk, its head and its limbs reach in it, of how many poses (bodystill.inc); ahead: they are its whole idle motion */
    f32 wide[STILL_PARTS][POSE_DIRS], still[STILL_PARTS][POSE_DIRS][3], sum[STILL_PARTS][POSE_DIRS][3], had[STILL_PARTS], rest[3];      /* (rest: where the middle of head and trunk is on the average) */
} Pose;
static Pose* poses;
static f32 pose_dir[POSE_DIRS][3];
static u32 pose_clock;

static void pose_directions(void)
{
    /* the corners of an icosahedron and the middles of its edges */
    const f32 g = 1.6180339887f;
    f32 v[12][3];
    int n = 0;
    for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) {
        v[n][0] = 0; v[n][1] = (f32)a; v[n++][2] = b * g;
        v[n][0] = (f32)a; v[n][1] = b * g; v[n++][2] = 0;
        v[n][0] = b * g; v[n][1] = 0; v[n++][2] = (f32)a;
    }
    for (int i = 0; i < 12; i++) memcpy(pose_dir[i], v[i], sizeof v[i]);
    for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) {
        f32 d = 0;
        for (int k = 0; k < 3; k++) d += (v[i][k] - v[j][k]) * (v[i][k] - v[j][k]);
        if (d < 4.5f && n < POSE_DIRS) { for (int k = 0; k < 3; k++) pose_dir[n][k] = v[i][k] + v[j][k]; n++; }
    }
    for (int i = 0; i < POSE_DIRS; i++) {
        const f32 l = sqrtf(pose_dir[i][0] * pose_dir[i][0] + pose_dir[i][1] * pose_dir[i][1] + pose_dir[i][2] * pose_dir[i][2]);
        for (int k = 0; k < 3; k++) pose_dir[i][k] /= l;
    }
}
static Pose* pose_of(u32 pkx, int make)
{
    if (!poses) {
        if (!make || !(poses = calloc(POSE_LOOKS, sizeof *poses))) return NULL;
        pose_directions();
    }
    Pose* old = poses;
    for (int i = 0; i < POSE_LOOKS; i++) {
        if (poses[i].used && poses[i].pkx == pkx) { poses[i].used = ++pose_clock; return poses + i; }
        if (poses[i].used < old->used) old = poses + i;
    }
    if (!make) return NULL;
    memset(old, 0, sizeof *old);
    old->pkx = pkx; old->used = ++pose_clock;
    return old;
}
/* the sequence that stands on the battle's grid with this model, 0: none does */
static gptr pose_sequence(gptr model)
{
    for (int k = 0; k < 12; k++) {
        if (k % 3 == 0) continue;                /* (a trainer's) */
        const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3));
        if (seq && rd32(seq + 8) == 1 && rd32(seq + 0x94) == model) return seq;
    }
    return 0;
}
/* How much of its height a body stands on a thin column (the water that lifts Gigantamax Inteleon, four fifths of it); 0: it does not. span: the least and
 * greatest x and z of each slice of its height. Its feet aside the column is a third as wide as it is high at most, what is on it 1.8 times as wide as the column. */
enum { POSE_SLICES = 24 };
static f32 pose_perch(f32 (*span)[4], f32 height)
{
    f32 wide[POSE_SLICES], most = 0.0f;
    for (int s = 0; s < POSE_SLICES; s++) wide[s] = span[s][1] >= span[s][0] ? fmaxf(span[s][1] - span[s][0], span[s][3] - span[s][2]) / height : 0.0f;
    for (int s = 14; s < 22; s++) {
        f32 first = 0.0f, second = 0.0f, third = 0.0f, top = 0.0f;       /* (one or two slices of the column may stick out) */
        for (int i = 1; i < s; i++) {
            if (wide[i] > first) { third = second; second = first; first = wide[i]; } else if (wide[i] > second) { third = second; second = wide[i]; } else third = fmaxf(third, wide[i]);
        }
        for (int i = s; i < POSE_SLICES; i++) top = fmaxf(top, wide[i]);
        const f32 column = s > 20 ? third : second;
        if (column < 0.32f * s / POSE_SLICES && top > 1.8f * column) most = (f32)s / POSE_SLICES;
    }
    return most;
}
static void pose_map(BodyMap* m, const Hull* h, gptr model, f32 k)
{
    static f32 own[1024][3];
    static u16 joint[1024];
    const f32 ry = rdf32(model + 0x28), c = cosf(ry), s = sinf(ry), feet[3] = { rdf32(model + 0x18), rdf32(model + 0x1C), rdf32(model + 0x20) };
    const u32 step = 1 + h->n / 1024;
    u32 n = 0;
    for (u32 q = 0; q < h->n && n < 1024; q += step, n++) {
        const f32 x = (h->world[q][0] - feet[0]) / k, z = (h->world[q][2] - feet[2]) / k;
        own[n][0] = c * x - s * z; own[n][1] = (h->world[q][1] - feet[1]) / k; own[n][2] = s * x + c * z;
        joint[n] = h->from[q];
    }
    map_add(m, own, joint, n);
}
static void still_add(Pose* b, const Hull* h, gptr model, f32 k);
/* modelUpdateTransform, before it places the model again: its last drawn place */
static void pose_sample(Model* m)
{
    const gptr model = m->model;
    const int drawn = (rd32(model) & 0x4000000u) != 0, was = m->drawn;
    m->drawn = (u8)drawn;
    if (!drawn || !was || !colo_giant_bodies()) return;        /* (its joints are as last drawn only when it was) */
    if (m->pose_tick++ % POSE_STEP) return;
    const f32 w = colo_dynamax_giant_weight(model);
    const int giant = w > 0.0f, grows = giant && w < 0.999f;
    Pose* b = pose_of(m->pkx, 1);
    if (!b) return;
    const int done = giant ? grows ? b->full || b->grown >= POSE_SAMPLES / 2 : b->full >= POSE_SAMPLES : b->n[0] >= POSE_SAMPLES;
    if (done && (giant || b->map.n >= MAP_SAMPLES)) return;
    const gptr seq = pose_sequence(model), j = rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C));
    if (!seq || rd8(seq + 0x52) || !j) return;                 /* (it stands) */
    const f32 k = jscale(j);
    if (!(k > 1e-4f)) return;
    const Hull* h = hull_of(model, 1);
    if (!h || h->n < 8) return;
    if (!giant && b->map.n < MAP_SAMPLES) { pose_map(&b->map, h, model, k); if (!b->ahead) still_add(b, h, model, k); }
    if (done) return;
    int at;                                      /* (the growing giant's samples give way to those of its full size) */
    if (b->n[giant] < POSE_SAMPLES) at = b->n[giant]++; else at = b->full - (POSE_SAMPLES - b->grown);
    if (giant) { if (grows) b->grown++; else b->full++; }
    if (at < 0 || at >= POSE_SAMPLES) return;
    const f32 ry = rdf32(model + 0x28), c = cosf(ry), s = sinf(ry), feet[3] = { rdf32(model + 0x18), rdf32(model + 0x1C), rdf32(model + 0x20) };
    f32 *far = b->s[giant][at], (*p)[3] = b->p[giant][at];
    for (int i = 0; i < POSE_DIRS; i++) far[i] = -1e9f;
    f32 low = 1e9f, high = -1e9f, span[POSE_SLICES][4], core[2][3] = { { 1e9f, 1e9f, 1e9f }, { -1e9f, -1e9f, -1e9f } };
    u32 trunk = 0;
    for (u32 q = 0; giant && !grows && q < h->n; q++) { low = fminf(low, (h->world[q][1] - feet[1]) / k); high = fmaxf(high, (h->world[q][1] - feet[1]) / k); }
    for (int i = 0; i < POSE_SLICES; i++) { span[i][0] = span[i][2] = 1e9f; span[i][1] = span[i][3] = -1e9f; }
    for (u32 q = 0; q < h->n; q++) {
        const f32 x = (h->world[q][0] - feet[0]) / k, y = (h->world[q][1] - feet[1]) / k, z = (h->world[q][2] - feet[2]) / k;
        const f32 own[3] = { c * x - s * z, y, s * x + c * z };
        if (!h->limb[q]) { trunk++; for (int j = 0; j < 3; j++) { core[0][j] = fminf(core[0][j], own[j]); core[1][j] = fmaxf(core[1][j], own[j]); } }
        if (high > low) {
            f32* w = span[(int)fminf(POSE_SLICES - 1.0f, POSE_SLICES * (y - low) / (high - low))];
            w[0] = fminf(w[0], own[0]); w[1] = fmaxf(w[1], own[0]); w[2] = fminf(w[2], own[2]); w[3] = fmaxf(w[3], own[2]);
        }
        for (int i = 0; i < POSE_DIRS; i++) {
            const f32 d = own[0] * pose_dir[i][0] + own[1] * pose_dir[i][1] + own[2] * pose_dir[i][2];
            if (d > far[i]) { far[i] = d; memcpy(p[i], own, sizeof own); }
        }
    }
    const f32 perch = high > low ? pose_perch(span, high - low) : 0.0f;
    if (perch > 0.0f && (b->perch <= 0.0f || perch < b->perch)) b->perch = perch;
    if (trunk >= 8 && trunk < h->n) {
        const f32 part = 1.0f / ++b->cores[giant];
        for (int e = 0; e < 2; e++) for (int j = 0; j < 3; j++) b->core[giant][e][j] += part * (core[e][j] - b->core[giant][e][j]);
    }
    const int n = b->n[giant];
    for (int i = 0; i < POSE_DIRS; i++) {
        int first = 0, second = -1;
        for (int q = 1; q < n; q++) {
            if (b->s[giant][q][i] > b->s[giant][first][i]) { second = first; first = q; }
            else if (second < 0 || b->s[giant][q][i] > b->s[giant][second][i]) second = q;
        }
        memcpy(b->best[giant][i], b->p[giant][n >= 8 ? second : first][i], sizeof b->best[giant][i]);
    }
    static int log = -1;
    if (log < 0) log = getenv("COLO_DYNAMAX_CAMERA_LOG") != NULL;
    if (log && (n == 1 || (n == POSE_SAMPLES && (!b->full || b->full == POSE_SAMPLES)))) {
        f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        for (int i = 0; i < POSE_DIRS; i++) for (int q = 0; q < 3; q++) {
            lo[q] = fminf(lo[q], k * b->best[giant][i][q]); hi[q] = fmaxf(hi[q], k * b->best[giant][i][q]);
        }
        colo_log("dcam: body pkx %u %s sample %d (%d at full size) at %u: scale %.3f, x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f, %u points\n", m->pkx, giant ? "giant" : "own size",
                 n, b->full, colo_retrace_count(), (double)k, (double)lo[0], (double)hi[0], (double)lo[1], (double)hi[1], (double)lo[2], (double)hi[2], h->n);
    }
}
/* the outermost points of a battle Pokemon's body (POSE_DIRS of them), as a giant or at its own size, in its own frame
 * per unit of its joint's scale; returns how many drawings they are from, 0: none yet */
int colo_battle_body(gptr model, int giant, f32* points)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) {
        const Pose* b = pose_of(models[i].pkx, 0);
        if (!b) return 0;
        if (!b->n[giant]) giant = !giant;
        if (b->n[giant]) memcpy(points, b->best[giant], sizeof b->best[giant]);
        return b->n[giant];
    }
    return 0;
}
/* A trainer in the picture stands behind its Pokemon, never before one or between two (battlewait.inc; with giants out host/gen8_dmxcam.inc, dc_men_wrong).
 * COLO_TRAINER_BEHIND=0: as before */
int colo_trainer_behind(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_TRAINER_BEHIND"); on = !e || strcmp(e, "0"); }
    return on;
}
/* The outermost points of a trainer (POSE_DIRS of them) as it stands now, from its place; returns how many places of its skin they are from, 0: none. Nobody watches it
 * stand as a Pokemon is watched (pose_sample): it hardly moves */
int colo_battle_man(gptr model, f32* points)
{
    const Hull* h = model ? hull_now(model) : NULL;
    f32 far[POSE_DIRS];
    if (!h || h->n < 8) return 0;
    if (pose_dir[0][2] == 0.0f) pose_directions();
    for (int i = 0; i < POSE_DIRS; i++) far[i] = -1e9f;
    for (u32 q = 0; q < h->n; q++) {
        const f32 at[3] = { h->world[q][0] - rdf32(model + 0x18), h->world[q][1] - rdf32(model + 0x1C), h->world[q][2] - rdf32(model + 0x20) };
        for (int i = 0; i < POSE_DIRS; i++) {
            const f32 d = at[0] * pose_dir[i][0] + at[1] * pose_dir[i][1] + at[2] * pose_dir[i][2];
            if (d > far[i]) { far[i] = d; memcpy(points + 3 * i, at, sizeof at); }
        }
    }
    return (int)h->n;
}
/* The share of the picture (its eye, its axes: right, up, ahead; the lens' tangents) that one of the usual size takes nearer than `until`, wherever its idle motion brings it. size: its
 * joint's scale; 0: not seen standing yet, or nothing */
f32 colo_battle_body_before(gptr model, f32 size, const f32* eye, const f32* r, const f32* u, const f32* f, f32 tx, f32 ty, f32 until)
{
    for (int i = 0; model && size > 0.0f && i < MAX_MODELS; i++) if (models[i].model == model) {
        const Pose* b = pose_of(models[i].pkx, 0);
        const f32 ry = rdf32(model + 0x28), c = cosf(ry), s = sinf(ry), d[3] = { eye[0] - rdf32(model + 0x18), eye[1] - rdf32(model + 0x1C), eye[2] - rdf32(model + 0x20) };
        const f32* way[3] = { r, u, f };
        f32 axis[3][3];
        if (!b || !b->map.n) return 0.0f;
        const f32 at[3] = { (c * d[0] - s * d[2]) / size, d[1] / size, (s * d[0] + c * d[2]) / size };
        for (int k = 0; k < 3; k++) { axis[k][0] = (c * way[k][0] - s * way[k][2]) / size; axis[k][1] = way[k][1] / size; axis[k][2] = (s * way[k][0] + c * way[k][2]) / size; }
        return map_before(&b->map, at, (const f32 (*)[3])axis, tx, ty, until);
    }
    return 0.0f;
}
/* The box of its head and trunk, without its wings, arms, legs, tail and what it holds, in the measure of the points above; 0: its model does not tell */
int colo_battle_core(gptr model, int giant, f32* lo, f32* hi)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) {
        const Pose* b = pose_of(models[i].pkx, 0);
        if (b && !b->n[giant]) giant = !giant;
        if (!b || !b->cores[giant]) return 0;
        memcpy(lo, b->core[giant][0], sizeof b->core[giant][0]); memcpy(hi, b->core[giant][1], sizeof b->core[giant][1]);
        return 1;
    }
    return 0;
}
/* a giant on a thin column: from which share of its height on it is the body, 0: from its feet */
f32 colo_battle_body_perch(gptr model)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) { const Pose* b = pose_of(models[i].pkx, 0); return b ? b->perch : 0.0f; }
    return 0.0f;
}
/* where its body reaches farther now than the points given: those take their place (all: to every side, not only up) */
typedef f32 PoseFour __attribute__((vector_size(16)));
static int pose_reaches(gptr model, f32* points, int all)
{
    /* (asked again in the same pose, with the same points: the answer is the same. Four are kept, for both sides of a move) */
    static struct { u32 pose; int all, n; f32 place[4], from[POSE_DIRS][3], to[POSE_DIRS][3]; } kept[4], *k;
    static u32 turn;
    f32 (*p)[3] = (f32 (*)[3])points;
    PoseFour way[3][(POSE_DIRS + 3) / 4], far[(POSE_DIRS + 3) / 4];
    u8 of[POSE_DIRS + 3], new[POSE_DIRS] = { 0 };
    int n = 0, ways = 0;
    const Hull* h = poses && model ? hull_of(model, 1) : NULL;
    if (!h || h->n < 8) return 0;
    const f32 ry = rdf32(model + 0x28), c = cosf(ry), s = sinf(ry), feet[3] = { rdf32(model + 0x18), rdf32(model + 0x1C), rdf32(model + 0x20) };
    const f32 place[4] = { ry, feet[0], feet[1], feet[2] };
    for (int i = 0; i < 4; i++) {
        k = kept + i;
        if (k->pose != h->pose || k->all != all || memcmp(k->place, place, sizeof place) || memcmp(k->from, points, sizeof k->from)) continue;
        memcpy(points, k->to, sizeof k->to);
        return k->n;
    }
    k = kept + turn++ % 4;
    k->pose = h->pose; k->all = all;
    memcpy(k->place, place, sizeof place); memcpy(k->from, points, sizeof k->from);
    for (int i = 0; i < POSE_DIRS; i++) {
        if (!all && pose_dir[i][1] < 0.45f) continue;
        for (int j = 0; j < 3; j++) way[j][ways / 4][ways % 4] = pose_dir[i][j];
        far[ways / 4][ways % 4] = p[i][0] * pose_dir[i][0] + p[i][1] * pose_dir[i][1] + p[i][2] * pose_dir[i][2];
        of[ways++] = (u8)i;
    }
    for (; ways % 4; ways++) {   /* (the last four are filled up with one that nothing reaches) */
        for (int j = 0; j < 3; j++) way[j][ways / 4][ways % 4] = 0.0f;
        far[ways / 4][ways % 4] = INFINITY;
    }
    for (u32 q = 0; q < h->n; q++) {
        const f32 x = h->world[q][0] - feet[0], y = h->world[q][1] - feet[1], z = h->world[q][2] - feet[2], own[3] = { c * x - s * z, all ? fmaxf(y, 0.0f) : y, s * x + c * z };
        for (int f = 0; f < ways / 4; f++) {
            const PoseFour d = own[0] * way[0][f] + own[1] * way[1][f] + own[2] * way[2][f];
            const __typeof__(d > d) more = d > far[f];
            if (!(more[0] | more[1] | more[2] | more[3])) continue;
            for (int j = 0; j < 4; j++) if (more[j]) {
                const int i = of[4 * f + j];
                far[f][j] = d[j];
                memcpy(p[i], own, sizeof own);
                if (!new[i]) { new[i] = 1; n++; }
            }
        }
    }
    memcpy(k->to, points, sizeof k->to);
    k->n = n;
    return n;
}
/* What it lifts over the body it stands with, its head or a wing as it attacks: of the directions that point up, the points
 * that reach farther now than those given (its own frame, in the world's units) take their place. Its joints are up to date
 * when this is asked. Returns how many took one. */
int colo_battle_body_lifts(gptr model, f32* points) { return pose_reaches(model, points, 0); }
/* The same to every side: the pose that its last blow leaves it in as it faints (one that rears up, a row that falls apart) */
int colo_battle_body_poses(gptr model, f32* points) { return pose_reaches(model, points, 1); }
#include "bodystill.inc"
