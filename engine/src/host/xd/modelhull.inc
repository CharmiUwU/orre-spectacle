/* What a battle model fills of a picture, from its own vertices (included by pokemonscale.c, whose walk over the
 * meshes it uses). The joints that the cameras measured stop short of horns, crests, gems and wing tips, and were
 * measured once in the idle pose: with the newer, taller models heads left the picture.
 *
 * Once for a model: the vertices that reach out farthest, for each joint in 26 directions of the joint's own frame, with
 * all the joints that carry them. From then on only those (one to three thousand of some ten thousand) are placed by
 * the joints as they stand, so a camera can ask every frame and gets the pose of that frame, hidden meshes and joints
 * scaled to nothing left out. Loose bits that float round the body (Mega Steelix's shards: apart from it, 4% of its
 * surface or less) are not what a shot has to hold. */
enum { HULL_DIRS = 26, HULL_JOINTS = 320, HULL_MESHES = 256, HULL_WEIGHTS = 4, HULLS = 12 };
typedef struct { u16 n, mesh, joint[HULL_WEIGHTS]; f32 w[HULL_WEIGHTS], at[HULL_WEIGHTS][3]; } HullPoint;
typedef struct {
    gptr model, root, joint[HULL_JOINTS], mesh[HULL_MESHES];
    u32 joints, meshes, points, n, used;
    HullPoint* point;
    f32 (*world)[3];   /* (n of them: where they are now) */
    u8* limb;          /* (n: 1 for one of a wing, an arm, a leg or a tail, 0 for the head and the trunk under it) */
    u8 limbs[HULL_JOINTS];
    u16* from;         /* (n: the joint that carries most of it) */
    u8 head[HULL_JOINTS];   /* 1 for the joint of the head and those under it: skull, jaw, ears, horns */
    f32 side[4];       /* the shot that follows it: how far it reaches right, left, up and down */
    u32 side_at;       /* (retrace) */
    f32 size;          /* its root joint's scale, and how often in a row it was that: it is not growing or shrinking */
    u32 same;
    u32 pose;          /* another number each time its points were placed anew */
    HullPoint* skin;   /* vertices that stand evenly for all of its surface, HULL_SKIN of them to twice as many (fewer if it has no more) */
    f32 (*there)[3];   /* (where those are now, in the pose `lain`: `lie` of them) */
    u32 skins, lie, lain;
    f32 patch;         /* how far round it each of them stands for, at a root scale of 1 */
} Hull;
enum { HULL_SKIN = 512 };
static Hull hulls[HULLS];
static struct { f32 lim; u8 joint[HULL_JOINTS][48], shown[HULL_MESHES]; } hull_was[HULLS];   /* what each was placed by */
static u32 hull_clock, hull_pose;
static struct { gptr model; u32 wait; } hull_none;   /* a model that had nothing to measure: not walked again every frame */
struct HullMake {
    Hull* h;
    HullPoint now, best[HULL_JOINTS][HULL_DIRS];
    f32 score[HULL_JOINTS][HULL_DIRS], box[HULL_JOINTS][6], area[HULL_JOINTS], tri[2][3];
    u8 used[HULL_JOINTS], keep[HULL_JOINTS];
    u32 last;
    HullPoint even[2 * HULL_SKIN];
    f32 each[2 * HULL_SKIN], step, left;
    u32 evens;
};
/* The vertices farthest out say how far a body reaches, not where its skin is: a whale's barrel hangs on three joints and has hardly one of them. So
 * a second choice goes along: a triangle's last vertex each time that a certain surface has gone by. How much is not known before the end: as
 * the list is full it is thinned out by the surface that each stands for, and the rest goes on by twice as much. */
static void hull_even(HullMake* m, f32 area)
{
    if (!(area > 0.0f) || !isfinite(area) || (m->left -= area) > 0.0f || m->evens >= 2 * HULL_SKIN) return;
    m->even[m->evens] = m->now;
    m->each[m->evens++] = fmaxf(area, m->step);
    m->left = m->step > 0.0f ? fmaxf(m->left + m->step, -m->step) : 0.0f;
    if (m->evens < 2 * HULL_SKIN) return;
    f32 all = 0.0f, sum = 0.0f;
    u32 n = 0;
    for (u32 i = 0; i < m->evens; i++) all += m->each[i];
    m->step = m->left = all / HULL_SKIN;
    for (u32 i = 0; i < m->evens; i++) {
        const f32 was = sum;
        sum += m->each[i];
        if (floorf(sum / m->step) <= floorf(was / m->step)) continue;
        m->even[n] = m->even[i];
        m->each[n++] = fmaxf(m->each[i], m->step);
    }
    m->evens = n;
}
/* what is left of them without the loose bits */
static void hull_skin(Hull* h, const HullMake* m, f32 size)
{
    f32 all = 0.0f;
    h->skin = m->evens ? malloc(m->evens * sizeof *h->skin) : NULL;
    h->there = m->evens ? malloc(m->evens * sizeof *h->there) : NULL;
    h->skins = 0;
    for (u32 i = 0; i < m->evens && h->skin && h->there; i++) {
        const HullPoint* p = &m->even[i];
        u32 top = 0;
        for (u32 k = 1; k < p->n; k++) if (p->w[k] > p->w[top]) top = k;
        if (!m->keep[p->joint[top]]) continue;
        h->skin[h->skins++] = *p;
        all += m->each[i];
    }
    h->patch = h->skins && size > 0.0f ? sqrtf(all / (3.1416f * (f32)h->skins)) / size : 0.0f;
}

static int hull_joint(HullMake* m, gptr joint)
{
    Hull* h = m->h;
    if (m->last < h->joints && h->joint[m->last] == joint) return (int)m->last;
    for (u32 i = 0; i < h->joints; i++) if (h->joint[i] == joint) { m->last = i; return (int)i; }
    if (h->joints == HULL_JOINTS) return -1;
    h->joint[h->joints] = joint;
    m->last = h->joints++;
    return (int)m->last;
}
/* 1: a mesh that is drawn: not hidden, and its material not see-through to nothing. Dhelmise's second anchor, which it throws in an attack, hangs so
 * under the floor for the rest of the time, and its views came down to the ground for that. COLO_HULL_UNSEEN=1: counted all the same, as before */
static int hull_seen(gptr mesh)
{
    static int all = -1;
    const gptr drawn = rd32(mesh + 0x08), mat = drawn ? rd32(drawn + 0x0C) : 0;
    if (all < 0) { const char* e = getenv("COLO_HULL_UNSEEN"); all = e && atoi(e); }
    return !(rd32(mesh + 0x14) & 1u) && (all || !mat || rdf32(mat + 0x0C) > 0.02f);
}
static void hull_mesh(HullMake* m, gptr mesh)
{
    Hull* h = m->h;
    if (h->meshes < HULL_MESHES && (!h->meshes || h->mesh[h->meshes - 1] != mesh)) {
        hull_was[h - hulls].shown[h->meshes] = (u8)hull_seen(mesh);
        h->mesh[h->meshes++] = mesh;
    }
    m->now.mesh = (u16)(h->meshes - 1);
}
/* one of the joints that carry the vertex at hand, and where the vertex is in that joint's frame */
static void hull_weight(HullMake* m, gptr joint, f32 w, const f32* at)
{
    HullPoint* p = &m->now;
    const int j = w > 0.0f ? hull_joint(m, joint) : -1;
    u32 k = p->n;
    if (j < 0) return;
    if (k < HULL_WEIGHTS) p->n++;
    else {   /* (the lightest makes room) */
        k = 0;
        for (u32 i = 1; i < HULL_WEIGHTS; i++) if (p->w[i] < p->w[k]) k = i;
        if (p->w[k] >= w) return;
    }
    p->joint[k] = (u16)j;
    p->w[k] = w;
    memcpy(p->at[k], at, sizeof p->at[k]);
}
/* that vertex, at `pt` in the world, the vtx'th of a primitive; NULL: it is not drawn */
static void hull_vertex(HullMake* m, const f32* pt, u32 op, u32 vtx)
{
    HullPoint* p = &m->now;
    f32 sum = 0.0f;
    u32 top = 0;
    for (u32 i = 0; pt && i < p->n; i++) { sum += p->w[i]; if (p->w[i] > p->w[top]) top = i; }
    if (sum > 0.0f) {
        const u32 j = p->joint[top];
        const f32* q = p->at[top];
        const u8* seen = hull_was[m->h - hulls].shown;
        f32* b = m->box[j];
        for (u32 i = 0; i < p->n; i++) p->w[i] /= sum;
        for (int d = 0, k = 0; d < 27; d++) {
            if (d == 13) continue;
            const f32 s = (f32)(d % 3 - 1) * q[0] + (f32)(d / 3 % 3 - 1) * q[1] + (f32)(d / 9 - 1) * q[2];
            /* (what is seen takes the place of what is not) */
            const int more = m->used[j] ? seen[p->mesh] - seen[m->best[j][k].mesh] : 1;
            if (more > 0 || (!more && s > m->score[j][k])) { m->score[j][k] = s; m->best[j][k] = *p; }
            k++;
        }
        for (int k = 0; k < 3; k++) {
            if (!m->used[j] || pt[k] < b[k]) b[k] = pt[k];
            if (!m->used[j] || pt[k] > b[k + 3]) b[k + 3] = pt[k];
        }
        m->used[j] = 1;
        const u32 prim = op & 0xF8, v = prim == 0x90 ? vtx % 3 : prim == 0x80 ? vtx % 4 : vtx;
        if (v >= 2) {
            f32 a[3], c[3];
            for (int k = 0; k < 3; k++) { a[k] = m->tri[1][k] - m->tri[0][k]; c[k] = pt[k] - m->tri[0][k]; }
            const f32 x = a[1] * c[2] - a[2] * c[1], y = a[2] * c[0] - a[0] * c[2], z = a[0] * c[1] - a[1] * c[0];
            m->area[j] += 0.5f * sqrtf(x * x + y * y + z * z);
            hull_even(m, 0.5f * sqrtf(x * x + y * y + z * z));
            if (prim == 0x98) memcpy(m->tri[0], m->tri[1], sizeof m->tri[0]);
            memcpy(m->tri[1], pt, sizeof m->tri[1]);
        } else memcpy(m->tri[v], pt, sizeof m->tri[v]);
    }
    p->n = 0;
}
/* the pieces: joints whose vertices' boxes touch belong together; a small one apart from the rest is a loose bit */
static void hull_pieces(HullMake* m)
{
    const u32 n = m->h->joints;
    f32 lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, total = 0.0f, loose = 0.0f, size = 0.0f;
    u16 stack[HULL_JOINTS];
    u8 seen[HULL_JOINTS] = { 0 };
    for (u32 i = 0; i < n; i++) if (m->used[i]) {
        for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], m->box[i][k]); hi[k] = fmaxf(hi[k], m->box[i][k + 3]); }
        total += m->area[i];
    }
    for (int k = 0; k < 3; k++) size = fmaxf(size, hi[k] - lo[k]);
    for (u32 i = 0; i < n; i++) {
        u32 from = 0, to = 0;
        f32 area = 0.0f;
        if (!m->used[i] || seen[i]) continue;
        stack[to++] = (u16)i; seen[i] = 1;
        while (from < to) {
            const f32* a = m->box[stack[from]];
            area += m->area[stack[from++]];
            for (u32 j = 0; j < n; j++) {
                const f32* b = m->box[j];
                f32 gap = 0.0f;
                if (!m->used[j] || seen[j]) continue;
                for (int k = 0; k < 3; k++) { const f32 g = fmaxf(a[k] - b[k + 3], b[k] - a[k + 3]); if (g > 0.0f) gap += g * g; }
                if (gap <= 0.0004f * size * size) { stack[to++] = (u16)j; seen[j] = 1; }
            }
        }
        const int keep = area >= 0.04f * total;
        if (!keep) loose += area;
        for (u32 k = 0; k < to; k++) m->keep[stack[k]] = (u8)keep;
    }
    if (loose > 0.15f * total) memset(m->keep, 1, sizeof m->keep);   /* (a Pokemon that is all pieces) */
}
static void hull_clear(gptr model)
{
    for (int i = 0; i < HULLS; i++) if (hulls[i].model == model) {
        free(hulls[i].point); free(hulls[i].world); free(hulls[i].limb); free(hulls[i].from);
        free(hulls[i].skin); free(hulls[i].there);
        memset(&hulls[i], 0, sizeof hulls[i]);
    }
}
static void shot_drop(gptr model);   /* (battleshot.inc) */
static void hull_drop(gptr model) { hull_clear(model); shot_drop(model); }   /* the model is freed */
/* The joint of its head, as the body map of its sequence has it (16 joint numbers in each section, counted down the
 * tree; host/move_points.inc), and from it which joints are limbs: neither on the way from the root to the head nor
 * under it. A model without a map has none. */
static gptr hull_nth(gptr j, int* n)
{
    for (; j; j = rd32(j + 0x08)) {
        if (!(*n)--) return j;
        if (rd32(j + 0x14) & 0x1000u) continue;   /* (an instance: its child is another's) */
        const gptr got = hull_nth(rd32(j + 0x10), n);
        if (got) return got;
    }
    return 0;
}
static void hull_limbs(Hull* h)
{
    static const u8 keys[] = { 8, 1, 10, 4, 5 };   /* head, mouth, muzzle, eyes */
    gptr head = 0;
    memset(h->limbs, 0, sizeof h->limbs);
    int left = 64;
    for (gptr s = rd32(0x804EB700u); s && left-- && !head; s = rd32(s + 0x38)) {   /* (g_Sequences) */
        if (rd32(s + 0x08) != 1 || rd32(s + 0x94) != h->model || !rd32(s + 0x9C)) continue;
        const gptr map = rd32(s + 0x9C) + 0xD0 * (rd8(s + 0x52) <= 16 ? rd8(s + 0x52) : 0) + 0x4C;
        for (u32 k = 0; k < sizeof keys && !head; k++) {
            int i = (int)rd32(map + 4 * keys[k]);
            if (i <= 0 || i == (int)rd32(map)) continue;
            if (rd32(h->model) & 0x20000u) i++;
            head = hull_nth(h->root, &i);
        }
    }
    for (u32 i = 0; head && i < h->joints; i++) {
        int trunk = 0;
        for (gptr j = h->joint[i]; j && !trunk; j = rd32(j + 0x0C)) trunk = j == head;
        for (gptr j = head; j && !trunk; j = rd32(j + 0x0C)) trunk = j == h->joint[i];
        h->limbs[i] = (u8)!trunk;
    }
    /* (in the newer models the map names a mark at the head without skin of its own: the head is the next one above it that has some) */
    for (; head; head = rd32(head + 0x0C)) {
        int own = 0;
        for (u32 i = 0; i < h->points; i++) {
            const HullPoint* p = &h->point[i];
            u32 top = 0;
            for (u32 k = 0; k < p->n; k++) if (p->w[k] > p->w[top]) top = k;
            own += h->joint[p->joint[top]] == head;
        }
        if (own >= 6) break;
    }
    for (u32 i = 0; i < h->joints; i++) {
        h->head[i] = 0;
        for (gptr j = h->joint[i]; j && head && !h->head[i]; j = rd32(j + 0x0C)) h->head[i] = j == head;
    }
}
static Hull* hull_make(gptr model, gptr root)
{
    Hull* h = &hulls[0];
    hull_clear(model);
    for (int i = 1; i < HULLS && h->model; i++) if (!hulls[i].model || hulls[i].used < h->used) h = &hulls[i];
    if (h->model) hull_clear(h->model);
    HullMake* m = calloc(1, sizeof *m);
    if (!m) return NULL;
    Box w;
    memset(&w, 0, sizeof w);
    w.lim = 1e-3f * jscale(root);
    w.hull = m;
    m->h = h;
    if (w.lim > 0.0f) walk(root, &w, 0);
    hull_pieces(m);
    u32 n = 0, loose = 0;
    for (int pass = 0; pass < 2; pass++) {
        n = 0;
        for (u32 j = 0; j < h->joints; j++) {
            if (m->used[j] && !m->keep[j]) { loose += (u32)pass; continue; }
            for (int k = 0; m->used[j] && k < HULL_DIRS; k++) {
                int had = 0;
                for (int q = 0; q < k && !had; q++) had = !memcmp(&m->best[j][q], &m->best[j][k], sizeof(HullPoint));
                if (had) continue;
                if (pass) h->point[n] = m->best[j][k];
                n++;
            }
        }
        if (!pass) {
            h->point = n ? malloc(n * sizeof *h->point) : NULL;
            h->world = n ? malloc(n * sizeof *h->world) : NULL;
            h->limb = n ? malloc(n) : NULL;
            h->from = n ? malloc(n * sizeof *h->from) : NULL;
            if (!h->point || !h->world || !h->limb || !h->from) { n = 0; break; }
        }
    }
    if (n) hull_skin(h, m, jscale(root));
    free(m);
    if (!n) {
        free(h->point); free(h->world); free(h->limb); free(h->from);
        memset(h, 0, sizeof *h);
        hull_none.model = model; hull_none.wait = 20;
        return NULL;
    }
    h->model = model; h->root = root; h->points = n;
    hull_limbs(h);
    if (getenv("COLO_SCRIPT_CAM_LOG")) {
        u32 limbs = 0;
        for (u32 i = 0; i < h->joints; i++) limbs += h->limbs[i];
        colo_log("model hull: %08x: %u vertices, %u kept, %u joints (%u loose, %u of limbs)\n", (u32)model, w.n, n, h->joints, loose, limbs);
    }
    return h;
}
/* a model's outermost vertices where they are now (drawn 1: where the last picture had them), or NULL */
static Hull* hull_of(gptr model, int drawn)
{
    extern f32 colo_model_joint_radius(void* model);
    gptr root = model ? rd32(model + ((rd32(model) & 0x80) ? 0x14 : 0x0C)) : 0;
    Hull* h = NULL;
    if (!root) return NULL;
    if (!drawn) (void)colo_model_joint_radius(G(model));   /* (every joint's matrix as of now) */
    const f32 lim = 1e-3f * jscale(root);
    if (!(lim > 0.0f)) return NULL;
    for (int i = 0; i < HULLS; i++) if (hulls[i].model == model) h = &hulls[i];
    if (!h || h->root != root) {
        if (hull_none.model == model && hull_none.wait && hull_none.wait--) return NULL;
        h = hull_make(model, root);
    }
    if (!h) return NULL;
    h->used = ++hull_clock;
    if (fabsf(jscale(root) - h->size) <= 0.01f * h->size) h->same++; else { h->size = jscale(root); h->same = 0; }
    f32 m[HULL_JOINTS][12];
    u8 on[HULL_JOINTS], *shown = hull_was[h - hulls].shown;
    /* (a move's cameras look ahead over all of it at its start and ask some hundred times: while no joint moves and no mesh
     * comes or goes, its points are where they were) */
    int moved = !h->n || hull_was[h - hulls].lim != lim;
    hull_was[h - hulls].lim = lim;
    for (u32 i = 0; i < h->joints; i++) {
        u8* was = hull_was[h - hulls].joint[i];
        const void* now = G(h->joint[i] + 0x44);
        if (memcmp(was, now, 48)) { memcpy(was, now, 48); moved = 1; }
    }
    int none = 1;
    for (u32 i = 0; i < h->meshes && none; i++) none = !hull_seen(h->mesh[i]);
    for (u32 i = 0; i < h->meshes; i++) {       /* (one who fades away altogether still stands there) */
        const u8 now = none ? !(rd32(h->mesh[i] + 0x14) & 1u) : (u8)hull_seen(h->mesh[i]);
        if (shown[i] != now) { shown[i] = now; moved = 1; }
    }
    if (!moved) return h;
    h->pose = ++hull_pose;
    for (u32 i = 0; i < h->joints; i++) { on[i] = jscale(h->joint[i]) >= lim; if (on[i]) mat(h->joint[i] + 0x44, m[i]); }
    h->n = 0;
    for (u32 i = 0; i < h->points; i++) {
        const HullPoint* p = &h->point[i];
        f32 at[3] = { 0 }, o[3], sum = 0.0f;
        u32 top = 0;
        if (!shown[p->mesh]) continue;
        for (u32 k = 0; k < p->n; k++) if (p->w[k] > p->w[top]) top = k;
        h->limb[h->n] = h->limbs[p->joint[top]];
        h->from[h->n] = p->joint[top];
        for (u32 k = 0; k < p->n; k++) if (on[p->joint[k]]) {
            apply(m[p->joint[k]], p->at[k], o);
            for (int q = 0; q < 3; q++) at[q] += p->w[k] * o[q];
            sum += p->w[k];
        }
        if (sum < 0.5f) continue;
        for (int q = 0; q < 3; q++) h->world[h->n][q] = at[q] / sum;
        if (isfinite(at[0] + at[1] + at[2])) h->n++;
    }
    return h->n ? h : NULL;
}
static Hull* hull_now(gptr model) { return hull_of(model, 0); }
/* n places on its skin with its joints as they were last drawn, each for a number from 0 to 1 that keeps its place while the
 * body moves. -> how many (0: no measure) */
int colo_model_surface(gptr model, f32* at, const f32* u, int n)
{
    const Hull* h = hull_of(model, 1);
    if (!h) return 0;
    for (int i = 0; i < n; i++) memcpy(at + 3 * i, h->world[(u32)(u[i] * (f32)h->n) % h->n], 3 * sizeof(f32));
    return n;
}

/* The places that stand evenly for its skin, with its joints as they were last drawn (three numbers each, until the next call), and how far round
 * it each of them stands for. NULL: no measure */
const f32* colo_model_skin(gptr model, int* n, f32* wide)
{
    Hull* h = hull_of(model, 1);
    if (!h || !h->skins) return NULL;
    if (h->lain != h->pose) {
        f32 m[HULL_JOINTS][12];
        u8 on[HULL_JOINTS];
        for (u32 i = 0; i < h->joints; i++) { on[i] = jscale(h->joint[i]) >= 1e-3f * jscale(h->root); if (on[i]) mat(h->joint[i] + 0x44, m[i]); }
        h->lie = 0;
        for (u32 i = 0; i < h->skins; i++) {
            const HullPoint* p = &h->skin[i];
            f32 at[3] = { 0 }, o[3], sum = 0.0f;
            if (!hull_was[h - hulls].shown[p->mesh]) continue;
            for (u32 k = 0; k < p->n; k++) if (on[p->joint[k]]) {
                apply(m[p->joint[k]], p->at[k], o);
                for (int q = 0; q < 3; q++) at[q] += p->w[k] * o[q];
                sum += p->w[k];
            }
            if (sum < 0.5f) continue;
            for (int q = 0; q < 3; q++) h->there[h->lie][q] = at[q] / sum;
            if (isfinite(at[0] + at[1] + at[2])) h->lie++;
        }
        h->lain = h->pose;
    }
    *n = (int)h->lie;
    *wide = h->patch * jscale(h->root);
    return h->lie ? h->there[0] : NULL;
}
/* The highest of its outermost vertices, with its joints as they were last drawn: the tip of a horn or a crest, which the evenly spread places miss. 0: no measure */
int colo_model_crown(gptr model, f32* at)
{
    const Hull* h = hull_of(model, 1);
    u32 top = 0;
    if (!h) return 0;
    for (u32 i = 1; i < h->n; i++) if (h->world[i][1] > h->world[top][1]) top = i;
    memcpy(at, h->world[top], 3 * sizeof(f32));
    return 1;
}

/* its box in the world as it stands now; 0 if it has none */
int colo_model_box(gptr model, f32* lo, f32* hi)
{
    const Hull* h = hull_now(model);
    if (!h) return 0;
    memcpy(lo, h->world[0], 3 * sizeof(f32));
    memcpy(hi, h->world[0], 3 * sizeof(f32));
    for (u32 i = 1; i < h->n; i++)
        for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], h->world[i][k]); hi[k] = fmaxf(hi[k], h->world[i][k]); }
    return 1;
}
/* 1: the place is inside it (within what a cloth drawn tight round it would hold) */
int colo_model_holds(gptr model, const f32* at)
{
    const Hull* h = hull_now(model);
    if (!h) return 0;
    for (int d = 0; d < 27; d++) {
        const f32 v[3] = { (f32)(d % 3 - 1), (f32)(d / 3 % 3 - 1), (f32)(d / 9 - 1) };
        int past = d == 13;
        for (u32 i = 0; i < h->n && !past; i++)
            past = (h->world[i][0] - at[0]) * v[0] + (h->world[i][1] - at[1]) * v[1] + (h->world[i][2] - at[2]) * v[2] > 0.0f;
        if (!past) return 0;
    }
    return 1;
}
/* The shot that holds the whole of it: seen along `d` (unit, from the subject to the eye) by a lens of `fov` degrees
 * (up and down), within the shares `high` and `wide` of the picture's height and width (1.18 times as wide as high, the
 * narrowest XD's battle cameras have it). Returns how far the eye is from
 * `at`; 0: no measure.
 * how 0: from `at` as given. 1: a new shot, `at` is set so that it stands in the middle. 2: that shot goes on: each side
 * opens at once for a head thrown up or a wing spread and closes slowly, so the shot widens for a leap and does not
 * bob with it. `limbs`: the share of how far wings, arms and tail reach out past head and trunk, up and to the sides,
 * that counts (1: all of it). The games let a wing tip leave the picture when a Pokemon spreads them, never a head. */
f32 colo_model_fit(gptr model, const f32* d, f32 fov, f32 high, f32 wide, f32* at, f32 limbs, u32 how)
{
    extern u32 colo_retrace_count(void);
    Hull* h = hull_now(model);
    const f32 flat = sqrtf(d[0] * d[0] + d[2] * d[2]);
    if (!h || !(fov > 1.0f && fov < 150.0f)) return 0.0f;
    const f32 tv = tanf(0.00872664626f * fov) * high, th = tanf(0.00872664626f * fov) * wide * 1.18f;
    const f32 r[3] = { flat > 1e-3f ? d[2] / flat : 1.0f, 0.0f, flat > 1e-3f ? -d[0] / flat : 0.0f };
    const f32 u[3] = { d[1] * r[2] - d[2] * r[1], d[2] * r[0] - d[0] * r[2], d[0] * r[1] - d[1] * r[0] };
    f32 o[3], side[4] = { -1e9f, -1e9f, -1e9f, -1e9f }, core[3] = { -1e9f, -1e9f, -1e9f }, front = -1e9f;
    for (int k = 0; k < 3; k++) o[k] = how ? rdf32(model + 0x18 + 4 * k) : at[k];
    for (u32 i = 0; i < h->n; i++) {
        f32 x = 0.0f, y = 0.0f, z = 0.0f;
        for (int k = 0; k < 3; k++) { const f32 q = h->world[i][k] - o[k]; x += q * r[k]; y += q * u[k]; z += q * d[k]; }
        side[0] = fmaxf(side[0], z * th + x);
        side[1] = fmaxf(side[1], z * th - x);
        side[2] = fmaxf(side[2], z * tv + y);
        side[3] = fmaxf(side[3], z * tv - y);
        if (!h->limb[i]) {
            core[0] = fmaxf(core[0], z * th + x);
            core[1] = fmaxf(core[1], z * th - x);
            core[2] = fmaxf(core[2], z * tv + y);
        }
        front = fmaxf(front, z);
    }
    for (int k = 0; k < 3; k++) if (core[k] > -1e8f && side[k] > core[k]) side[k] = core[k] + limbs * (side[k] - core[k]);
    if (!how) return fmaxf(front + 1.5f, fmaxf(fmaxf(side[0], side[1]) / th, fmaxf(side[2], side[3]) / tv));
    const u32 now = colo_retrace_count(), steps = now - h->side_at;
    if (how == 2 && steps <= 30)
        for (int k = 0; k < 4; k++) side[k] += (h->side[k] - side[k]) * powf(side[k] > h->side[k] ? 0.74f : 0.975f, (f32)steps);
    memcpy(h->side, side, sizeof side);
    h->side_at = now;
    const f32 x = 0.5f * (side[0] - side[1]), y = 0.5f * (side[2] - side[3]);
    f32 dist = 0.5f * fmaxf((side[0] + side[1]) / th, (side[2] + side[3]) / tv), ahead = 0.0f;
    for (int k = 0; k < 3; k++) { at[k] = o[k] + x * r[k] + y * u[k]; ahead += (at[k] - o[k]) * d[k]; }
    return fmaxf(front - ahead + 1.5f, dist);   /* (never into it) */
}
/* How far it stands out from `at` toward `d` (unit), where some `r` about that line: what an effect has to go before to be seen
 * (host/common_fx.inc). Its points are few on a smooth body, so those up to three times as far away count too, less and less. 0: no measure */
f32 colo_model_front(gptr model, const f32* at, const f32* d, f32 r)
{
    const Hull* h = hull_now(model);
    f32 front = 0.0f;
    for (u32 i = 0; h && r > 0.0f && i < h->n; i++) {
        f32 z = 0.0f, q = 0.0f;
        for (int k = 0; k < 3; k++) { const f32 v = h->world[i][k] - at[k]; z += v * d[k]; q += v * v; }
        const f32 off = sqrtf(fmaxf(q - z * z, 0.0f)) / r;
        if (z > 0.0f && off < 3.0f) front = fmaxf(front, z * fminf(1.0f, 1.5f - 0.5f * off));     /* (not what lies behind it and far off the line) */
    }
    return front;
}
/* What it fills along three axes (unit vectors), from `at` to both sides of each: box[0] and box[1] its head and trunk, box[2] and box[3] with
 * wings, arms, legs and tail (host/common_fx.inc). 0: no measure */
int colo_model_reach(gptr model, const f32* at, const f32 (*axis)[3], f32 (*box)[3])
{
    const Hull* h = hull_now(model);
    int trunk = 0;
    for (int k = 0; k < 3; k++) { box[0][k] = box[2][k] = 1e9f; box[1][k] = box[3][k] = -1e9f; }
    for (u32 i = 0; h && i < h->n; i++)
        for (int k = 0; k < 3; k++) {
            const f32 v = (h->world[i][0] - at[0]) * axis[k][0] + (h->world[i][1] - at[1]) * axis[k][1] + (h->world[i][2] - at[2]) * axis[k][2];
            box[2][k] = fminf(box[2][k], v); box[3][k] = fmaxf(box[3][k], v);
            if (!h->limb[i]) { box[0][k] = fminf(box[0][k], v); box[1][k] = fmaxf(box[1][k], v); trunk = 1; }
        }
    if (!trunk) memcpy(box, box + 2, 2 * sizeof *box);
    return h && h->n;
}
/* How much larger a block of ice with these half sizes (along the axes, about `at`) has to be to hold it. The block is Sword's, a cut cube that is
 * turned about the vertical by chance: counted as it reaches in its narrower quarter. What lies beyond the sizes (the end of a wing) doesn't count,
 * nor do the farthest three in a hundred of its vertices: a horn, a finger */
f32 colo_model_held(gptr model, const f32* at, const f32 (*axis)[3], const f32* half)
{
    const Hull* h = hull_now(model);
    u16 many[64] = { 0 };
    u32 all = 0, out = 0;
    int k = 63;
    for (u32 i = 0; h && i < h->n; i++) {
        f32 u[3], r, y;
        for (int c = 0; c < 3; c++)
            u[c] = fabsf((h->world[i][0] - at[0]) * axis[c][0] + (h->world[i][1] - at[1]) * axis[c][1] + (h->world[i][2] - at[2]) * axis[c][2]) / half[c];
        if (!(u[0] < 1.02f && u[1] < 1.02f && u[2] < 1.02f)) continue;
        r = hypotf(u[0], u[2]); y = u[1];
        r = fmaxf(fmaxf(y, r / 0.96f), fmaxf((r + 0.6f * y) / 1.02f, (r + 1.4f * y) / 1.55f));
        many[(int)fminf(r * 30.f, 63.f)]++; all++;
    }
    while (k > 0 && (out += many[k]) * 100u <= 3u * all) k--;
    return (f32)(k + 1) / 30.f;
}
/* the same for the game's code (vectors in its memory) */
f32 colo_model_shot(gptr model, gptr dir, f32 fov, f32 high, f32 wide, gptr at, f32 limbs, u32 how)
{
    f32 d[3], a[3];
    for (int k = 0; k < 3; k++) { d[k] = rdf32(dir + 4 * k); a[k] = rdf32(at + 4 * k); }
    const f32 dist = colo_model_fit(model, d, fov, high, wide, a, limbs, how);
    if (dist > 0.0f && how) for (int k = 0; k < 3; k++) wrf32(at + 4 * k, a[k]);
    return dist;
}
#include "battleshot.inc"
