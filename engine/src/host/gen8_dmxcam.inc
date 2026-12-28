/* Where the cameras of a battle stand while giants are out (Dynamax, Gigantamax).
 *
 * XD's battle camera films Pokemon by their size class: 20 to 60 units away, 6 to 20 units up. A giant is 15 to 200 units
 * high and up to 230 long or wide, whatever its species' size is, so nothing made from the class, from the model's old
 * bounds or from one standard height frames it. Here every shot of a giant is built from the body itself:
 *   - the body: the outermost points of its mesh as it stands (host/xd/pokemonscale.c colo_battle_body), at its size now;
 *   - the shot: XD's or Sword's own, that is its bearing, how high it looks from, its lens, how much of the picture its
 *     subject takes, and its movement (dc_solve): from there the eye goes as near as shows the whole body;
 *   - the room: the eye stays inside the arena's clear space (gmm_rooms.inc); where that is too near, the lens opens;
 *   - the others: when a body stands between the eye and the subject, the shot is taken from the free side of it, or from
 *     higher up (dc_choose).
 * One rule for every species, look and arena. Nothing here runs without a giant on the field: colo_giant_camera returns at
 * once and the game's camera is as it was.
 *
 * COLO_DYNAMAX_CAMERA=0: the shots as they were before. COLO_DYNAMAX_CAMERA_LOG=N: every N retraces a line with the
 * camera and how much of each battler is in the picture (dc_log), for the tests. */
enum { DC_POINTS = 42, DC_BODIES = 8, DC_CLOUD = DC_POINTS * 4 };
enum { DC_FIELD, DC_ORBIT, DC_MOVE, DC_TRACK, DC_TRACK_FIELD, DC_TRAINER, DC_TRACK_OWN };   /* what plays: patches/series-xd/918, 949 */
extern int colo_battle_body(gptr model, int giant, f32* points);
extern f32 colo_battle_body_perch(gptr model);
extern f32 colo_face_yaw(gptr model);
extern int colo_battle_body_lifts(gptr model, f32* points), colo_battle_body_poses(gptr model, f32* points);
extern u32 colo_retrace_count(void);
typedef struct { f32 eye[3], at[3], fov; } DcView;
typedef struct {
    gptr seq, model;
    int place, giant, seen;              /* its place on the grid; a giant now; shown now */
    f32 feet[3], face, k;                /* its joint's scale over that of its own size */
    f32 unit;                            /* its joint's scale (0: not seen standing yet) */
    int samples;
    f32 own[DC_POINTS][3], lo[3], hi[3]; /* its body in its own frame (x across, y up from its feet, z ahead) */
    f32 p[DC_POINTS][3];                 /* and in the world */
    f32 core[2][3];                      /* the box of its head and trunk (least, greatest): what of it has to be seen. All of it where its model does not tell */
    f32 perch;                           /* only what is on top of a thin column (dc_on_top): how high that begins, 0: all of it */
    f32 under[DC_POINTS];                /* (and how far under that each of its points was) */
} DcBody;
static const f32 dc_rad = 0.01745329252f;

static int dc_on(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DYNAMAX_CAMERA"); return on; }
static int dc_fronts(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DYNAMAX_FRONTS"); return on; }    /* 0: from XD's own side */
static int dc_cores(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DYNAMAX_CORES"); return on; }      /* 0: what has to be seen of it is all of it */
extern int colo_battle_core(gptr model, int giant, f32* lo, f32* hi);      /* host/xd/modelpose.inc */
static int dc_logging(void) { static int n = -1; if (n < 0) { const char* e = getenv("COLO_DYNAMAX_CAMERA_LOG"); n = e ? atoi(e) : 0; } return n; }
int colo_giant_bodies(void) { return g8d_on() && (dc_on() || dc_logging()); }
/* (patches/series-xd/918) the game's own shots keep the sizes of a Pokemon of its own size: the view is made here */
int colo_giant_cameras(void) { return g8d_on() && dc_on(); }
/* how much larger a model's box is than its look's: what is in the picture is asked with the size it is drawn at */
f32 colo_giant_box(gptr model) { return dc_on() ? colo_dynamax_model_scale(model) : 1.0f; }
/* a giant is never left out of the picture: its box is the old one of its model, its wings and tail reach out of it */
int colo_giant_drawn(gptr model) { return dc_on() && colo_dynamax_giant_weight(model) > 0.0f; }

/* ---- the bodies ---- */
/* its points in the world, from its own: at its feet, turned as it stands */
static void dc_place(DcBody* b)
{
    const f32 c = cosf(b->face), s = sinf(b->face);
    for (int i = 0; i < DC_POINTS; i++) {
        const f32* q = b->own[i];
        b->p[i][0] = b->feet[0] + c * q[0] + s * q[2];
        b->p[i][1] = b->feet[1] + q[1];
        b->p[i][2] = b->feet[2] - s * q[0] + c * q[2];
    }
}
static void dc_size(DcBody* b, f32 k)    /* k times as large */
{
    for (int i = 0; i < DC_POINTS; i++) for (int j = 0; j < 3; j++) b->own[i][j] *= k;
    for (int j = 0; j < 3; j++) { b->lo[j] *= k; b->hi[j] *= k; b->core[0][j] *= k; b->core[1][j] *= k; }
}
/* a model's body in the world: as it is drawn now, at its Pokemon's own size, or as a giant k times as large as its look */
enum { DC_NOW, DC_OWN, DC_FULL };
static f32 dc_own_size(gptr model) { return colo_model_own_size(model) * colo_scale_own(model); }
static int dc_body(gptr model, int as, f32 k, DcBody* b)
{
    const int giant = as == DC_FULL || (as == DC_NOW && colo_dynamax_giant_weight(model) > 0.5f);
    if (as == DC_NOW) k = colo_dynamax_model_scale(model);
    f32 size = as == DC_FULL ? k : as == DC_OWN ? dc_own_size(model) : colo_model_size(model) * colo_scale_factor(model);
    for (int i = 0; i < 3; i++) b->feet[i] = rdf32(model + 0x18 + 4 * i);
    b->model = model; b->face = rdf32(model + 0x28); b->k = k; b->giant = giant; b->perch = 0.0f;
    b->samples = colo_battle_body(model, giant, b->own[0]);
    if (!b->samples) {   /* (not seen standing yet: round, as large as its row of the scale table says, else as its joints' height) */
        f32 r[6];        /* bottom, top, front, back, left, right */
        if (as == DC_FULL ? colo_dynamax_box_full(model, r) : as == DC_NOW && colo_dynamax_box(model, r)) size = 1.0f;
        else { r[0] = 0.0f; r[1] = colo_model_joint_height(G(model)) * 1.18f; r[2] = r[3] = r[4] = r[5] = 0.45f * r[1]; }
        for (int i = 0; i < DC_POINTS; i++) {
            const f32 a = i * 2.39996f, y = 1.0f - 2.0f * (i + 0.5f) / DC_POINTS, q = 1.25f * sqrtf(1.0f - y * y), x = gmm_bound(q * cosf(a), -1, 1), z = gmm_bound(q * sinf(a), -1, 1);
            b->own[i][0] = x * r[x < 0 ? 5 : 4]; b->own[i][1] = 0.5f * (r[0] + r[1]) + gmm_bound(1.12f * y, -1, 1) * 0.5f * (r[1] - r[0]); b->own[i][2] = z * r[z < 0 ? 3 : 2];
        }
    } else size *= rdf32(model + 0x34);          /* (and the scale the game gives it) */
    b->unit = b->samples ? size : 0.0f;
    for (int j = 0; j < 3; j++) {        /* (what reaches under the ground is not seen) */
        b->lo[j] = 1e9f; b->hi[j] = -1e9f;
        for (int i = 0; i < DC_POINTS; i++) { b->own[i][j] = j == 1 ? fmaxf(b->own[i][j] * size, 0.0f) : b->own[i][j] * size; b->lo[j] = fminf(b->lo[j], b->own[i][j]); b->hi[j] = fmaxf(b->hi[j], b->own[i][j]); }
    }
    f32 core[2][3];
    const int told = b->samples && dc_cores() && colo_battle_core(model, giant, core[0], core[1]);
    for (int j = 0; j < 3; j++) for (int e = 0; e < 2; e++) b->core[e][j] = told ? gmm_bound(core[e][j] * size, b->lo[j], b->hi[j]) : e ? b->hi[j] : b->lo[j];
    dc_place(b);
    return b->samples;
}
/* the battlers on the grid (0: none) */
static int dc_bodies(DcBody* b)
{
    int n = 0;
    for (int k = 0; k < 12 && n < DC_BODIES; k++) {
        if (k % 3 == 0) continue;
        const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)), model = seq && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0;
        if (!model) continue;
        dc_body(model, DC_NOW, 0.0f, b + n);
        b[n].seq = seq; b[n].place = k; b[n].seen = rd8(seq + 6) != 0;
        n++;
    }
    return n;
}
/* One that is up on a thin column (Gigantamax Inteleon on its water) is what is on top of it: a view of all of it was a view of a pole. The column hides nothing either. */
static void dc_on_top(DcBody* b)
{
    const f32 from = b->giant && b->samples ? colo_battle_body_perch(b->model) : 0.0f;
    if (from <= 0.0f) return;
    b->lo[1] = b->perch = b->lo[1] + from * (b->hi[1] - b->lo[1]);
    b->core[0][1] = fmaxf(b->core[0][1], b->perch); b->core[1][1] = fmaxf(b->core[1][1], b->perch);
    for (int i = 0; i < DC_POINTS; i++) { const f32 y = b->own[i][1]; b->own[i][1] = fmaxf(y, b->perch); b->under[i] = b->own[i][1] - y; }
    dc_place(b);
}
static void dc_middle(const DcBody* b, f32* m)
{
    const f32 x = 0.5f * (b->lo[0] + b->hi[0]), z = 0.5f * (b->lo[2] + b->hi[2]), c = cosf(b->face), s = sinf(b->face);
    m[0] = b->feet[0] + c * x + s * z; m[1] = b->feet[1] + 0.5f * (b->lo[1] + b->hi[1]); m[2] = b->feet[2] - s * x + c * z;
}
/* how much of the way from a to q goes through the body: its box as a round column, a little narrower (0 none .. 1) */
static int dc_through(const DcBody* b, const f32* a, const f32* q, f32 grow)
{
    const f32 c = cosf(b->face), s = sinf(b->face), rx = fmaxf(0.5f * (b->hi[0] - b->lo[0]) * grow, 0.5f), rz = fmaxf(0.5f * (b->hi[2] - b->lo[2]) * grow, 0.5f);
    const f32 mx = 0.5f * (b->lo[0] + b->hi[0]), mz = 0.5f * (b->lo[2] + b->hi[2]);
    f32 u[2][3];
    for (int w = 0; w < 2; w++) {
        const f32* p = w ? q : a;
        const f32 dx = p[0] - b->feet[0], dz = p[2] - b->feet[2];
        u[w][0] = (c * dx - s * dz - mx) / rx; u[w][1] = p[1] - b->feet[1]; u[w][2] = (s * dx + c * dz - mz) / rz;
    }
    const f32 dx = u[1][0] - u[0][0], dz = u[1][2] - u[0][2], dy = u[1][1] - u[0][1];
    const f32 A = dx * dx + dz * dz, B = u[0][0] * dx + u[0][2] * dz, C = u[0][0] * u[0][0] + u[0][2] * u[0][2] - 1.0f;
    f32 t0 = 0.0f, t1 = 1.0f;
    if (A < 1e-8f) { if (C > 0.0f) return 0; }
    else {
        const f32 disc = B * B - A * C;
        if (disc <= 0.0f) return 0;
        const f32 r = sqrtf(disc);
        t0 = fmaxf(0.0f, (-B - r) / A); t1 = fminf(1.0f, (-B + r) / A);
        if (t0 >= t1) return 0;
    }
    const f32 y0 = u[0][1] + t0 * dy, y1 = u[0][1] + t1 * dy, top = b->lo[1] + 0.92f * (b->hi[1] - b->lo[1]);
    return fminf(y0, y1) < top && fmaxf(y0, y1) > b->lo[1];
}
static int dc_inside(const DcBody* b, const f32* p, f32 room)
{
    const f32 c = cosf(b->face), s = sinf(b->face), dx = p[0] - b->feet[0], dz = p[2] - b->feet[2], y = p[1] - b->feet[1];
    const f32 rx = 0.5f * (b->hi[0] - b->lo[0]) + room, rz = 0.5f * (b->hi[2] - b->lo[2]) + room;
    const f32 x = (c * dx - s * dz - 0.5f * (b->lo[0] + b->hi[0])) / rx, z = (s * dx + c * dz - 0.5f * (b->lo[2] + b->hi[2])) / rz;
    return x * x + z * z < 1.0f && y < b->hi[1] + room && y > b->lo[1] - room;
}
/* The same for the battle's own views, with the column that one is up on (dc_on_top: at most 1 / 1.8 as wide as what is on it): a view of the other giant began right before Inteleon's water, and
 * that filled the picture. COLO_DYNAMAX_STEADY=0: without the column */
static int dc_steady(void);
static int dc_within(const DcBody* b, const f32* p, f32 room)
{
    const f32 y = p[1] - b->feet[1];
    return dc_inside(b, p, room) || (b->perch > 0.0f && dc_steady() && y < b->lo[1] && y > -room && hypotf(p[0] - b->feet[0], p[2] - b->feet[2]) < 0.28f * fmaxf(b->hi[0] - b->lo[0], b->hi[2] - b->lo[2]) + room);
}
/* How much of a body the others hide from the eye, 0..1 (giants: only what giants hide): of its head and trunk. Counted over the box of all of it, wings
 * and what it carries too, an opponent right before Tinkaton's face hid one place in nine of the two, hammer and all, and the view stayed. */
static f32 dc_broad = 0.8f;              /* (how much of their width counts: dc_plan) */
static f32 dc_hidden(const DcBody* b, int n, int who, const f32* eye, int giants)
{
    static const f32 at[9][3] = { { 0, .5f, 0 }, { 0, .85f, 0 }, { 0, .2f, 0 }, { .3f, .5f, 0 }, { -.3f, .5f, 0 }, { 0, .5f, .3f }, { 0, .5f, -.3f }, { 0, .7f, .3f }, { 0, .7f, -.3f } };
    const DcBody* m = b + who;
    const f32 c = cosf(m->face), s = sinf(m->face);
    f32 broad[DC_BODIES];                /* (one near the lens counts in full: every line to a giant passes at the same place of it, just beside a narrower one) */
    int hid = 0;
    for (int k = 0; k < n; k++) broad[k] = hypotf(b[k].feet[0] - eye[0], b[k].feet[2] - eye[2]) < 0.6f * hypotf(m->feet[0] - eye[0], m->feet[2] - eye[2]) ? fmaxf(dc_broad, 1.1f) : dc_broad;
    for (int i = 0; i < 9; i++) {
        const f32 x = 0.5f * (m->core[0][0] + m->core[1][0]) + at[i][0] * (m->core[1][0] - m->core[0][0]), z = 0.5f * (m->core[0][2] + m->core[1][2]) + at[i][2] * (m->core[1][2] - m->core[0][2]);
        const f32 q[3] = { m->feet[0] + c * x + s * z, m->feet[1] + m->core[0][1] + at[i][1] * (m->core[1][1] - m->core[0][1]), m->feet[2] - s * x + c * z };
        for (int k = 0; k < n; k++) if (k != who && b[k].seen && (b[k].giant || !giants) && dc_through(b + k, eye, q, broad[k])) { hid++; break; }
    }
    return hid / 9.0f;
}

/* ---- the picture ---- */
static void dc_axes(const f32* eye, const f32* at, f32* r, f32* u, f32* f)
{
    f32 l = 0;
    for (int i = 0; i < 3; i++) { f[i] = at[i] - eye[i]; l += f[i] * f[i]; }
    l = sqrtf(l); if (l < 1e-4f) { f[0] = 0; f[1] = 0; f[2] = 1; l = 1; }
    for (int i = 0; i < 3; i++) f[i] /= l;
    f32 h = hypotf(f[0], f[2]); if (h < 1e-4f) h = 1e-4f;
    r[0] = -f[2] / h; r[1] = 0; r[2] = f[0] / h;
    u[0] = r[1] * f[2] - r[2] * f[1]; u[1] = r[2] * f[0] - r[0] * f[2]; u[2] = r[0] * f[1] - r[1] * f[0];
}
/* where points are in the picture (-1..1 its edges): x0 x1 y0 y1; returns the share of them inside it */
static f32 dc_extent(const DcView* v, f32 aspect, const f32 (*p)[3], int n, f32* box)
{
    f32 r[3], u[3], f[3];
    dc_axes(v->eye, v->at, r, u, f);
    const f32 ty = tanf(0.5f * dc_rad * v->fov), tx = ty * aspect;
    int in = 0;
    box[0] = box[2] = 9; box[1] = box[3] = -9;
    for (int i = 0; i < n; i++) {
        const f32 d[3] = { p[i][0] - v->eye[0], p[i][1] - v->eye[1], p[i][2] - v->eye[2] };
        const f32 z = fmaxf(d[0] * f[0] + d[1] * f[1] + d[2] * f[2], 0.0f);
        const f32 e = z > 0.5f ? z : 0.5f;
        const f32 x = gmm_bound((d[0] * r[0] + d[2] * r[2]) / (e * tx), -9, 9), y = gmm_bound((d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / (e * ty), -9, 9);
        if (z > 0.5f && fabsf(x) <= 1.0f && fabsf(y) <= 1.0f) in++;
        box[0] = fminf(box[0], x); box[1] = fmaxf(box[1], x); box[2] = fminf(box[2], y); box[3] = fmaxf(box[3], y);
    }
    return n ? (f32)in / n : 0.0f;
}
/* The eye that looks along the direction from it (bear, elev: from the subject to the eye) and stands as near as it can
 * with every point inside the window (tangents: tx to each side, up and down). */
static void dc_fit(const f32 (*p)[3], int n, f32 bear, f32 elev, f32 tx, f32 up, f32 down, f32* eye, f32* f)
{
    f[0] = -cosf(elev) * cosf(bear); f[1] = -sinf(elev); f[2] = -cosf(elev) * sinf(bear);
    const f32 o[3] = { 0, 0, 0 };
    f32 r[3], u[3], g[3], A = -1e9f, B = -1e9f, C = -1e9f, D = -1e9f;
    dc_axes(o, f, r, u, g);
    for (int i = 0; i < n; i++) {
        const f32 x = p[i][0] * r[0] + p[i][2] * r[2], y = p[i][0] * u[0] + p[i][1] * u[1] + p[i][2] * u[2], z = p[i][0] * f[0] + p[i][1] * f[1] + p[i][2] * f[2];
        A = fmaxf(A, x - tx * z); B = fmaxf(B, -x - tx * z); C = fmaxf(C, y - up * z); D = fmaxf(D, -y - down * z);
    }
    const f32 ez = fminf(-(A + B) / (2.0f * tx), -(C + D) / (up + down)), ox = 0.5f * (A - B), oy = 0.5f * (C - D + (up - down) * ez);
    for (int i = 0; i < 3; i++) eye[i] = ox * r[i] + oy * u[i] + ez * f[i];
}
typedef struct {
    const f32 (*p)[3]; int n;            /* what has to be in the picture */
    f32 fill, up, down;                  /* how far from its middle that may reach: to the sides, up and down (1: its edges) */
    f32 fov, wide, aspect;               /* the lens wanted, the widest one allowed (degrees up and down) */
    f32 floor, low, high;                /* the ground; the eye's least and greatest height over it */
    f32 near;                            /* the eye's least distance from the points' middle */
} DcShot;
static f32 arena_inside(const u16* room, const f32* p);      /* (host/xd_zcam.inc: how far inside the walls, seen from above) */
extern f32 colo_rim_over(const f32* eye, int soft);          /* host/xd/battlerims.inc: how high it has to be there to look over the edge of the floor */
extern f32 colo_rim_before(const f32* eye, const f32* at, f32 up, f32 floor, f32 reach);      /* the share of the picture that shelves, fences and lamps take before the lens */
static int dc_edges(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DYNAMAX_EDGES"); return on; }    /* 0: shelves and steps are not asked */
static int dc_room(const f32* eye, f32 floor)
{
    /* (behind the shelf of the Treasure Eatery (95) there is room for it, but the shelf was before the lens) */
    if (dc_edges() && eye[1] - floor < colo_rim_over(eye, 0) - 0.3f) return 0;
    const u16* t = gmm_room();
    const f32 y = fmaxf(eye[1] - floor, 3.0f), d = hypotf(eye[0], eye[2]);
    const f32 r = t ? gmm_room_radius(t, eye, y) : 160.0f;
    if (d <= r - gmm_bound(0.105f * r, 8.0f, 28.0f)) return 1;
    /* The smaller added arenas are but a circle in that table, as wide as the nearest thing in them. Up to 30 units over the
     * ground their real walls are known (host/xd_walls.inc): a street of 184 by 78 is no circle of 69. */
    if (!t || y > 30.0f || d > 190.0f) return 0;
    const f32 in = arena_inside(t, eye) + 2.0f;
    return in >= 8.0f && in + d > gmm_room_radius(t, eye, 10.0f) + 1.0f;
}
/* On one side of a place (bear, from it), y over the ground: the farthest point from it, `want` away at most, that is in
 * the room. Returns how far away it is, 0: there is none. */
static f32 dc_edge(const f32* mid, f32 bear, f32 want, f32 y, f32 floor, f32* e)
{
    const f32 c = cosf(bear), s = sinf(bear);
    f32 in = 0.0f, out = want;
    e[1] = floor + y;
    for (int i = 0; i < 24; i++) {
        const f32 t = want * (1.0f - i / 24.0f);
        e[0] = mid[0] + t * c; e[2] = mid[2] + t * s;
        if (dc_room(e, floor)) { in = t; break; }
        out = t;
    }
    if (in <= 0.0f) return 0.0f;
    for (int i = 0; i < 5 && in < want; i++) {
        const f32 t = 0.5f * (in + out);
        e[0] = mid[0] + t * c; e[2] = mid[2] + t * s;
        if (dc_room(e, floor)) in = t; else out = t;
    }
    e[0] = mid[0] + in * c; e[2] = mid[2] + in * s;
    return in;
}
/* (no nearer than s->near to the middle of its points. That counts while its height is looked for: a body of a hand's height was fitted from
 * so near that the eye came to its least height over the ground only right above it, and then went back from there: tiny Joltik's back on a slab) */
static void dc_back(const DcShot* s, f32* eye, const f32* f)
{
    f32 mid[3] = { 0, 0, 0 }, d = 0;
    if (dmh_off("COLO_DYNAMAX_TINY")) return;
    for (int i = 0; i < s->n; i++) for (int k = 0; k < 3; k++) mid[k] += s->p[i][k] / s->n;
    for (int k = 0; k < 3; k++) d += (mid[k] - eye[k]) * f[k];
    if (d < s->near) for (int k = 0; k < 3; k++) eye[k] -= (s->near - d) * f[k];
}
/* the least height for an eye there: the shot's own, over a step or a shelf what looks over that */
static f32 dc_least_high(const DcShot* s, const f32* eye) { return s->floor + (dc_edges() ? fmaxf(s->low, colo_rim_over(eye, 1)) : s->low); }
static void dc_stand(const DcShot* s, f32 bear, f32 elev, f32 fov, f32* eye, f32* f)
{
    const f32 t = tanf(0.5f * dc_rad * fov), tx = t * s->aspect * s->fill, up = t * s->up, down = t * s->down;
    dc_fit(s->p, s->n, bear, elev, tx, up, down, eye, f);
    dc_back(s, eye, f);
    for (int side = 0; side < 2; side++) {      /* (too low: from higher up, looking down more; too high: the other way) */
        const f32 y = s->floor + s->high;
        if (side ? eye[1] <= y : eye[1] >= dc_least_high(s, eye)) continue;
        f32 a = elev, b = side ? -1.2f : 1.4f;
        for (int i = 0; i < 9; i++) {
            const f32 m = 0.5f * (a + b);
            dc_fit(s->p, s->n, bear, m, tx, up, down, eye, f);
            dc_back(s, eye, f);
            if (side ? eye[1] <= y : eye[1] >= dc_least_high(s, eye)) b = m; else a = m;
        }
        dc_fit(s->p, s->n, bear, b, tx, up, down, eye, f);
        dc_back(s, eye, f);
        break;
    }
}
static f32 dc_stood = -1.0f;             /* the height the shot is seen from (-1: it begins) */
/* the shot from this bearing and elevation (radians); returns how much of its points the picture cuts off (0: nothing) */
static f32 dc_solve(const DcShot* s, f32 bear, f32 elev, DcView* v)
{
    f32 f[3], mid[3] = { 0, 0, 0 }, box[4];
    v->fov = s->fov;
    dc_stand(s, bear, elev, v->fov, v->eye, f);
    int inside = dc_room(v->eye, s->floor);
    if (!inside) {   /* no room for it: nearer, with a wider lens */
        f32 a = s->fov, b = s->wide, e[3], g[3];
        dc_stand(s, bear, elev, b, e, g);
        if (dc_room(e, s->floor)) {
            for (int i = 0; i < 7; i++) {
                const f32 m = 0.5f * (a + b);
                dc_stand(s, bear, elev, m, e, g);
                if (dc_room(e, s->floor)) b = m; else a = m;
            }
            inside = 1;
        }
        v->fov = b;
        dc_stand(s, bear, elev, b, v->eye, f);
    }
    for (int i = 0; i < s->n; i++) for (int k = 0; k < 3; k++) mid[k] += s->p[i][k] / s->n;
    f32 d = 0;
    for (int k = 0; k < 3; k++) d += (mid[k] - v->eye[k]) * f[k];
    if (d < s->near) { for (int k = 0; k < 3; k++) v->eye[k] -= (s->near - d) * f[k]; d = s->near; }
    for (int k = 0; k < 3; k++) v->at[k] = v->eye[k] + d * f[k];
    if (inside) return 0.0f;
    /* even then (a small arena): at the room's edge on this side, from the height that shows most, looking up at the middle
     * of what is there, as wide as it takes */
    static const f32 heights[5] = { 0, 14, 25, 45, 75 };
    const f32 want = hypotf(v->eye[0] - mid[0], v->eye[2] - mid[2]);
    f32 best = 1e9f;
    for (int h = 0; h < 5; h++) {
        DcView w;
        const f32 y = h ? heights[h] : s->low;
        if (h && (y <= s->low || y > fmaxf(s->high, 30.0f))) continue;
        const f32 far = dc_edge(mid, bear, want, y, s->floor, w.eye);
        if (far <= 0.0f) continue;
        for (int k = 0; k < 3; k++) w.at[k] = mid[k];
        w.fov = s->wide;
        for (int it = 0; it < 4; it++) {
            dc_extent(&w, s->aspect, s->p, s->n, box);
            f32 r[3], u[3], g[3];
            dc_axes(w.eye, w.at, r, u, g);
            const f32 ty = tanf(0.5f * dc_rad * w.fov), mx = 0.5f * (gmm_bound(box[0], -3, 3) + gmm_bound(box[1], -3, 3)) * ty * s->aspect, my = 0.5f * (gmm_bound(box[2], -3, 3) + gmm_bound(box[3], -3, 3) - s->up + s->down) * ty;
            f32 l = 0;
            for (int k = 0; k < 3; k++) l += (w.at[k] - w.eye[k]) * (w.at[k] - w.eye[k]);
            l = sqrtf(l);
            for (int k = 0; k < 3; k++) w.at[k] += 0.8f * l * (mx * r[k] + my * u[k]);
        }
        dc_extent(&w, s->aspect, s->p, s->n, box);
        const f32 most = fmaxf(fmaxf(-box[0], box[1]) / s->fill, fmaxf(-box[2] / s->down, box[3] / s->up));
        w.fov = gmm_bound(2.0f / dc_rad * atanf(tanf(0.5f * dc_rad * w.fov) * most), s->fov, s->wide + 8.0f);
        const f32 share = dc_extent(&w, s->aspect, s->p, s->n, box);
        const f32 cost = 1.0f - share + 0.35f * fmaxf(0.0f, (w.fov - 58.0f) / 26.0f) + 0.02f * h + (dc_stood >= 0.0f ? 0.004f * fabsf(y - dc_stood) : 0.0f);
        if (cost < best) { best = cost; *v = w; }
    }
    return best > 1e8f ? 2.0f : 0.04f + 1.0f - dc_extent(v, s->aspect, s->p, s->n, box);
}
/* The shot of one that is up on a column (dc_on_top): from a little over it, as high as the room is clear there, and from outside the storm that turns round it
 * below its clouds (four times as wide as their ring), with the lens that shows it as large from there. Returns the elevation. */
static f32 dc_across(const DcBody* b, f32 bear);
static f32 dc_from_above(const DcBody* b, f32 bear, DcShot* s)
{
    const f32* own = colo_model_body(b->model);
    const f32 storm = own && own[BODY_CLOUD_R] > 0.0f && own[BODY_TOP] > 0.0f ? 4.2f * own[BODY_CLOUD_R] / own[BODY_TOP] * b->hi[1] : 0.6f * b->hi[1];
    const f32 half = 1.05f * dc_across(b, bear), high = b->hi[1] - b->lo[1];
    f32 m[3], y = 1.25f * b->hi[1];
    dc_middle(b, m);
    s->near = storm + 15.0f;
    s->fov = gmm_bound(2.0f / dc_rad * atanf(fmaxf(half / (s->fill * s->aspect), high / (s->up + s->down)) / s->near), 20.0f, s->fov);
    for (; y > 0.6f * b->hi[1]; y -= 3.0f) {
        const f32 e[3] = { m[0] + s->near * cosf(bear), b->feet[1] + y, m[2] + s->near * sinf(bear) };
        if (dc_room(e, b->feet[1])) break;
    }
    s->high = y;
    return 11.0f * dc_rad;
}
static f32 dc_wrap(f32 a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }

/* ---- the battle's own camera with giants out ---- */
static struct {
    int kind; gptr subject; u32 shot;    /* the shot that plays (battleCamera.cpp says so) */
    f32 aspect;                          /* the picture's */
    u32 seen_shot, at; int live;
    f32 eye[3], look[3];                 /* the game's camera last time: a jump of it is a cut too */
    DcView v;                            /* as shown */
    int mirror; f32 turn, lift;          /* taken from another side: over the subject's line, turned, higher up */
    int only;                            /* place + 1 of the one giant it shows where the room has no place for both */
    f32 under;                           /* how high in the picture it may reach where a head would stand behind the second row of HP bars (dc_under); 0: as always */
    f32 bear, want, allow, third;        /* the bearing it is shown from, the one it asked for last time; how much may be wrong, and how much of a third one before the lens */
    int rests; DcView rest;              /* a recorded turn round the whole field that has come to its end (dc_follow); the game's own view then */
    DcView to; f32 lo[3], hi[3], own[2]; /* where it was to be last time, before it is drawn there softly, the box round all it showed, and how high the game's own looked and through what lens */
    u32 set, had;                        /* whom it shows, and showed last time */
    int mine;                            /* shown as the game has it */
    f32 home[3]; u32 gone;               /* where the one it is about stood; shot + 1: that one has gone from it */
    u32 begun; f32 lens;                 /* when it was cut to; the game's own lens last time */
    u32 wide;                            /* when a view of the whole field was shown last */
} dcs;
/* a new shot of XD's battle camera (patches/series-xd/918: battleCamera.cpp) */
extern u8 colo_mega_camera_scripted;
static int dc_flight;      /* a recorded one in the arena's own space that is no Pokemon's: the flight over the arena as a battle opens */
int colo_battle_flight(void) { return dc_flight; }
static void dc_men_back(void);
void colo_giant_shot(int kind, gptr model)
{
    dc_men_back();
    dc_flight = kind == 7;
    if (dc_flight) kind = DC_TRAINER;
    dcs.kind = kind; dcs.subject = model; dcs.shot++;
    if (!colo_mega_camera_scripted) g8p_next_view();     /* (before the shot is worked out: who stands where) */
}
/* the model of the one Pokemon that the battle's last shot was of, with giants out or not; 0: of the field or a trainer, or the idle camera's
 * round him, which goes on to another by itself (host/battlespeed.c) */
gptr colo_shot_subject(void) { return (dcs.kind > DC_ORBIT && dcs.kind <= DC_TRACK) || dcs.kind == DC_TRACK_OWN ? dcs.subject : 0; }

typedef struct { DcShot s; int main; f32 face; u32 set; int turn_only; f32 bear, elev, dist; f32 centre[3]; f32 front, ahead; } DcPlan;
/* The bearing one is seen from in the face. Not every look stands straight on its heading: Gigantamax Grimmsnarl's chest is 39 and its pelvis 66 degrees
 * to its left, and 45 degrees off its heading by the other side was its flank (pokemonscale.c colo_face_yaw: half way between its head and its trunk). */
static f32 dc_ahead(const DcBody* b) { return 1.5707963f - b->face - (dc_fronts() ? colo_face_yaw(b->model) : 0.0f); }
/* How far off its front the one giant is seen that the shot is of (radians), 0: not asked. XD's views of one Pokemon while a move is announced
 * and while it waits come from any side, and a giant that fills the picture was a grey column or a back for two seconds: over 45 degrees
 * off its front they turn to three quarters of it (dc_choose: as far as the walls, the others and the trainers let them). */
static f32 dc_averse(const DcPlan* q, f32 bear, f32 from) { return q->front > 0.0f ? fmaxf(0.0f, fabsf(dc_wrap(bear - q->ahead)) - from) : 0.0f; }
/* the middle of its head and trunk */
static void dc_heart(const DcBody* b, f32* m)
{
    const f32 x = 0.5f * (b->core[0][0] + b->core[1][0]), z = 0.5f * (b->core[0][2] + b->core[1][2]), c = cosf(b->face), s = sinf(b->face);
    m[0] = b->feet[0] + c * x + s * z; m[1] = b->feet[1] + 0.5f * (b->core[0][1] + b->core[1][1]); m[2] = b->feet[2] - s * x + c * z;
}
/* Its head and trunk are not always in the middle of all that it is: Tinkaton stood small beside the hammer she carries, which had the middle of the picture, and
 * a long one has its tail there. The lens turns to them as far as all of it stays in the picture. */
static void dc_lean(const DcBody* b, f32 aspect, DcView* v)
{
    f32 box[4], one[4], m[3], r[3], u[3], f[3], d = 0;
    if (!b->giant || b->perch > 0.0f) return;
    dc_heart(b, m);
    m[1] = v->at[1];
    dc_extent(v, aspect, (const f32 (*)[3])b->p, DC_POINTS, box);
    dc_extent(v, aspect, (const f32 (*)[3])&m, 1, one);
    const f32 t = tanf(0.5f * dc_rad * v->fov) * aspect, edge = atanf(0.94f * t), off = atanf(one[0] * t), near = atanf(0.12f * t);
    const f32 turn = off > near ? gmm_bound(edge + atanf(box[0] * t), 0.0f, off - near) : off < -near ? -gmm_bound(edge - atanf(box[1] * t), 0.0f, -off - near) : 0.0f;
    if (fabsf(turn) < 0.002f) return;
    dc_axes(v->eye, v->at, r, u, f);
    for (int i = 0; i < 3; i++) d += (v->at[i] - v->eye[i]) * f[i];
    for (int i = 0; i < 3; i++) v->at[i] = v->eye[i] + d * (cosf(turn) * f[i] + sinf(turn) * r[i]);
}
static f32 dc_hiding(const DcBody* b, int n, u32 set, int main, const f32* eye, int giants)
{
    f32 h = 0, all = 0;
    for (int i = 0; i < n; i++) {
        if (!(set & 1u << i)) continue;
        const f32 w = i == main ? 1.0f : 0.7f;
        h += w * dc_hidden(b, n, i, eye, giants); all += w;
    }
    return all > 0 ? h / all : 0.0f;
}
static void dc_side(const DcPlan* q, int mirror, f32 turn, f32 lift, f32* bear, f32* elev)
{
    *bear = (mirror ? 2.0f * q->face - q->bear : q->bear) + turn;
    *elev = q->elev + lift;
}
/* half of a body's reach across a direction in the plane */
static f32 dc_across(const DcBody* b, f32 bear)
{
    const f32 nx = -sinf(bear), nz = cosf(bear);
    f32 lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < DC_POINTS; i++) { const f32 s = b->p[i][0] * nx + b->p[i][2] * nz; lo = fminf(lo, s); hi = fmaxf(hi, s); }
    return 0.5f * (hi - lo);
}
/* How large its head and trunk stand in the picture is what tells a good side of a giant from a bad one: how much of the world the picture covers there (half its height),
 * against the least that it is from the sides near its front (the logarithm, the first fifth free). Gigantamax Centiskorch lies aslant: from one side of its heading a thin
 * line across the picture, far away, from the other three times as large; and Tinkaton's hammer, on the side of the lens, had the picture to itself and she was small behind it. */
static f32 dc_least;                     /* (the least of it, while a side is chosen; 0: not asked) */
static f32 dc_cover(const DcBody* b, const DcView* v)
{
    f32 m[3], r[3], u[3], f[3], d = 0;
    dc_heart(b, m);
    dc_axes(v->eye, v->at, r, u, f);
    for (int i = 0; i < 3; i++) d += (m[i] - v->eye[i]) * f[i];
    return fmaxf(d, 1.0f) * tanf(0.5f * dc_rad * v->fov);
}
static void dc_least_cover(const DcBody* b, const DcShot* s, f32 elev)
{
    DcView v;
    dc_least = 0.0f;
    for (int k = -3; k <= 3; k++) {
        if (dc_solve(s, dc_ahead(b) + 15.0f * k * dc_rad, elev, &v) > 0.05f) continue;
        dc_lean(b, s->aspect, &v);
        const f32 c = dc_cover(b, &v);
        if (dc_least <= 0.0f || c < dc_least) dc_least = c;
    }
}
static f32 dc_small(const DcBody* b, const DcView* v) { return dc_least > 0.0f ? fmaxf(0.0f, logf(dc_cover(b, v) / dc_least) - 0.2f) : 0.0f; }
/* a shot of two (or more), one of them a giant: not along the line through them, where the nearer one hides the other.
 * Returns how far the bearing has to be turned to the side it is on, so that they are seen apart; 0: they are. */
static f32 dc_off_line(const DcBody* b, int n, u32 set, f32 bear)
{
    f32 push = 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
        if (!(set & 1u << i) || !(set & 1u << j) || !(b[i].giant || b[j].giant)) continue;
        const f32 dx = b[j].feet[0] - b[i].feet[0], dz = b[j].feet[2] - b[i].feet[2], d = hypotf(dx, dz);
        if (d < 1.0f) continue;
        const f32 line = atan2f(dz, dx), apart = asinf(gmm_bound(0.6f * (dc_across(b + i, line) + dc_across(b + j, line)) / d, 0.0f, 0.80f));
        f32 a = dc_wrap(bear - line);
        if (a > 1.5707963f) a -= 3.14159265f; else if (a < -1.5707963f) a += 3.14159265f;
        if (fabsf(a) >= apart) continue;
        const f32 p = (a < 0 ? -apart : apart) - a;
        if (fabsf(p) > fabsf(push)) push = p;
    }
    return push;
}
/* how much of the picture giants cover that stand before its subject and are none of its business, 0..1 */
static f32 dc_veil(const DcBody* b, int n, u32 set, const DcView* v, f32 aspect)
{
    f32 r[3], u[3], f[3], far = 0;
    u32 others = 0;
    int hit = 0;
    for (int i = 0; i < n; i++) if (b[i].giant && b[i].seen && !(set & 1u << i)) others |= 1u << i;
    if (!others) return 0.0f;
    dc_axes(v->eye, v->at, r, u, f);
    for (int k = 0; k < 3; k++) far += (v->at[k] - v->eye[k]) * f[k];
    const f32 ty = far * tanf(0.5f * dc_rad * v->fov), tx = ty * aspect;
    for (int y = -3; y <= 3; y += 2) for (int x = -5; x <= 5; x += 2) {      /* (24 places all over it) */
        f32 to[3];
        for (int k = 0; k < 3; k++) to[k] = v->eye[k] + far * f[k] + x / 6.0f * tx * r[k] + y / 4.0f * ty * u[k];
        for (int i = 0; i < n; i++) if (others & 1u << i && dc_through(b + i, v->eye, to, 1.0f)) { hit++; break; }
    }
    return hit / 24.0f;
}
/* The posts, lamps and trees at the edge of the floor: where, how thick and how high, from the arenas' own triangles (the map of host/xd/battlerims.inc has things only up to 26
 * units, and none of 78) */
static const struct { s16 row, x, z, half, high; } dc_posts[] = {
    { 69, 40, 111, 8, 34 }, { 69, -40, 111, 8, 34 }, { 78, 86, -114, 6, 32 }, { 78, -88, -114, 8, 32 }, { 95, -44, 89, 3, 68 }, { 95, 44, 89, 3, 68 }, { 95, 130, 89, 3, 68 },
    { 97, 116, -119, 2, 44 }, { 97, 117, 124, 2, 44 }, { 97, -124, -119, 2, 44 }, { 97, -123, 124, 2, 44 },
    { 100, 85, -53, 3, 39 }, { 100, 94, 21, 3, 39 }, { 100, 35, -92, 4, 90 }, { 100, -61, -102, 7, 90 }, { 100, 16, -121, 8, 37 }, { 100, 28, -118, 7, 80 } };
static f32 dc_reach = 60.0f;                /* how far before the lens the arena's things count */
/* How much of the picture one of them takes before the lens, 0..1 */
static f32 dc_post(const DcView* v, f32 aspect, const f32* r, const f32* u, const f32* f)
{
    const f32 ty = tanf(0.5f * dc_rad * v->fov), tx = ty * aspect;
    const int row = dc_edges() ? (int)fightFloor_GetFightFloorDataId(0) : -1;
    f32 most = 0.0f;
    for (u32 k = 0; k < sizeof dc_posts / sizeof dc_posts[0]; k++) {
        if (dc_posts[k].row != row) continue;
        const f32 half = (f32)dc_posts[k].half, dx = (f32)dc_posts[k].x - v->eye[0], dz = (f32)dc_posts[k].z - v->eye[2];
        if (dc_reach < 60.0f && hypotf(dx, dz) > dc_reach) continue;
        if (hypotf(dx, dz) < half + 4.0f && v->eye[1] < (f32)dc_posts[k].high + 4.0f) { most = 1.0f; continue; }
        f32 y[2], x = 0.0f, z = 0.0f;
        for (int e = 0; e < 2; e++) {
            const f32 dy = (e ? (f32)dc_posts[k].high : 0.0f) - v->eye[1], far = fmaxf(1.0f, dx * f[0] + dy * f[1] + dz * f[2]);
            y[e] = (dx * u[0] + dy * u[1] + dz * u[2]) / (far * ty);
            x += 0.5f * (dx * r[0] + dy * r[1] + dz * r[2]) / (far * tx); z += 0.5f * far;
        }
        if (dx * f[0] + dz * f[2] < 1.0f) continue;
        const f32 w = fminf(1.0f, x + half / (z * tx)) - fmaxf(-1.0f, x - half / (z * tx)), h = fminf(1.0f, y[1]) - fmaxf(-1.0f, y[0]);
        if (w > 0.0f && h > 0.0f) most = fmaxf(most, 0.25f * w * h);
    }
    return most;
}
static u32 dc_lost;                      /* (trainers who would be out of sight in the view at hand: dc_men_wrong) */
static f32 dc_things(const DcView* v, f32 aspect)
{
    f32 r[3], u[3], f[3];
    if (!dc_edges() || dc_reach < 2.0f) return 0.0f;
    dc_axes(v->eye, v->at, r, u, f);
    return fmaxf(dc_post(v, aspect, r, u, f), colo_rim_before(v->eye, v->at, tanf(0.5f * dc_rad * v->fov), 0.0f, dc_reach));
}
/* How much of the picture a trainer covers who stands close before the lens, 0..1 (or the arena's things do) */
static f32 dc_trainer(const DcView* v, f32 aspect)
{
    f32 r[3], u[3], f[3], most;
    dc_axes(v->eye, v->at, r, u, f);
    const f32 ty = tanf(0.5f * dc_rad * v->fov), tx = ty * aspect;
    most = dc_things(v, aspect);
    for (int k = 0; k < 4; k++) {
        const gptr seq = rd32(0x80478170u + 16 * k), model = seq && rd32(seq + 8) == 1 && rd8(seq + 6) ? rd32(seq + 0x94) : 0;
        if (!model || dc_lost >> k & 1u) continue;
        const f32 d[3] = { rdf32(model + 0x18) - v->eye[0], rdf32(model + 0x1C) + 7.5f - v->eye[1], rdf32(model + 0x20) - v->eye[2] };
        const f32 x = d[0] * r[0] + d[1] * r[1] + d[2] * r[2], y = d[0] * u[0] + d[1] * u[1] + d[2] * u[2], z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
        if (hypotf(d[0], d[2]) < 6.0f) { most = 1.0f; continue; }
        if (z < 1.0f) continue;                       /* (10 wide with arms and coat, 15 high) */
        const f32 w = fminf(1.0f, (x + 5.0f) / (z * tx)) - fmaxf(-1.0f, (x - 5.0f) / (z * tx)), h = fminf(1.0f, (y + 7.5f) / (z * ty)) - fmaxf(-1.0f, (y - 7.5f) / (z * ty));
        if (w > 0.0f && h > 0.0f) most = fmaxf(most, 0.25f * w * h);
    }
    return most;
}
/* How much of the picture one of the usual size takes, wherever its idle motion brings it, that stands before the subject and whom the view is not about, 0..1: the lens
 * went round a giant Excadrill right behind Lunala, and her wing ran across the picture for two seconds. Counted like a trainer. */
extern f32 colo_battle_body_before(gptr model, f32 size, const f32* eye, const f32* r, const f32* u, const f32* f, f32 tx, f32 ty, f32 until);      /* host/xd/modelpose.inc */
static int dc_thirds(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DYNAMAX_THIRDS"); return on; }    /* 0: not asked */
static f32 dc_third(const DcBody* b, int n, const DcPlan* q, const DcView* v, f32 aspect)
{
    f32 r[3], u[3], f[3], most = 0.0f;
    if (!dc_thirds() || q->turn_only || (dcs.kind != DC_FIELD && dcs.kind != DC_ORBIT && dcs.kind != DC_MOVE)) return 0.0f;
    dc_axes(v->eye, v->at, r, u, f);
    const f32 ty = tanf(0.5f * dc_rad * v->fov), tx = ty * aspect;
    for (int i = 0; i < n; i++) {
        if (i == q->main || b[i].giant || !b[i].seen || b[i].unit <= 0.0f) continue;
        f32 far = 0.0f, d = 0.0f;                    /* (the nearest giant of the view, and it) */
        const f32 wide = 0.5f * hypotf(b[i].hi[0] - b[i].lo[0], b[i].hi[2] - b[i].lo[2]);
        for (int k = 0; k < n; k++) if (k != i && q->set & 1u << k && b[k].giant) { const f32 z = hypotf(b[k].feet[0] - v->eye[0], b[k].feet[2] - v->eye[2]); if (far <= 0.0f || z < far) far = z; }
        d = hypotf(b[i].feet[0] - v->eye[0], b[i].feet[2] - v->eye[2]);
        if (far <= 0.0f || d - wide > 0.8f * far) continue;
        most = fmaxf(most, colo_battle_body_before(b[i].model, b[i].unit, v->eye, r, u, f, tx, ty, 0.8f * far));
    }
    return most;
}
/* A trainer belongs behind their Pokemon. XD has them stand there, with giants out 91 units from the middle and those 56: so from low behind a side a trainer was the nearest of all, stood
 * between their two or before one of them and hid up to nine tenths of it, and was the largest figure of the side. That was so in half of the views of the whole field. A view asks
 * of each trainer in the picture how far they are from right (dc_men_wrong): 0, they are behind their own and beside everybody they are nearer than, by a 25th of the picture's width; 1, they
 * cover one who stands beyond them, their own or not, or stand under it, less than one and a half times their height under its feet; or they are nearer than both of theirs and between them, or
 * nearer than the nearest of their own by an eighth of the way and more.
 * The side is chosen with that (dc_take): DC_LOST is what it is worth to have a trainer in the picture, some 45 degrees of turn in a view of the whole field; to stand higher until they are under
 * the picture's lower edge saves nothing. If they are wrong from the side it is taken from all the same (from right behind their Pokemon it cannot be otherwise), they are out of sight in that
 * view from its first picture to its last (dc_men_aside), as in a move's own scenes; and the other one, behind their Pokemon over there, is in it. So is one of whom less than three
 * quarters are over the picture's lower edge as it begins: the hair alone looked in from below. In a view that a trainer is in, its swing ends before they come to stand wrong (dc_swing).
 * COLO_TRAINER_BEHIND=0: as before */
#define DC_LOST 0.35f
#define DC_ASTRAY 0.2f                  /* (over this a trainer is wrong) */
extern int colo_battle_man(gptr model, f32* points);         /* host/xd/modelpose.inc */
extern int colo_trainer_behind(void);
static struct { gptr model; int out; f32 own[DC_POINTS][3]; } dc_man[4];      /* the grid's four, their outermost points from where they stand, as the view began; out: this view has none of them */
static gptr dc_man_at(int row)          /* (the trainer's model, 0: there is none, or it is out of sight) */
{
    const gptr seq = rd32(0x80478170u + 16 * row);
    return seq && rd32(seq + 8) == 1 && rd8(seq + 6) ? rd32(seq + 0x94) : 0;
}
/* as a view begins (fresh), and in it whoever comes into sight, or back into it: returns those, a bit for each row */
static u32 dc_men_look(int fresh)
{
    u32 come = 0;
    for (int k = 0; k < 4 && colo_trainer_behind(); k++) {
        const gptr model = dc_man_at(k);
        if (fresh) dc_man[k].out = 0;
        else if (!model || (model == dc_man[k].model && !dc_man[k].out)) continue;
        dc_man[k].model = model && colo_battle_man(model, dc_man[k].own[0]) ? model : 0;
        if (dc_man[k].model) come |= 1u << k;
    }
    return come;
}
/* A body in the picture (in halves of its height) for all that follows: how far it reaches in eight directions, a half turn of them; how far off its middle is, over the ground; 0: it is
 * out of it */
enum { DC_WAYS = 8 };
static const f32 dc_ways[DC_WAYS][2] = { { 1, 0 }, { 0, 1 }, { 0.70710678f, 0.70710678f }, { 0.70710678f, -0.70710678f }, { 0.92387953f, 0.38268343f }, { 0.38268343f, 0.92387953f },
                                         { 0.92387953f, -0.38268343f }, { 0.38268343f, -0.92387953f } };
typedef struct { f32 lo[DC_WAYS], hi[DC_WAYS], deep; } DcOutline;
static int dc_outline(const f32 (*p)[3], const f32* from, const f32* mid, const DcView* v, f32 t, f32 aspect, const f32* r, const f32* u, const f32* f, DcOutline* o)
{
    o->deep = ((mid[0] - v->eye[0]) * f[0] + (mid[2] - v->eye[2]) * f[2]) / fmaxf(hypotf(f[0], f[2]), 0.01f);
    if (o->deep < 1.0f) return 0;
    for (int w = 0; w < DC_WAYS; w++) { o->lo[w] = 1e9f; o->hi[w] = -1e9f; }
    for (int i = 0; i < DC_POINTS; i++) {
        const f32 d[3] = { p[i][0] + from[0] - v->eye[0], p[i][1] + from[1] - v->eye[1], p[i][2] + from[2] - v->eye[2] };
        const f32 z = t * fmaxf(d[0] * f[0] + d[1] * f[1] + d[2] * f[2], 1.0f), x = (d[0] * r[0] + d[2] * r[2]) / z, y = (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / z;
        for (int w = 0; w < DC_WAYS; w++) { const f32 s = x * dc_ways[w][0] + y * dc_ways[w][1]; o->lo[w] = fminf(o->lo[w], s); o->hi[w] = fmaxf(o->hi[w], s); }
    }
    return o->lo[0] < aspect && o->hi[0] > -aspect && o->lo[1] < 1.0f;      /* (it may be under the lower edge) */
}
/* (a battler's: all of one that is up on a column) */
static int dc_outline_of(const DcBody* b, const DcView* v, f32 t, f32 aspect, const f32* r, const f32* u, const f32* f, DcOutline* o)
{
    static const f32 none[3];
    f32 m[3], all[DC_POINTS][3];
    dc_heart(b, m);
    if (b->perch <= 0.0f) return dc_outline(b->p, none, m, v, t, aspect, r, u, f, o);
    memcpy(all, b->p, sizeof all);
    for (int i = 0; i < DC_POINTS; i++) all[i][1] -= b->under[i];
    return dc_outline((const f32 (*)[3])all, none, m, v, t, aspect, r, u, f, o);
}
/* each: how wrong each of the four stands (0: right, or not in the picture); returns the worst. For its swing; for the choice of a side: under its lower edge a trainer counts too; as it begins:
 * so does what that edge cuts off them */
enum { DC_MEN_SWING, DC_MEN_SIDE, DC_MEN_BEGIN };
static f32 dc_men_wrong(const DcBody* b, int n, const DcView* v, f32 aspect, int when, f32* each)
{
    f32 r[3], u[3], f[3], worst = 0.0f;
    DcOutline man, body[DC_BODIES];
    int in[DC_BODIES], have = 0;
    const f32 t = tanf(0.5f * dc_rad * v->fov), least = 0.08f * aspect;
    for (int k = 0; k < 4; k++) each[k] = 0.0f;
    if (!colo_trainer_behind()) return 0.0f;
    dc_axes(v->eye, v->at, r, u, f);
    for (int k = 0; k < 4; k++) {
        const gptr model = dc_man_at(k);
        if (!model || model != dc_man[k].model) continue;
        const f32 at[3] = { rdf32(model + 0x18), rdf32(model + 0x1C), rdf32(model + 0x20) };
        if (!dc_outline((const f32 (*)[3])dc_man[k].own, at, at, v, t, aspect, r, u, f, &man) || (when != DC_MEN_SIDE && man.hi[1] < -1.0f)) continue;
        for (int i = 0; i < n && !have; i++) in[i] = b[i].seen && dc_outline_of(b + i, v, t, aspect, r, u, f, &body[i]) && body[i].hi[1] > -1.0f;
        have = 1;
        f32 wrong = 0.0f, near = 1e9f, side[2] = { 1e9f, -1e9f };
        int own = 0;
        for (int i = 0; i < n; i++) {
            if (!in[i]) continue;
            if (b[i].place / 3 == k) { const f32 x = 0.5f * (body[i].lo[0] + body[i].hi[0]); near = fminf(near, body[i].deep); side[0] = fminf(side[0], x); side[1] = fmaxf(side[1], x); own++; }
            if (man.deep > body[i].deep - 2.0f) continue;                /* (the trainer is behind it) */
            f32 apart = -1e9f;
            for (int w = 0; w < DC_WAYS; w++) {
                const f32 over = 1.5f * (man.hi[1] - man.lo[1]) * dc_ways[w][1];
                apart = fmaxf(apart, fmaxf(man.lo[w] + fminf(over, 0.0f) - body[i].hi[w], body[i].lo[w] - man.hi[w] - fmaxf(over, 0.0f)));
            }
            wrong = fmaxf(wrong, (least - apart) / least);
        }
        const f32 x = 0.5f * (man.lo[0] + man.hi[0]);
        if (own > 1 && man.deep < near) wrong = fmaxf(wrong, fminf(x - side[0], side[1] - x) / least);
        if (own) wrong = fmaxf(wrong, (1.0f - man.deep / near - 0.12f) / 0.06f);
        if (when == DC_MEN_BEGIN && man.hi[1] + 1.0f < 0.75f * (man.hi[1] - man.lo[1])) wrong = 1.0f;
        each[k] = gmm_bound(wrong, 0.0f, 1.0f);
        worst = fmaxf(worst, each[k]);
    }
    return worst;
}
/* what that costs a side (worth: one of them lost), and dc_lost: who would be */
static f32 dc_men_cost(const DcBody* b, int n, const DcView* v, f32 aspect, f32 worth)
{
    f32 man[4], cost = 0.0f;
    dc_lost = 0;
    if (dc_men_wrong(b, n, v, aspect, DC_MEN_SIDE, man) > 0.0f) for (int k = 0; k < 4; k++) { cost += worth * man[k]; if (man[k] > DC_ASTRAY) dc_lost |= 1u << k; }
    return cost;
}
/* How little of its face one shows to an eye on this side of it, 0 (free) .. 1: it is turned away, or its own wing, arm or claw is before it
 * (pokemonscale.c colo_face_hidden: measured off its model, every 15 degrees). A giant that had another one before it was shown from its back:
 * nothing was before the back. */
extern f32 colo_face_hidden(gptr model, f32 side);
static f32 dc_faceless(const DcBody* b, f32 bear, int back)
{
    const f32 a = dc_wrap(1.5707963f - b->face - bear), h = gmm_bound((colo_face_hidden(b->model, a) - 0.40f) / 0.35f, 0.0f, 1.0f);
    const f32 away = gmm_bound((fabsf(dc_wrap(bear - dc_ahead(b))) - 95 * dc_rad) / (45 * dc_rad), 0.0f, 1.0f);
    return back ? fmaxf(h, away) : (1.0f - away) * h;
}
/* a giant the view is not about, cut by the picture's edge: worth the other side or one step of the turn, no more */
static f32 dc_piece(const DcBody* b, int n, u32 set, const DcView* v, f32 aspect)
{
    f32 box[4], most = 0;
    for (int i = 0; i < n; i++) {
        if (set & 1u << i || !b[i].seen || !b[i].giant) continue;
        const f32 in = dc_extent(v, aspect, (const f32 (*)[3])b[i].p, DC_POINTS, box);
        if (in > 0.0f && in < 0.85f) most = 0.14f;
    }
    return most;
}
static f32 dc_cuts;                      /* how much the last one of these left out (dc_solve) */
/* (the battle's own views and the words: what a move's recorded camera shows is its own) */
static int dc_faces(void) { return dcs.kind == DC_FIELD || dcs.kind == DC_ORBIT || dcs.kind == DC_MOVE || dcs.kind == DC_TRACK_FIELD; }
static f32 dc_best_yet = 1e9f;              /* (while a side is chosen: one that is already worse than the best so far is not judged to the end) */
static f32 dc_paid, dc_bare;                /* (what the trainers, and the view before, cost the side at hand; the least that one costs without that: no trainer has a view show one giant and leave the others) */
/* A cut from one view of the whole field to the next that begins nearly where that one stood is a jerk of the picture, no new view; and with a giant out most of the waiting views are of the
 * whole field, more of them from the same few sides since those have the trainers right. So a side less than 18 degrees from there costs as much as one with a trainer who stands wrong, and
 * nothing for it from 30 degrees on (COLO_DYNAMAX_STEADY=0: nothing) */
static struct { int on; f32 way[3]; } dc_last;      /* (while a side is chosen) from the middle of the one before to its eye, of length 1 */
static f32 dc_again(const DcView* v)
{
    f32 a = 0, l = 0;
    if (!dc_last.on) return 0.0f;
    for (int k = 0; k < 3; k++) { const f32 w = v->eye[k] - v->at[k]; a += w * dc_last.way[k]; l += w * w; }
    return DC_LOST * gmm_bound((a / sqrtf(l) - 0.866f) / (0.951f - 0.866f), 0.0f, 1.0f);      /* (30 degrees, 18) */
}
static f32 dc_take(const DcBody* b, int n, const DcPlan* q, int mirror, f32 turn, f32 lift, DcView* v)
{
    f32 bear, elev, cost = 0;
    dc_paid = 0.0f;
    dc_side(q, mirror, turn, lift, &bear, &elev);
    const f32 own = 0.95f * dc_averse(q, bear, q->front) + (mirror ? 0.12f : 0.0f) + fabsf(turn) * 0.42f + fabsf(lift) * 0.9f;
    if (q->turn_only) {
        const f32 d = q->dist;
        v->eye[0] = q->centre[0] + d * cosf(elev) * cosf(bear); v->eye[1] = q->centre[1] + d * sinf(elev); v->eye[2] = q->centre[2] + d * cosf(elev) * sinf(bear);
        v->fov = q->s.fov;
        for (int k = 0; k < 3; k++) v->at[k] = q->centre[k];
        if (!dc_room(v->eye, q->s.floor)) cost += 1.0f;
    } else {
        DcShot s = q->s;
        s.high += fmaxf(0.0f, lift) * 180.0f;
        const f32 cuts = dc_cuts = dc_solve(&s, bear, elev, v), wide = fmaxf(0.0f, v->fov - 64.0f) / 20.0f;
        if (q->front > 0.0f) { dc_lean(b + q->main, s.aspect, v); cost += 2.5f * dc_small(b + q->main, v); }
        cost += 4.0f * cuts + fmaxf(0.0f, v->fov - fmaxf(q->s.fov, 52.0f)) / 40.0f + 0.6f * wide * wide;
        if (q->s.n > DC_POINTS) cost += 2.0f * fabsf(dc_off_line(b, n, q->set, bear));
        if (dc_faces()) for (int i = 0; i < n; i++) if (q->set & 1u << i && b[i].giant) cost += (q->main >= 0 ? 0.60f : 0.25f) * dc_faceless(b + i, bear, q->main >= 0);
        cost += 2.0f * dc_veil(b, n, q->set, v, q->s.aspect);     /* (the back or a wing of one at the picture's edge) */
    }
    if (cost + own > dc_best_yet + 1e-4f) return cost + own;
    if (!q->turn_only) cost += dc_piece(b, n, q->set, v, q->s.aspect);
    cost += 3.0f * dc_hiding(b, n, q->set, q->main, v->eye, q->turn_only);
    if (cost + own > dc_best_yet + 1e-4f) return cost + own;
    cost += dc_paid = dc_men_cost(b, n, v, q->s.aspect, dcs.kind == DC_FIELD ? DC_LOST : 0.3f * DC_LOST) + dc_again(v);
    cost += 5.0f * fmaxf(0.0f, fmaxf(dc_trainer(v, q->s.aspect), dc_third(b, n, q, v, q->s.aspect)) - 0.05f);
    dc_lost = 0;
    for (int i = 0; i < n; i++) {
        if (!b[i].seen || (q->turn_only && !b[i].giant)) continue;   /* (a shot of a small one is XD's own but for the giants) */
        if (dc_within(b + i, v->eye, 5.0f)) cost += 6.0f;
        else if (b[i].giant && i != q->main && dc_within(b + i, v->eye, 22.0f)) cost += 0.4f;      /* (its side fills the picture's edge) */
    }
    return cost + 0.95f * dc_averse(q, bear, q->front) + (mirror ? 0.12f : 0.0f) + fabsf(turn) * 0.42f + fabsf(lift) * 0.9f;
}
/* the side to take the shot from: the least change of it that shows the subject; returns what is wrong with it even so */
static f32 dc_choose(const DcBody* b, int n, const DcPlan* q)
{
    DcView v;
    f32 best = 1e9f, bare = 1e9f, off[2], elev;
    if (q->front > 0.0f) dc_least_cover(b + q->main, &q->s, q->elev);
    for (int m = 0; m < 2; m++) {        /* (from each side first off the line through two) */
        dc_side(q, m, 0.0f, 0.0f, &off[m], &elev);
        off[m] = !q->turn_only && q->s.n > DC_POINTS ? dc_off_line(b, n, q->set, off[m]) : 0.0f;
    }
    for (int l = 0; l < 3; l++) for (int m = 0; m < 2; m++) for (int t = -11; t <= 12; t++) {
        const f32 turn = t * 15.0f * dc_rad + off[m], lift = l * 13.0f * dc_rad;
        if ((m ? 0.12f : 0.0f) + fabsf(turn) * 0.42f + lift * 0.9f >= best) continue;
        dc_best_yet = best;
        const f32 c = dc_take(b, n, q, m, turn, lift, &v);
        bare = fminf(bare, c - dc_paid);
        if (c < best) { best = c; dcs.mirror = m; dcs.turn = turn; dcs.lift = lift; }
    }
    dc_least = 0.0f; dc_best_yet = 1e9f; dc_bare = bare;
    return best;
}
/* what the shot wants to show: returns 0 when it is none of a giant's business */
static int dc_plan(const DcBody* b, int n, const DcView* own, f32 aspect, DcPlan* q, f32 (*cloud)[3])
{
    memset(q, 0, sizeof *q);
    q->main = -1;
    dc_broad = dcs.kind == DC_FIELD ? 1.1f : 0.8f;         /* (the whole field: both sides of it quite free) */
    if (dcs.kind == DC_TRAINER) return 0;
    int giants = 0;
    for (int i = 0; i < n; i++) {
        if (b[i].giant && b[i].seen) giants |= 1 << i;
        if (b[i].model == dcs.subject) q->main = i;
    }
    f32 d[3], l = 0, fill = 0;
    for (int k = 0; k < 3; k++) { d[k] = own->eye[k] - own->at[k]; l += d[k] * d[k]; }
    l = sqrtf(l); if (l < 1e-3f) return 0;
    q->bear = atan2f(d[2], d[0]); q->elev = asinf(gmm_bound(d[1] / l, -1, 1));
    if (dcs.kind == DC_FIELD) {
        for (int i = 0; i < n; i++) if (b[i].seen) q->set |= 1u << i;
        q->main = -1; fill = 0.88f;
        q->elev = gmm_bound(q->elev, -6 * dc_rad, 10 * dc_rad);
    } else if (dcs.kind == DC_ORBIT || dcs.kind == DC_MOVE) {
        if (q->main < 0) {                               /* (its model was made anew since: the one at its place) */
            const f32* p = dcs.had ? dcs.home : own->at;
            f32 best = dcs.gone == dcs.shot + 1 ? 0.0f : dcs.had ? 12.0f : 1e9f;
            for (int i = 0; i < n; i++) {
                const f32 far = hypotf(b[i].feet[0] - p[0], b[i].feet[2] - p[2]);
                if (far < best) { best = far; q->main = i; }
            }
            if (q->main < 0) { dcs.gone = dcs.shot + 1; return 0; }      /* (it has fainted: the shot does not swing to the giant) */
        }
        q->set = 1u << q->main;
        if (b[q->main].giant) {
            /* (from the Pokemon's place: the point XD looks at is a joint of it, a giant's moves by tens of units as it breathes) */
            const DcBody* m = b + q->main;
            const f32 dx = own->eye[0] - m->feet[0], dz = own->eye[2] - m->feet[2], far = hypotf(dx, dz);
            DcBody o;
            dc_body(m->model, DC_OWN, 1.0f, &o);
            fill = fmaxf(o.hi[1] - o.lo[1], 0.75f * fmaxf(o.hi[0] - o.lo[0], o.hi[2] - o.lo[2])) / (2.0f * fmaxf(far, 10.0f) * tanf(0.5f * dc_rad * own->fov));
            if (far > 4.0f) { q->bear = atan2f(dz, dx); q->elev = atan2f(own->eye[1] - m->feet[1] - 0.5f * (o.lo[1] + o.hi[1]), far); }
            /* XD looks down at a Pokemon from over its head: from up there a giant is none */
            q->elev = gmm_bound(0.4f * q->elev - 18 * dc_rad, -12 * dc_rad, 10 * dc_rad);
        }
    } else {
        /* a recorded camera, made round Pokemon of their own size: whom does it show? One that is not a move's (a recall, a condition) is of its
         * Pokemon alone, whoever is behind it: with a giant partner there the shot was built round that one from the other side, and the
         * one recalled was gone behind him */
        const int alone = dcs.kind == DC_TRACK_OWN && (q->main < 0 || !b[q->main].giant);
        if (alone && q->main < 0) return 0;
        if (alone) q->set = 1u << q->main;
        for (int i = 0; i < n && !alone; i++) {
            DcBody o; f32 box[4];
            if (!b[i].seen) continue;
            if (b[i].giant) dc_body(b[i].model, DC_OWN, 1.0f, &o); else o = b[i];
            const f32 in = dc_extent(own, aspect, (const f32 (*)[3])o.p, DC_POINTS, box);
            f32 m[3], mb[4];
            dc_middle(&o, m);
            const f32 (*mp)[3] = (const f32 (*)[3])&m;
            const f32 mid = dc_extent(own, aspect, mp, 1, mb);
            const int had = (dcs.had & 1u << i) != 0;    /* (once in it, it stays until it is well out of it) */
            if (had ? in < 0.08f && fmaxf(fmaxf(-mb[0], mb[1]), fmaxf(-mb[2], mb[3])) > 1.25f : in < 0.25f && mid < 0.5f) continue;
            q->set |= 1u << i;
            fill = fmaxf(fill, 0.5f * fmaxf(box[1] - box[0], box[3] - box[2]));
        }
        if (q->main >= 0 && b[q->main].seen && !q->set) q->set |= 1u << q->main;
        if (!q->set) return 0;
        if (dcs.kind == DC_TRACK_FIELD) q->set |= (u32)giants;     /* (else the one it does not show stands in its way) */
        if (q->main < 0 || !(q->set & 1u << q->main)) for (int i = 0; i < n; i++) if (q->set & 1u << i) { q->main = i; if (b[i].giant) break; }
        if (q->set & (u32)giants) q->elev = gmm_bound(0.6f * q->elev - 4 * dc_rad, -12 * dc_rad, 32 * dc_rad);
    }
    if (dcs.only) for (int i = 0; i < n; i++) if (b[i].place + 1 == dcs.only && q->set & (u32)giants & 1u << i) { q->set = 1u << i; q->main = i; }
    q->face = q->main >= 0 ? 1.5707963f - b[q->main].face : 0.0f;   /* (the way it looks, as a bearing) */
    q->ahead = q->main >= 0 ? dc_ahead(b + q->main) : 0.0f;
    /* (the weather's own shot swings round the whole field from its far side; with a giant alone in it, it is his, and he had his back to us) */
    if ((dcs.kind == DC_ORBIT || dcs.kind == DC_MOVE || (dcs.kind == DC_TRACK_FIELD && q->main >= 0 && q->set == 1u << q->main)) && q->main >= 0 && b[q->main].giant && dc_fronts())
        q->front = (fabsf(dc_wrap(q->bear - q->ahead)) > 45 * dc_rad ? 35 : 45) * dc_rad;
    q->s.aspect = aspect; q->s.floor = 1e9f;
    for (int i = 0; i < n; i++) q->s.floor = fminf(q->s.floor, b[i].feet[1]);
    if (!(q->set & (u32)giants)) {       /* one of its own size: its shot as it is, unless a giant stands in it */
        if (q->main < 0) return 0;
        q->turn_only = 1; q->s.fov = own->fov;
        dc_middle(b + q->main, q->centre);
        f32 e = 0;
        for (int k = 0; k < 3; k++) { const f32 w = own->eye[k] - q->centre[k]; e += w * w; }
        q->dist = sqrtf(e);
        if (q->dist < 1.0f) return 0;
        q->bear = atan2f(own->eye[2] - q->centre[2], own->eye[0] - q->centre[0]);
        q->elev = asinf(gmm_bound((own->eye[1] - q->centre[1]) / q->dist, -1, 1));
        return 1;
    }
    f32 top = 0;
    int c = 0;
    for (int i = 0; i < n; i++) {
        if (!(q->set & 1u << i)) continue;
        memcpy(cloud[c], b[i].p, sizeof b[i].p); c += DC_POINTS;
        if (b[i].giant) top = fmaxf(top, b[i].hi[1]);
        if (c + DC_POINTS > DC_CLOUD) break;
    }
    if (top < 90.0f && dcs.kind != DC_FIELD) q->elev += (1.0f - top / 90.0f) * 14 * dc_rad;    /* (a low one: its back too) */
    q->s.p = (const f32 (*)[3])cloud; q->s.n = c;
    q->s.fill = dcs.kind == DC_FIELD ? fill : gmm_bound(fill, 0.62f, 0.88f);
    q->s.up = fminf(q->s.fill, dcs.under > 0.0f ? dcs.under : 0.56f); q->s.down = fminf(2.0f * q->s.fill - q->s.up, 0.90f);     /* (its head under the HP boxes) */
    q->s.fov = gmm_bound(1.15f * own->fov, 42.0f, 58.0f); q->s.wide = 76.0f;
    q->s.low = 4.0f; q->s.high = fmaxf(32.0f, 0.62f * top);
    q->s.near = 12.0f;
    if (q->main >= 0 && b[q->main].perch > 0.0f) q->elev = dc_from_above(b + q->main, q->bear, &q->s);
    return 1;
}
/* The second row of HP bars: bit 0 when the left side's is up and stays, bit 1 the right side's (menus 0x40 and 0x41; one told to close counts its last ticks) */
static int dc_second_row(void)
{
    extern u8 menuIsCheck(u32 menu);
    extern s32 fightFloor_GetStatusMenuCnt(s32 menu);
    int up = 0;
    for (int k = 0; k < 2; k++) if (menuIsCheck(0x40 + k) && (s8)fightFloor_GetStatusMenuCnt(0x40 + k) < 0) up |= 1 << k;
    return up;
}
static void dc_log(const DcBody* b, int n, const char* src, const DcView* own, const DcView* v, f32 aspect)
{
    static u32 last;
    const u32 now = colo_retrace_count();
    if (!dc_logging() || now - last < (u32)dc_logging()) return;
    last = now;
    char line[900];
    int w = snprintf(line, sizeof line, "dcam: %u %s kind %d shot %u bars %d room %d subject %08x game %.1f %.1f %.1f at %.1f %.1f %.1f fov %.1f shown %.1f %.1f %.1f at %.1f %.1f %.1f fov %.1f side %d %.0f %.0f", now, src, dcs.kind, dcs.shot, dc_second_row(), dc_room(v->eye, b[0].feet[1]), dcs.subject,
                     (double)own->eye[0], (double)own->eye[1], (double)own->eye[2], (double)own->at[0], (double)own->at[1], (double)own->at[2], (double)own->fov,
                     (double)v->eye[0], (double)v->eye[1], (double)v->eye[2], (double)v->at[0], (double)v->at[1], (double)v->at[2], (double)v->fov, dcs.mirror, (double)(dcs.turn / dc_rad), (double)(dcs.lift / dc_rad));
    for (int i = 0; i < n && w < (int)sizeof line - 120; i++) {
        f32 box[4];
        const f32 in = dc_extent(v, aspect, (const f32 (*)[3])b[i].p, DC_POINTS, box);
        w += snprintf(line + w, sizeof line - w, " | %d%s%s%s k %.1f in %.2f box %.2f %.2f %.2f %.2f hid %.2f", b[i].place, b[i].giant ? "G" : "n", b[i].seen ? "" : "-", dcs.set & 1u << i ? "*" : "", (double)b[i].k, (double)in,
                      (double)box[0], (double)box[1], (double)box[2], (double)box[3], (double)dc_hidden(b, n, i, v->eye, 0));
        if (!b[i].giant && b[i].seen) {              /* (how much of the picture it takes, wherever its idle motion brings it) */
            f32 r[3], u[3], f[3];
            const f32 ty = tanf(0.5f * dc_rad * v->fov);
            dc_axes(v->eye, v->at, r, u, f);
            w += snprintf(line + w, sizeof line - w, " takes %.2f", (double)colo_battle_body_before(b[i].model, b[i].unit, v->eye, r, u, f, ty * aspect, ty, 1000.0f));
        }
    }
    colo_log("%s\n", line);
}
/* what is wrong with the shot from this bearing (0: nothing): what the arena's edge cuts off, a body before its subject or
 * round the eye */
static f32 dc_wrong(const DcBody* b, int n, const DcPlan* q, f32 bear, DcView* v)
{
    f32 own, elev;
    dc_side(q, dcs.mirror, dcs.turn, dcs.lift, &own, &elev);
    dc_cuts = 0;
    dc_take(b, n, q, dcs.mirror, dcs.turn + dc_wrap(bear - own), dcs.lift, v);
    f32 w = q->turn_only ? 0.0f : dc_cuts;
    if (!q->turn_only && q->s.n > DC_POINTS && fabsf(dc_off_line(b, n, q->set, bear)) > 0.02f) w = 1.0f;
    w = fmaxf(w, 3.0f * dc_averse(q, bear, 60 * dc_rad));         /* (nor does it swing on round to its back) */
    if (q->main >= 0) w = fmaxf(w, 0.8f * dc_hidden(b, n, q->main, v->eye, q->turn_only));
    else for (int i = 0; i < n; i++) if (q->set & 1u << i) w = fmaxf(w, 0.8f * dc_hidden(b, n, i, v->eye, 1));     /* (the whole field: both sides of it) */
    if (q->main >= 0 && b[q->main].giant && dc_faces()) w = fmaxf(w, 0.6f * dc_faceless(b + q->main, bear, 1));
    w = fmaxf(w, 2.0f * (dc_trainer(v, q->s.aspect) - 0.05f));
    for (int i = 0; i < n; i++) if (i != q->main && b[i].seen && (b[i].giant || !q->turn_only) && dc_within(b + i, v->eye, 4.0f)) w = 1.0f;
    return w;
}
/* The place a calm view is taken from may not leap on its way. One degree farther round the field a kerb begins, or the room is only half as deep: the nearest place that shows everybody
 * was another one there, sixty units away, half as high or with a lens of 80 degrees, and the eye ran there within half a second and back again a second later (with giants, in the
 * arenas 48, 75, 95, 99, 100). The view ends its way before that, as before a wall, and the one of the whole field goes back. COLO_DYNAMAX_STEADY=0: it leaps */
static int dc_steady(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_DYNAMAX_STEADY"); return on; }
static int dc_leapt(const DcView* v, f32 step)       /* (step: how far the game's own view went meanwhile, round it, up and with its lens, radians) */
{
    const f32 *a = v->eye, *o = dcs.to.eye, far = hypotf(a[0] - v->at[0], a[2] - v->at[2]);
    return sqrtf((a[0] - o[0]) * (a[0] - o[0]) + (a[1] - o[1]) * (a[1] - o[1]) + (a[2] - o[2]) * (a[2] - o[2])) > 1.0f + 1.5f * step * far || fabsf(v->fov - dcs.to.fov) > 0.5f + 1.5f * step / dc_rad;
}
/* the same with one of the usual size that comes before the lens (dc_third): more of it than as the shot began is wrong, whatever else is allowed; with the trainers; and with a leap.
 * dc_only: the first of these that is wrong where nothing else is, dc_astray: how wrong a trainer is there */
enum { DC_ONLY_NOT, DC_ONLY_LEAP, DC_ONLY_MEN };
static int dc_only, dc_may_leap;
static f32 dc_astray;
static f32 dc_swing(const DcBody* b, int n, const DcPlan* q, f32 bear, DcView* v)
{
    f32 man[4];
    const f32 w = fmaxf(dc_wrong(b, n, q, bear, v), dcs.allow + 2.0f * (dc_third(b, n, q, v, q->s.aspect) - dcs.third));
    const int leapt = !dc_may_leap && dc_steady() && !q->turn_only && (dcs.kind == DC_FIELD || dcs.kind == DC_ORBIT) && dc_leapt(v, fabsf(dc_wrap(bear - dcs.bear)) + fabsf(q->elev - dcs.own[0]) + fabsf(q->s.fov - dcs.own[1]) * dc_rad);
    dc_astray = dc_men_wrong(b, n, v, q->s.aspect, DC_MEN_SWING, man);
    dc_only = w > dcs.allow ? DC_ONLY_NOT : leapt ? DC_ONLY_LEAP : dc_astray > DC_ASTRAY ? DC_ONLY_MEN : DC_ONLY_NOT;
    return leapt ? fmaxf(w, dcs.allow + 1.0f) : fmaxf(w, dcs.allow + dc_astray - DC_ASTRAY);
}
/* The shot as it moves: its swing ends where the wall behind a giant begins or another one comes before its subject, and
 * the eye waits there on its side of it.
 * The recorded turn of the weather and of what ends goes on behind one side for four seconds: waiting there the eye came into a bad place after all, and the nearest good one was beyond the trainer:
 * 54 degrees round behind it within half a second, and 30 back a second later. It rests for good where it stops first, and all of it: the recorded lens goes on closing, whom it shows
 * grew fewer, and the eye went to half the distance for those. COLO_TRAINER_BEHIND=0: as before */
static void dc_follow(const DcBody* b, int n, const DcPlan* q, int cut, DcView* v)
{
    const int turns = dcs.kind == DC_TRACK_FIELD && colo_trainer_behind();
    int stays = 0, same = 1;
    f32 bear, elev, from, w, lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (int i = 0; i < q->s.n; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], q->s.p[i][k]); hi[k] = fmaxf(hi[k], q->s.p[i][k]); }
    for (int k = 0; k < 3 && q->s.n; k++) { same &= fabsf(lo[k] - dcs.lo[k]) + fabsf(hi[k] - dcs.hi[k]) < 0.5f; dcs.lo[k] = lo[k]; dcs.hi[k] = hi[k]; }
    dc_side(q, dcs.mirror, dcs.turn, dcs.lift, &bear, &elev);
    if (cut) {
        dcs.bear = dcs.want = bear; dcs.allow = fmaxf(0.2f, dc_wrong(b, n, q, bear, v) + 0.05f);
        dcs.third = fmaxf(0.10f, dc_third(b, n, q, v, q->s.aspect) + 0.03f);
        dcs.rests = 0; dcs.to = *v; dcs.own[0] = q->elev; dcs.own[1] = q->s.fov;
        return;
    }
    const f32 most = fabsf(dc_wrap(bear - dcs.want)) + 1.0f * dc_rad, way = turns && dcs.rests ? 0.0f : gmm_bound(dc_wrap(bear - dcs.bear), -most, most);
    const int steps = 1 + (int)(fabsf(way) / (4 * dc_rad));
    dcs.want = bear;
    from = dcs.bear;
    for (int i = 1; i <= steps; i++) {
        f32 good = dcs.bear + way * (i - 1) / steps, bad = dcs.bear + way * i / steps;
        w = dc_swing(b, n, q, bad, v);
        if (w <= dcs.allow) { from = bad; continue; }
        const f32 next = dc_only == DC_ONLY_MEN ? dc_astray : 1e9f;
        if (i == 1 && dc_swing(b, n, q, from, v) > dcs.allow) {   /* (it is in a bad place now: to the nearest good one) */
            if (dc_only == DC_ONLY_LEAP) { stays = same; break; }     /* (with everybody as he was it stays; there, if one has come, gone or grown) */
            if (dc_only == DC_ONLY_MEN && !turns) {               /* (not for a trainer's sake, a hair over what is right as somebody breathes: on if that is better for them, else it waits) */
                if (next < dc_astray) { from = bad; continue; }
                break;
            }
            dc_may_leap = 1;
            w = dc_swing(b, n, q, bad, v);
            f32 least = w, to = from;
            const int fine = !turns && dc_steady() ? 3 : 0;      /* (a wing's breath that comes before somebody is worth a step aside of one degree, not of six) */
            for (int k = 1; k <= (turns ? 2 : 24 + fine) && least > dcs.allow; k++) for (int side = -1; side <= 1; side += 2) {
                const f32 a = from + side * (k <= fine ? 1 << (k - 1) : 6 * (k - fine)) * dc_rad;
                w = dc_swing(b, n, q, a, v);
                if (w < least - 0.02f) { least = w; to = a; }
            }
            from = to;
            dc_may_leap = 0;
            if (turns) { dcs.rests = 1; dcs.allow = fmaxf(dcs.allow, least); }
            break;
        }
        for (int k = 0; k < 4; k++) { const f32 m = 0.5f * (good + bad); if (dc_swing(b, n, q, m, v) <= dcs.allow) good = m; else bad = m; }
        from = good;
        dcs.rests = turns;
        break;
    }
    dcs.bear = dc_wrap(from);
    dc_wrong(b, n, q, dcs.bear, v);
    if (stays) *v = dcs.to; else dcs.to = *v;
    dcs.own[0] = q->elev; dcs.own[1] = q->s.fov;
    if (dcs.kind == DC_FIELD && fabsf(dc_wrap(bear - dcs.bear)) > 0.3f * dc_rad) {      /* (the view of the whole field goes on turning: back the way it came) */
        dcs.mirror = !dcs.mirror;
        dc_side(q, dcs.mirror, 0.0f, dcs.lift, &bear, &elev);
        dcs.turn = dc_wrap(dcs.bear - bear); dcs.want = dcs.bear;
    }
}
/* Two against two there are two bars on each side, down to a third of the picture, and in the waiting views a giant's head stood behind the lower one: the views
 * leave room for one row. So does a text's where such a bar is up as it begins ("protected itself!" after a move on several: all four are); the most have one bar. Asked at the cut, for the way the shot swings too, so that it stays as it begins: how high the
 * giants may reach where a crown would be in the place of a bar, as far as the room has the place to stand back. 0: none would, or it has not. */
static f32 dc_under(const DcBody* b, int n, const DcPlan* q)
{
    static const f32 lower[2] = { 0.28f, 0.42f };
    DcShot s = q->s;
    DcView v;
    f32 bear, elev, box[4];
    int behind = 0;
    if (!g6_is_doubles() || (dcs.kind != DC_FIELD && dcs.kind != DC_ORBIT && dcs.kind != DC_MOVE) || q->turn_only) return 0.0f;
    const int row = dcs.kind == DC_MOVE ? dc_second_row() : 3;
    if (!row) return 0.0f;
    s.high += fmaxf(0.0f, dcs.lift) * 180.0f;
    for (int t = -2; t <= 2 && !behind; t++) {
        dc_side(q, dcs.mirror, dcs.turn + 10.0f * t * dc_rad, dcs.lift, &bear, &elev);
        dc_solve(&s, bear, elev, &v);
        if (q->front > 0.0f) dc_lean(b + q->main, s.aspect, &v);
        for (int i = 0; i < n; i++) if (q->set & 1u << i && b[i].giant) for (int k = 0; k < DC_POINTS; k++) {
            if (b[i].p[k][1] < b[i].feet[1] + b[i].hi[1] - 0.28f * (b[i].hi[1] - b[i].lo[1])) continue;
            dc_extent(&v, s.aspect, (const f32 (*)[3])b[i].p[k], 1, box);
            if (row & (box[0] < 0.0f ? 1 : 2) && box[2] > 0.33f && box[2] < 1.0f && fabsf(box[0]) > 0.20f && fabsf(box[0]) < 0.93f) { behind = 1; break; }
        }
    }
    if (!behind) return 0.0f;
    dc_side(q, dcs.mirror, dcs.turn, dcs.lift, &bear, &elev);
    const f32 cuts = dc_solve(&s, bear, elev, &v), wide = fmaxf(v.fov + 6.0f, 64.0f);
    for (int k = 0; k < 2; k++) {
        s.up = fminf(s.fill, lower[k]); s.down = fminf(2.0f * s.fill - s.up, 0.90f);
        if (dc_solve(&s, bear, elev, &v) <= cuts + 0.02f && v.fov <= wide) return lower[k];
    }
    return 0.0f;
}
/* XD's own glide round one of the usual size, with giants out: where something of the arena would come before the lens (a board of the court in 101 covered the picture for
 * two seconds) it runs out, and the view rests there until the next shot. Not where it follows one that moves. */
static int dc_rest(const DcView* to, const DcView* shown, const f32* home, int cut, u32 dt, f32 aspect, f32 reach, DcView* v)
{
    static struct { int on; f32 most, way[7], home[3]; } rest;
    const f32 was = dc_reach;
    if (cut) memcpy(rest.home, home, sizeof rest.home);
    else if (fabsf(home[0] - rest.home[0]) + fabsf(home[2] - rest.home[2]) > 4.0f) { rest.on = 0; return 0; }
    if (cut || !rest.on) {
        dc_reach = fminf(60.0f, reach);
        const f32 share = dc_things(to, aspect);
        dc_reach = was;
        if (cut) { rest.on = 0; rest.most = fmaxf(0.08f, share + 0.04f); }
        if (cut || !dt || share <= rest.most) return 0;
        rest.on = 1;
        for (int k = 0; k < 3; k++) { rest.way[k] = (to->eye[k] - shown->eye[k]) / dt; rest.way[3 + k] = (to->at[k] - shown->at[k]) / dt; }
        rest.way[6] = (to->fov - shown->fov) / dt;
    }
    const f32 slower = expf(-(f32)dt / 6.0f), go = dt * 0.5f * (1.0f + slower);
    *v = *shown;
    for (int k = 0; k < 3; k++) { v->eye[k] += go * rest.way[k]; v->at[k] += go * rest.way[3 + k]; }
    v->fov += go * rest.way[6];
    for (int k = 0; k < 7; k++) rest.way[k] *= slower;
    return 1;
}
/* at a cut: the side to take the shot from; where the arena is too small for all of them, of the giant it shows best */
static void dc_begin(const DcBody* b, int n, const DcView* own, f32 aspect, DcPlan* q, f32 (*cloud)[3])
{
    dcs.mirror = 0; dcs.turn = dcs.lift = 0;
    dc_choose(b, n, q);
    f32 best = dc_bare;
    int giants = 0, many = 0, only = 0;
    for (int i = 0; i < n; i++) if (q->set & 1u << i) { many++; giants += b[i].giant != 0; }
    if (giants && many > 1 && best > 0.9f) {
        const u32 set = q->set;
        const int m = dcs.mirror; const f32 t = dcs.turn, l = dcs.lift;
        int mirror = m; f32 turn = t, lift = l;
        for (int i = 0; i < n; i++) {
            if (!(set & 1u << i) || !b[i].giant) continue;
            dcs.only = b[i].place + 1; dcs.mirror = 0; dcs.turn = dcs.lift = 0;
            if (!dc_plan(b, n, own, aspect, q, cloud)) continue;
            dc_choose(b, n, q);
            const f32 c = dc_bare + 0.35f;
            if (c < best) { best = c; only = dcs.only; mirror = dcs.mirror; turn = dcs.turn; lift = dcs.lift; }
        }
        dcs.only = only; dcs.mirror = mirror; dcs.turn = turn; dcs.lift = lift;
        dc_plan(b, n, own, aspect, q, cloud);
    }
    if ((dcs.under = dc_under(b, n, q)) > 0.0f) {
        dc_plan(b, n, own, aspect, q, cloud);
        /* (with that room over them the eye may stand elsewhere, over the court in 97 58 units up instead of 4, and there beside Lunala: the side was chosen for the other place) */
        DcView v;
        int near = 0;
        if (dc_thirds()) dc_take(b, n, q, dcs.mirror, dcs.turn, dcs.lift, &v);
        for (int i = 0; dc_thirds() && i < n; i++) near |= i != q->main && !b[i].giant && b[i].seen && dc_inside(b + i, v.eye, 5.0f);
        if (dc_thirds() && (near || dc_third(b, n, q, &v, aspect) > 0.05f)) { dcs.mirror = 0; dcs.turn = dcs.lift = 0; dc_choose(b, n, q); }
    }
    dcs.set = q->set;
}
/* ---- after a Max Move: the one it was aimed at ---- */
/* When the move's own shots are over XD's script goes on with the target's bar and the words about it, while the battle's camera is
 * at whatever shot comes next, mostly round the giant that moved. Until the move is over (g8d_move_ends) the target is shown, from
 * the front and a little from the side, whole under the HP boxes and over the text; the shot of its faint or a script of Sword's
 * goes first. (The other moves' results: host/result_shot.inc; a shot of the same target asked for there goes on underneath.)
 * COLO_RESULT_CAMERA=0: as before. */
static int dxh_move_shots(G8DMon* m);
static struct { gptr out; G8DMon* by; int state; u32 shot, at; DcView v; } dc_res;      /* state: 1 the move plays, 2 shown, 3 the move is over: until the next shot */
static void dc_result(gptr target, G8DMon* by)
{
    if (!target && dc_res.state == 2) {      /* (little damage: the bar has fallen in a few ticks, and the shot before it came back for a moment) */
        dc_res.state = 3; dc_res.shot = dcs.shot; dc_res.at = colo_retrace_count();
        return;
    }
    dc_res.out = target; dc_res.by = by;
    dc_res.state = target && by && target != by->out && dxh_env("COLO_RESULT_CAMERA", 1.0f) >= 0.5f;
}
static int dc_result_view(const DcBody* b, int n, f32 aspect, int scripted, DcView* v)
{
    if (!dc_res.state) return 0;
    if (scripted) { if (dc_res.state >= 2) dc_res.state = 0; return 0; }
    if (dc_res.state == 1 && dxh_move_shots(dc_res.by)) return 0;
    const u32 now = colo_retrace_count();
    const gptr seq = fightOutPokemon_GetSequencePtr(dc_res.out);
    int who = -1;
    for (int i = 0; i < n; i++) if (b[i].seq == seq && b[i].seen) who = i;
    if (who < 0) { dc_res.state = 0; return 0; }
    if (dc_res.state == 3) {
        extern int colo_battle_msg_up(void);
        if (colo_battle_msg_up()) dc_res.at = now;   /* (the move's own effect says its words only now, "can no longer escape!": not away from it in the middle of them) */
        if (now - dc_res.at > 45 || dcs.shot != dc_res.shot) { dc_res.state = 0; return 0; }
        *v = dc_res.v;
        return 1;
    }
    if (dc_res.state == 2) {
        const int asked = dcs.shot != dc_res.shot && (dcs.kind == DC_MOVE || dcs.kind == DC_TRACK || dcs.kind == DC_TRACK_OWN || dcs.kind == DC_TRACK_FIELD);
        if (now - dc_res.at > 900 || (asked && (dcs.subject != b[who].model || !alive(dc_res.out)))) { dc_res.state = 0; return 0; }
        *v = dc_res.v;
        return 1;
    }
    const int giant = b[who].giant != 0;
    const f32 stood = dc_stood, broad = dc_broad, face = dc_ahead(b + who);
    const f32 tall = fmaxf(b[who].hi[1] - b[who].lo[1], 0.75f * fmaxf(b[who].hi[0] - b[who].lo[0], b[who].hi[2] - b[who].lo[2]));
    const int small = !giant && !dmh_off("COLO_DYNAMAX_TINY");
    DcShot s = { (const f32 (*)[3])b[who].p, DC_POINTS, 0.60f, g6_is_doubles() ? 0.28f : 0.48f, 0.66f, giant ? 50.0f : 38.0f, giant ? 72.0f : 58.0f, aspect, 1e9f, small ? gmm_bound(0.7f * b[who].hi[1], 1.5f, 4.0f) : 4.0f, fmaxf(32.0f, 0.62f * b[who].hi[1]), small ? gmm_bound(2.5f * tall, 6.0f, 12.0f) : 12.0f };
    for (int i = 0; i < n; i++) s.floor = fminf(s.floor, b[i].feet[1]);
    f32 best = 1e9f, angle = 0;
    dc_stood = -1.0f; dc_broad = 0.8f;
    dc_men_back(); dc_men_look(1);
    const f32 elev = b[who].perch > 0.0f ? dc_from_above(b + who, face, &s) : (giant ? -6.0f : 9.0f) * dc_rad;
    if (giant) dc_least_cover(b + who, &s, elev);
    for (int k = 0; k < 24; k++) {
        const f32 off = (k + 1) / 2 * 15.0f * dc_rad, to = face + (k & 1 ? -off : off);
        DcView q;
        f32 c = dc_solve(&s, to, elev, &q) + 0.30f * fabsf(off - 35.0f * dc_rad) / 1.57f;
        if (c >= best) continue;
        dc_lean(b + who, aspect, &q);
        c += dc_men_cost(b, n, &q, aspect, 0.3f * DC_LOST);
        c += 1.5f * dc_hidden(b, n, who, q.eye, 0) + dc_trainer(&q, aspect) + dc_piece(b, n, 1u << who, &q, aspect) + 0.6f * dc_faceless(b + who, to, 1) + dc_small(b + who, &q);
        for (int i = 0; i < n; i++) if (b[i].seen && dc_within(b + i, q.eye, i == who ? 2.0f : 8.0f)) c += 1.0f;
        if (c < best) { best = c; angle = k & 1 ? -off : off; dc_res.v = q; }
    }
    dc_stood = stood; dc_broad = broad; dc_least = 0.0f; dc_lost = 0;
    dc_res.state = 2; dc_res.shot = dcs.shot; dc_res.at = now;
    G8D_LOG("gen8: after the Max Move %08x is shown from %.0f degrees off its front (%.2f)\n", dc_res.out, (double)(angle / dc_rad), (double)best);
    *v = dc_res.v;
    return 1;
}
/* the view a script of Sword's leaves when it lets the camera go with the eye still there but the battle's narrow lens back (the
 * entrance): held with its lens until the battle's next shot begins */
static struct { int on; u32 shot, at; DcView v; } dc_left;
/* A trainer's shot (the throw, the ball that opens) is the game's own, made for Pokemon that end far below its lens: an ear of a giant beside the
 * empty place hung from the top of the picture over the ball. A giant that reaches, nearer than the trainer is, into the middle of the picture
 * as such a shot begins is out of it until the next one, as who hides it is in a move's (move_doubles.inc mvd_veiled); the shot stays as it is.
 * And so is one whose middle is not in the picture: Scream Tail's hair hung into the throw from above, with nobody to it. One behind the trainer stays.
 * In a text's view of one giant the same with a tip of anybody else (Cyclizar's tail, a grey cone under the words; Garbodor's hand; Steelix's head in the
 * corner): in a third of the views with a second giant some piece of him is in the picture. COLO_MOVES_FX_VEILS=0: all stay */
static struct { gptr seq[12]; u32 shot; } dc_aside;
static void dc_aside_back(void)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    for (int k = 0; k < 12; k++) {
        if (!dc_aside.seq[k]) continue;
        if (rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)) == dc_aside.seq[k]) Sequence_SetVisibility(dc_aside.seq[k], 1);
        dc_aside.seq[k] = 0;
    }
}
/* the trainers who stand wrong in the view that begins (dc_men_wrong; of these rows) are out of it until the next one; dc_men_back: that one begins */
static void dc_men_aside(const DcBody* b, int n, const DcView* v, f32 aspect, u32 rows)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    f32 man[4];
    if (!rows || dc_men_wrong(b, n, v, aspect, DC_MEN_BEGIN, man) <= DC_ASTRAY) return;
    for (int k = 0; k < 4; k++) {
        if (man[k] <= DC_ASTRAY || !(rows >> k & 1u)) continue;
        dc_aside.seq[3 * k] = rd32(0x80478170u + 16 * k); dc_man[k].out = 1;
        Sequence_SetVisibility(dc_aside.seq[3 * k], 0);
        G8D_LOG("gen8: the trainer of row %d is out of view %u (kind %d) at retrace %u: it would stand wrong (%.2f)\n", k, dcs.shot, dcs.kind, colo_retrace_count(), (double)man[k]);
    }
}
static void dc_men_back(void)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    for (int k = 0; k < 12; k += 3) {
        if (dc_aside.seq[k] && rd32(0x80478170u + 16 * (k / 3)) == dc_aside.seq[k]) Sequence_SetVisibility(dc_aside.seq[k], 1);
        dc_aside.seq[k] = 0;
    }
}
/* The game looks who is to be seen, to put them back after a scene (patches/series-xd/965: battleGrid.cpp): so are those whom only the view leaves out. If it goes on after that,
 * they are out of it again before the next picture (dc_men_look). So are the partners and the trainers whom a move's last picture still keeps out of it (dc_near_keeps): taken for
 * gone, they would stay away for good (COLO_ZFX_BACK=0: they are not) */
void colo_battle_men_back(void)
{
    if (!dmh_off("COLO_ZFX_BACK")) dc_near_back();
    dc_men_back();
}
/* some of it stands, or hangs, in the middle half of the picture (or right over it: it sways), nearer to the eye than `far` */
static int dc_in_the_way(const DcBody* b, const DcView* v, f32 far, f32 aspect)
{
    f32 r[3], u[3], f[3], m[3];
    const f32 t = tanf(0.5f * dc_rad * v->fov);
    dc_axes(v->eye, v->at, r, u, f);
    dc_middle(b, m);
    for (int i = 0; i < DC_POINTS; i++) for (int j = 0; j <= 8; j++) {        /* (from each of its ends to its middle) */
        f32 x = 0, y = 0, z = 0;
        for (int k = 0; k < 3; k++) { const f32 q = b->p[i][k] + 0.125f * j * (m[k] - b->p[i][k]) - v->eye[k]; x += q * r[k]; y += q * u[k]; z += q * f[k]; }
        if (z > 1.0f && z < far && fabsf(x) < 0.5f * z * t * aspect && fabsf(y) < 1.15f * z * t) return 1;
    }
    return 0;
}
static int dc_middle_out(const DcBody* b, const DcView* v, f32 aspect)
{
    f32 m[3], box[4];
    dc_middle(b, m);
    dc_extent(v, aspect, (const f32 (*)[3])&m, 1, box);
    return fabsf(box[0]) > 1.0f || fabsf(box[2]) > 1.0f;
}
static void dc_put_aside(const DcBody* b, const char* what)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    Sequence_SetVisibility(b->seq, 0);
    dc_aside.seq[b->place] = b->seq;
    G8D_LOG("gen8: %s (%08x) is out of %s at retrace %u\n", b->giant ? "a giant" : "one of its own size", b->model, what, colo_retrace_count());
}
static void dc_tips(const DcBody* b, int n, u32 set, const DcView* v, f32 aspect)
{
    f32 box[4];
    for (int i = 0; i < n; i++) {
        if (set & 1u << i || !b[i].seen || !dc_middle_out(b + i, v, aspect)) continue;
        const f32 in = dc_extent(v, aspect, (const f32 (*)[3])b[i].p, DC_POINTS, box);
        const f32 far = b[i].giant ? 0.5f : 0.33f;                /* (no further in than a quarter of the picture, one of the usual size than a third) */
        if (box[0] > 1.05f || box[1] < -1.05f || box[2] > 1.05f || box[3] < -1.05f) continue;
        if (box[0] > far || box[1] < -far ? !b[i].giant || in < 0.40f : in > 0.0f && in < 0.12f) dc_put_aside(b + i, "a text's view, but for its tip,");
    }
}
static void dc_set_aside(const DcBody* b, int n, const DcView* v, f32 aspect)
{
    f32 far = 0;
    for (int k = 0; k < 3; k++) far += (v->at[k] - v->eye[k]) * (v->at[k] - v->eye[k]);
    far = sqrtf(far);
    if (dcs.subject) {
        f32 r[3], u[3], f[3];
        dc_axes(v->eye, v->at, r, u, f);
        far = 0;
        for (int k = 0; k < 3; k++) far += (rdf32(dcs.subject + 0x18 + 4 * k) - v->eye[k]) * f[k];
    }
    for (int i = 0; i < n; i++) {
        if (b[i].giant && b[i].seen && (dc_middle_out(b + i, v, aspect) || dc_in_the_way(b + i, v, far, aspect))) dc_put_aside(b + i, "a trainer's shot");
    }
}
/* ---- after a move on several, two against two: the one who was struck first ---- */
/* The script's last picture is near him. As it let go the battle's own shot of the same one began, and a quarter of a second later the next one's turn came with
 * his: two cuts for one. The near picture stays until the battle's next shot after that one, whomever it is of: the next one's, his faint, what a text is about.
 * Nothing waits for it. Not where somebody who comes back with the move's end would stand before him, nor where an effect of the game's own plays on him: that one is
 * made for the battle's distance (the smoke in which a Substitute goes was all there was to see). COLO_MOVES_FX_FIRST=0: there is no near picture */
/* After an attack on one alone, in any battle, it is the script's last view of him, only while the text stands that was up already (a new one brings the battle's own view with it), and
 * only if he is whole in it and no smaller than there. A script puts everybody back in its last ticks: not if one would come into it, go out of it or jump in it by that (Megahorn has
 * pushed him back). COLO_MOVES_FX_STAYS=0: as before */
static gptr mvc_near_on(void), mvc_last_on(void);      /* (host/move_fell.inc) */
static int mvc_last_odd(int w, f32* by, gptr* model);
static struct { gptr model; u32 shot, at; int his; DcView v; gptr effect; u32 since; int hid;       /* effect: on whom the last one began, and when */
                int one, n, goes; u32 said, bar; f32 k;       /* one: after a move on one; when the last text began, another one's bar opened; his size as a giant */
                gptr user; struct { u16 out; u8 odd; f32 by[2][3]; } was[4]; } dc_near;      /* in each of the script's last four ticks (n: they begin with the next) who was out of sight,
                                         * and which of the two (0 the user) it held otherwise than he stands, how far from his place (host/move_fell.inc) */
/* its trainers stay out of sight as long (gen8_dmxfx.inc, dxh_others): the picture stays, and one stood in it from one tick to the next. After an attack on one the partners, too; not if
 * the view will not stay, because the script holds one of its two otherwise than he stands */
static int dc_near_jumps(const DcBody* b, f32 aspect);
static int dc_near_keeps(void)
{
    if (!dc_near.model) return 0;
    if (dc_near.one) {
        DcBody b[DC_BODIES];
        const int n = dc_bodies(b);
        for (int i = 0; i < n; i++) if ((b[i].model == dc_near.model || b[i].model == dc_near.user) && dc_near_jumps(b + i, dcs.aspect)) return 0;
    }
    dc_near.hid = 1;
    return 1 + dc_near.one;
}
static void dc_near_back(void)
{
    if (!dc_near.hid) return;
    dc_near.hid = 0;
    for (int k = 0; k < 12; k++) if (dxh_hidden[k]) {
        if (rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)) == dxh_hidden[k]) Sequence_SetVisibility(dxh_hidden[k], 1);
        dxh_hidden[k] = 0;
    }
}
void colo_near_effect(gptr owner)      /* (host/battlespeed.c: a sequence begins) */
{
    const gptr model = dxh_model_of_seq(owner);
    if (!model) return;
    dc_near.effect = model; dc_near.since = g8d_now();
}
void colo_near_text(void) { dc_near.said = g8d_now(); }      /* (host/battlespeed.c: a text of the battle begins) */
void colo_near_bar(gptr out)                                 /* (the same: a bar opens, its HP are about to change) */
{
    if (dc_near.model && out && dxh_model_of_seq(fightOutPokemon_GetSequencePtr(out)) != dc_near.model) dc_near.bar = g8d_now();
}
static void dc_near_script(const DcView* own)
{
    const gptr first = mvc_near_on(), model = first ? first : mvc_last_on();
    if (model) {
        if (g8d_now() - dc_near.at > 2) dc_near.n = 0;
        dc_near.v = *own; dc_near.shot = dcs.shot; dc_near.at = g8d_now(); dc_near.his = dc_near.goes = 0; dc_near.one = !first; dc_near.k = colo_dynamax_model_scale(model);
        for (int w = dc_near.n++; ; w++) {
            gptr his;
            dc_near.was[w & 3].out = 0;
            for (int k = 0; k < 12; k++) { const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3)); if (seq && !rd8(seq + 6)) dc_near.was[w & 3].out |= 1u << k; }
            dc_near.was[w & 3].odd = (u8)(mvc_last_odd(0, dc_near.was[w & 3].by[0], &dc_near.user) | mvc_last_odd(1, dc_near.was[w & 3].by[1], &his) << 1);
            if (dc_near.n > 1 || w > 2) break;       /* (the first one: all four) */
        }
    }
    if (model || g8d_now() - dc_near.at > 2) dc_near.model = model;      /* (the move is over a step before the script lets go) */
}
/* the share of the picture that the box round him takes; in: how much of him is in it; near: how large a centimetre is there (from the front one is narrower than from the side, no smaller) */
static f32 dc_near_large(const DcBody* b, const DcView* v, f32 aspect, f32* in, f32* near)
{
    f32 box[4], r[3], u[3], f[3], m[3], deep = 0;
    *in = dc_extent(v, aspect, (const f32 (*)[3])b->p, DC_POINTS, box);
    dc_axes(v->eye, v->at, r, u, f); dc_middle(b, m);
    for (int k = 0; k < 3; k++) deep += (m[k] - v->eye[k]) * f[k];
    *near = deep > 1.0f ? 1.0f / (deep * tanf(0.5f * dc_rad * v->fov)) : 0.0f;
    return 0.25f * fmaxf(0, fminf(box[1], 1) - fmaxf(box[0], -1)) * fmaxf(0, fminf(box[3], 1) - fmaxf(box[2], -1));
}
/* how much of his height is under the lower edge (his feet are few of his points) */
static f32 dc_near_low(const DcBody* b, const DcView* v, f32 aspect)
{
    f32 box[4];
    dc_extent(v, aspect, (const f32 (*)[3])b->p, DC_POINTS, box);
    return box[3] > box[2] ? (-1.0f - box[2]) / (box[3] - box[2]) : 0.0f;
}
/* does one jump in the script's last view as the script lets go of him: out of sight, or held otherwise, three ticks before */
static int dc_near_jumps(const DcBody* b, f32 aspect)
{
    const int w = b->model == dc_near.model ? 1 : b->model == dc_near.user ? 0 : -1, last = dc_near.n & 3, out = dc_near.was[last].out >> b->place & 1;
    if (!out && (w < 0 || !(dc_near.was[last].odd >> w & 1))) return 0;
    f32 in, near;
    DcBody was = *b;
    for (int i = 0; w >= 0 && i < DC_POINTS; i++) for (int k = 0; k < 3; k++) was.p[i][k] += dc_near.was[last].by[w][k];
    return w == 1 || dc_near_large(b, &dc_near.v, aspect, &in, &near) > 0.004f || (!out && dc_near_large(&was, &dc_near.v, aspect, &in, &near) > 0.004f);
}
static int dc_near_view(const DcBody* b, int n, const DcView* own, f32 aspect)
{
    const u32 since = g8d_now() - dc_near.at;
    const char* why = 0;
    if (dc_near.goes) { dc_near.goes = 0; dc_near.model = 0; return 0; }
    if (dcs.shot != dc_near.shot) {      /* (one shot of him waited for the script's end) */
        if (dcs.shot == dc_near.shot + 1 && dcs.subject == dc_near.model && since <= 2 && !dc_near.his) { dc_near.his = 1; dc_near.shot = dcs.shot; }
        else why = "the battle's next shot";
    }
    if (dc_near.effect == dc_near.model && g8d_now() - dc_near.since < 45u + since) why = "an effect on him";
    int who = -1;
    for (int i = 0; i < n; i++) if (b[i].model == dc_near.model && b[i].seen) who = i;
    if (who < 0) why = "he is gone";
    else if (!why) {
        f32 r[3], u[3], f[3], m[3], far = 0;
        dc_axes(dc_near.v.eye, dc_near.v.at, r, u, f);
        dc_middle(b + who, m);
        for (int k = 0; k < 3; k++) far += (m[k] - dc_near.v.eye[k]) * f[k];
        for (int i = 0; i < n; i++) if (i != who && b[i].seen && dc_in_the_way(b + i, &dc_near.v, far, aspect)) why = "somebody before him";
    }
    if (!why && dc_near.one) {
        f32 in, there, near, far_;
        dc_near_large(b + who, own, aspect, &there, &far_);
        dc_near_large(b + who, &dc_near.v, aspect, &in, &near);
        if ((s32)(dc_near.said - dc_near.at) > 0) why = "a new text";
        else if ((s32)(dc_near.bar - dc_near.at) > 0) why = "another one's bar";
        else if ((s32)(dc_near.since - dc_near.at) > 0) why = "a new effect";
        else if (fabsf(b[who].k - dc_near.k) > 0.02f * dc_near.k) why = "his size changes";
        else if (since <= 3 && (in < 0.9f || (dc_near_low(b + who, &dc_near.v, aspect) > 0.04f && dc_near_low(b + who, own, aspect) < 0.04f))) why = "he is not whole in it";
        else if (since <= 3 && there > 0.5f && near < 0.8f * far_) why = "he is smaller in it";
        else for (int i = 0; i < n; i++) if (b[i].seen && dc_near_jumps(b + i, aspect)) why = i == who ? "he is put back" : "another one is put back";
    }
    if (!why) return 1;
    if (getenv("COLO_MOVES_FX_LOG")) colo_log("moves %s of %08x stayed %u ticks past the script: %s\n", dc_near.one ? "last: the view" : "doubles: the near picture", dc_near.model, since, why);
    if (dc_near.one && dc_near.hid && who >= 0) { dc_near_back(); dc_near.goes = 1; return 1; }      /* (who comes back is drawn from the next picture on: the next view begins with it) */
    dc_near.model = 0;
    dc_near_back();
    return 0;
}
/* After each frame of the game's camera (patches/series-xd/918: camera.cpp _cameraSendout), before it is used: the shot that is
 * shown. The game's own camera goes on underneath untouched. Returns the lens, 0: nothing changed. */
static int dc_result_view(const DcBody* b, int n, f32 aspect, int scripted, DcView* v);
f32 colo_giant_camera(gptr eye, gptr at, f32 fov, f32 aspect, int scripted)
{
    if (aspect > 0.5f) dcs.aspect = aspect;
    if (dc_aside.shot != dcs.shot || scripted || !g8_giants) dc_aside_back();
    if (scripted ? g8d_now() - dc_near.at > 2 : !dc_near.model) dc_near_back();
    if (!g8_giants && dc_logging() <= 0 && !dc_left.on && !dc_near.model && !(scripted && (mvc_near_on() || mvc_last_on()))) return 0.0f;
    if (!colo_giant_bodies() || !(fov > 1.0f && fov < 170.0f)) return 0.0f;
    DcBody b[DC_BODIES];
    int n = g8_giants || dc_logging() > 0 || (dc_near.model && !scripted) ? dc_bodies(b) : 0;      /* (only a view being held: the field may be gone) */
    int giants = 0;
    for (int i = 0; i < n; i++) { giants += b[i].giant && b[i].seen; dc_on_top(b + i); }
    DcView own;
    for (int k = 0; k < 3; k++) { own.eye[k] = rdf32(eye + 4 * k); own.at[k] = rdf32(at + 4 * k); }
    own.fov = fov;
    if (scripted) dc_near_script(&own);
    else if (dc_near.model && dc_near_view(b, n, &own, aspect)) {
        dcs.live = 0; dcs.set = 0; dc_left.on = 0;
        for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, dc_near.v.eye[k]); wrf32(at + 4 * k, dc_near.v.at[k]); }
        dc_log(b, n, "near", &own, &dc_near.v, aspect);
        return dc_near.v.fov;
    }
    if (dc_aside.shot != dcs.shot && !scripted) {
        dc_aside.shot = dcs.shot;
        if (giants && dc_on() && dcs.kind == DC_TRAINER && !dmh_off("COLO_MOVES_FX_VEILS")) dc_set_aside(b, n, &own, aspect);
    }
    if (n && dc_on()) {
        DcView v;
        if (dc_result_view(b, n, aspect, scripted, &v)) {
            dc_men_look(0);
            dc_men_aside(b, n, &v, aspect, 15u);     /* (each time: it goes on over the battle's next shot) */
            dcs.live = 0; dcs.set = 0; dc_left.on = 0;
            for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, v.eye[k]); wrf32(at + 4 * k, v.at[k]); }
            dc_log(b, n, "result", &own, &v, aspect);
            return v.fov;
        }
    }
    if (scripted && g8_giants && dc_on()) {
        dc_left.on = 1; dc_left.shot = dcs.shot; dc_left.at = colo_retrace_count(); dc_left.v = own;
    } else if (dc_left.on) {
        const f32 far = fabsf(own.eye[0] - dc_left.v.eye[0]) + fabsf(own.eye[1] - dc_left.v.eye[1]) + fabsf(own.eye[2] - dc_left.v.eye[2]);
        if (!scripted && dcs.shot == dc_left.shot && far < 1.0f && fabsf(own.fov - dc_left.v.fov) > 0.5f && colo_retrace_count() - dc_left.at < 90) {
            dcs.live = 0; dcs.set = 0;
            for (int k = 0; k < 3; k++) wrf32(at + 4 * k, dc_left.v.at[k]);
            if (n) dc_log(b, n, "held", &own, &dc_left.v, aspect);
            return dc_left.v.fov;
        }
        dc_left.on = 0;
    }
    if (!n || scripted || !giants || !dc_on()) {
        dcs.live = 0; dcs.set = 0;
        if (n) dc_log(b, n, scripted ? "script" : giants ? "old" : "plain", &own, &own, aspect);
        return 0.0f;
    }
    static f32 cloud[DC_CLOUD][3];
    DcPlan q;
    DcView v;
    const u32 now = colo_retrace_count();
    f32 jump = 0, turned = 0, la = 0, lb = 0;
    for (int k = 0; k < 3; k++) {
        const f32 a = own.at[k] - own.eye[k], o = dcs.look[k] - dcs.eye[k];
        jump = fmaxf(jump, fabsf(own.eye[k] - dcs.eye[k])); turned += a * o; la += a * a; lb += o * o;
    }
    const u32 dt = now - dcs.at;
    int cut = !dcs.live || dcs.seen_shot != dcs.shot || dt > 20 || jump > 12.0f + 3.0f * dt || turned < 0.95f * sqrtf(la * lb);
    /* (XD sets a text's shot in two goes within one step, its place first and its lens after it: the view built for the lens of the shot before slid to its own for half a second) */
    if (cut) dcs.begun = now;
    else if (dcs.kind == DC_MOVE && now == dcs.begun && (jump > 0.05f || fabsf(fov - dcs.lens) > 0.05f || turned < 0.9999f * sqrtf(la * lb))) {
        cut = 1; dc_aside_back();        /* (with the one the first go took out of it) */
        n = dc_bodies(b);
        for (int i = 0; i < n; i++) dc_on_top(b + i);
    }
    dcs.lens = fov;
    const DcView game = own;
    const int rested = !cut && dcs.kind == DC_TRACK_FIELD && dcs.rests;
    if (rested) own = dcs.rest;
    dcs.had = dcs.live && dcs.seen_shot == dcs.shot ? dcs.set : 0;
    dcs.set = 0;
    if (cut) { dcs.only = 0; dcs.under = 0.0f; }
    if (!dc_plan(b, n, &own, aspect, &q, cloud)) {
        dcs.live = 0;
        if (dcs.gone == dcs.shot + 1 && !dcs.mine) {     /* (its place, as it was shown last) */
            for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, dcs.v.eye[k]); wrf32(at + 4 * k, dcs.v.at[k]); }
            dc_log(b, n, "left", &own, &dcs.v, aspect);
            return dcs.v.fov;
        }
        dc_log(b, n, "asis", &own, &own, aspect);
        return 0.0f;
    }
    dcs.set = q.set;
    if (q.main >= 0) memcpy(dcs.home, b[q.main].feet, sizeof dcs.home);
    memcpy(dcs.eye, game.eye, sizeof dcs.eye); memcpy(dcs.look, game.at, sizeof dcs.look);
    const int next = dcs.seen_shot != dcs.shot;                    /* (another view: not the same one once more after a pause) */
    dcs.at = now; dcs.seen_shot = dcs.shot; dcs.live = 1;
    if (q.turn_only) dc_reach = fminf(60.0f, 0.8f * q.dist);       /* (not what stands behind it) */
    if (cut) {
        dc_men_back(); dc_men_look(1);
        dc_last.on = next && dcs.kind == DC_FIELD && dcs.wide && now - dcs.wide < 30 && dc_steady();
        if (dc_last.on) {
            f32 far = 0;
            for (int k = 0; k < 3; k++) { dc_last.way[k] = dcs.v.eye[k] - dcs.v.at[k]; far += dc_last.way[k] * dc_last.way[k]; }
            for (int k = 0; k < 3; k++) dc_last.way[k] /= sqrtf(far);
        }
        dc_begin(b, n, &own, aspect, &q, cloud);
        dc_last.on = 0;
        dc_take(b, n, &q, dcs.mirror, dcs.turn, dcs.lift, &v);
        dc_men_aside(b, n, &v, aspect, 15u);
    } else dc_men_aside(b, n, &dcs.v, aspect, dc_men_look(0));       /* (one who was out of sight as it began, a giant's in its entrance) */
    if (q.turn_only) dc_reach = 0.0f;                              /* (its glide: dc_rest) */
    dc_stood = cut || dcs.kind != DC_FIELD ? -1.0f : dcs.v.eye[1] - q.s.floor;
    dc_follow(b, n, &q, cut, &v);
    if (dcs.rests && !rested) dcs.rest = own;
    dc_stood = -1.0f; dc_reach = 60.0f;
    if (cut && dcs.kind == DC_MOVE && q.main >= 0 && b[q.main].giant && !dmh_off("COLO_MOVES_FX_VEILS")) dc_tips(b, n, q.set, &v, aspect);
    const int as_it_is = q.turn_only && !rested && !dcs.mirror && dcs.turn == 0.0f && dcs.lift == 0.0f && fabsf(dc_wrap(dcs.bear - dcs.want)) < 0.001f;
    if (q.turn_only && dc_edges() && dc_rest(as_it_is ? &own : &v, &dcs.v, b[q.main].feet, cut, dt, aspect, 0.8f * q.dist, &v)) {
        dcs.v = v; dcs.mine = 0;
        for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, v.eye[k]); wrf32(at + 4 * k, v.at[k]); }
        dc_log(b, n, "rest", &own, &v, aspect);
        return v.fov;
    }
    if (as_it_is) {
        f32 off = 0;                     /* (its own shot as it is, once it is back at it) */
        for (int k = 0; k < 3; k++) off = fmaxf(off, fabsf(own.eye[k] - dcs.v.eye[k]));
        if (cut || dcs.mine || off < 0.5f) { dcs.v = own; dcs.mine = 1; dc_log(b, n, "own", &own, &own, aspect); return 0.0f; }
        v = own;
    }
    dcs.mine = 0;
    if (!cut) {
        const DcView to = v;
        for (f32 soft = dcs.kind == DC_FIELD ? 26.0f : 9.0f; ; soft = 9.0f) {      /* (the view of the whole field: slowly, as long as there is room on its way) */
            const f32 a = 1.0f - expf(-(f32)dt / soft);
            for (int k = 0; k < 3; k++) { v.eye[k] = dcs.v.eye[k] + a * (to.eye[k] - dcs.v.eye[k]); v.at[k] = dcs.v.at[k] + a * (to.at[k] - dcs.v.at[k]); }
            v.fov = dcs.v.fov + a * (to.fov - dcs.v.fov);
            if (soft < 10.0f || dc_room(v.eye, q.s.floor)) break;
        }
    }
    dcs.v = v;
    if (dcs.kind == DC_FIELD) dcs.wide = now;
    for (int k = 0; k < 3; k++) { wrf32(eye + 4 * k, v.eye[k]); wrf32(at + 4 * k, v.at[k]); }
    dc_log(b, n, "giant", &own, &v, aspect);
    return v.fov;
}

/* ---- Sword's shots of one giant: its entrance, its return and faint, a Max Move's user and target (gen8_dmxfx.inc) ---- */
static f32 dc_aspect(void) { return dcs.aspect > 0.5f ? dcs.aspect : 4.0f / 3.0f; }
/* the eye's room, or 0 when it stands outside the arena's clear space or in the body */
static int dc_free(const DcBody* b, const f32* eye, f32 floor) { return dc_room(eye, floor) && !dc_inside(b, eye, 6.0f); }
/* a shot turned to where a body is (its points, its middle), by as little as shows it, a small one not at the picture's edge */
static void dc_turn_to(const f32 (*p)[3], const f32* mid, f32 aspect, f32 fill, DcView* v)
{
    f32 ahead = 0, away = 0, straight = 0, box[4];
    for (int i = 0; i < 3; i++) { ahead += (mid[i] - v->eye[i]) * (v->at[i] - v->eye[i]); away += (v->at[i] - v->eye[i]) * (v->at[i] - v->eye[i]); }
    for (int i = 0; i < 3; i++) straight += (mid[i] - v->eye[i]) * (mid[i] - v->eye[i]);
    if (ahead < 0.5f * sqrtf(straight * away)) memcpy(v->at, mid, sizeof v->at);
    for (int k = 0; k < 3; k++) {
        f32 t[2], one[4];
        dc_extent(v, aspect, p, DC_POINTS, box);
        dc_extent(v, aspect, (const f32 (*)[3])mid, 1, one);
        for (int a = 0; a < 2; a++) {
            const f32 lo = gmm_bound(box[2 * a], -4, 4), hi = gmm_bound(box[2 * a + 1], -4, 4);
            const f32 c = hi - lo > 2.8f ? one[2 * a] : 0.5f * (lo + hi);     /* (far too near for all of it: its middle) */
            const f32 off = gmm_bound(fill - 0.5f * (hi - lo), 0.0f, 0.24f);
            t[a] = c - gmm_bound(c, -off, off);
        }
        if (fabsf(t[0]) + fabsf(t[1]) < 0.01f) break;
        f32 r[3], u[3], f[3], l = 0;
        dc_axes(v->eye, v->at, r, u, f);
        const f32 ty = tanf(0.5f * dc_rad * v->fov);
        for (int i = 0; i < 3; i++) l += (mid[i] - v->eye[i]) * (mid[i] - v->eye[i]);
        l = fmaxf(sqrtf(l), 1.0f);               /* (the aim stays as far as its middle) */
        for (int i = 0; i < 3; i++) u[i] = f[i] + ty * (t[0] * aspect * r[i] + t[1] * u[i]);
        const f32 n = l / sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        for (int i = 0; i < 3; i++) v->at[i] = v->eye[i] + n * u[i];
    }
}
/* A shot of one body as it is, where the body (its part above `from` of its height) is whole in it and large enough; else
 * turned, opened and moved back, or brought nearer, by as little as makes it so. fill: how much of the picture's half it may
 * take, least: how much it takes at least; wide: the lens it may open to before the eye moves back. */
static void dc_keep(const DcBody* b, f32 from, f32 fill, f32 least, f32 wide, f32 floor, DcView* shot)
{
    const f32 aspect = dc_aspect(), low = b->feet[1] + b->lo[1] + from * (b->hi[1] - b->lo[1]);
    f32 p[DC_POINTS][3], mid[3], box[4];
    for (int i = 0; i < DC_POINTS; i++) { p[i][0] = b->p[i][0]; p[i][1] = fmaxf(b->p[i][1], low); p[i][2] = b->p[i][2]; }
    dc_middle(b, mid);
    DcView v = *shot;
    if (!dc_room(v.eye, floor)) {        /* (a small arena: from its edge, lower where it is wider there, with a lens that sees as much) */
        const f32 bear = atan2f(v.eye[2] - mid[2], v.eye[0] - mid[0]), want = hypotf(v.eye[0] - mid[0], v.eye[2] - mid[2]), up = v.eye[1] - floor;
        f32 e[3], best[3] = { v.eye[0], v.eye[1], v.eye[2] }, most = 0, far = 0, near = 0;
        for (int h = 0; h < 4; h++) {
            const f32 y = h ? 95.0f - 25.0f * h : up;                        /* (its height, 70, 45, 20) */
            if (h && y >= up) continue;
            const f32 d = dc_edge(mid, bear, want, y, floor, e);
            if (d > 1.15f * most) { most = d; memcpy(best, e, sizeof best); }
        }
        for (int i = 0; i < 3; i++) { far += (v.eye[i] - mid[i]) * (v.eye[i] - mid[i]); near += (best[i] - mid[i]) * (best[i] - mid[i]); }
        v.fov = fminf(80.0f, 2.0f / dc_rad * atanf(tanf(0.5f * dc_rad * v.fov) * sqrtf(far / fmaxf(near, 1.0f))));
        for (int i = 0; i < 3; i++) { if (i != 1) v.at[i] += best[i] - v.eye[i]; v.eye[i] = best[i]; }
    }
    for (int it = 0; it < 12; it++) {
        dc_turn_to((const f32 (*)[3])p, mid, aspect, fill, &v);
        dc_extent(&v, aspect, (const f32 (*)[3])p, DC_POINTS, box);
        const f32 size = 0.5f * fmaxf(gmm_bound(box[1], -4, 4) - gmm_bound(box[0], -4, 4), gmm_bound(box[3], -4, 4) - gmm_bound(box[2], -4, 4));
        const int in = !dc_free(b, v.eye, floor);
        const f32 q = in && dc_inside(b, v.eye, 6.0f) ? fmaxf(1.12f, size / fill) : size > fill ? size / fill : size < least ? size / least : 1.0f;
        if (fabsf(q - 1.0f) < 0.015f) break;
        f32 e[3];
        const f32 open = 2.0f / dc_rad * atanf(tanf(0.5f * dc_rad * v.fov) * q);
        if (q > 1.0f && v.fov < wide && !dc_inside(b, v.eye, 6.0f)) { v.fov = fminf(open, wide); continue; }
        const f32 g = q > 1.0f ? fminf(q, 1.25f) : fmaxf(q, 0.8f);
        for (int i = 0; i < 3; i++) e[i] = i == 1 ? v.eye[1] : mid[i] + (v.eye[i] - mid[i]) * g;
        if (q < 1.0f ? !dc_inside(b, e, 6.0f) : dc_room(e, floor) || dc_inside(b, v.eye, 6.0f)) {
            for (int i = 0; i < 3; i += 2) v.eye[i] = e[i];
            continue;
        }
        if (q < 1.0f) break;
        if (v.fov >= 80.0f) break;       /* (no room behind it: the lens) */
        v.fov = fminf(open, 80.0f);
    }
    *shot = v;
}
/* What a script's own shot is changed by comes in softly, so that new measures of the body or the room's corners never jerk
 * it (in `soft` ticks); its own movement and its shakes stay as they are. `shot` names it; another one, or a leap of the
 * script's eye, is a cut. */
static void dc_glide(u32 shot, f32 soft, const DcView* script, DcView* v)
{
    static struct { u32 shot, at; f32 eye[3]; DcView d; } g;
    const u32 now = colo_retrace_count(), dt = now - g.at;
    DcView d;
    f32 leap = 0;
    for (int i = 0; i < 3; i++) { d.eye[i] = v->eye[i] - script->eye[i]; d.at[i] = v->at[i] - script->at[i]; leap = fmaxf(leap, fabsf(script->eye[i] - g.eye[i])); }
    d.fov = v->fov - script->fov;
    if (shot == g.shot && dt <= 20 && leap <= 12.0f + 3.0f * dt) {
        const f32 a = 1.0f - expf(-(f32)dt / soft);
        for (int i = 0; i < 3; i++) { d.eye[i] = g.d.eye[i] + a * (d.eye[i] - g.d.eye[i]); d.at[i] = g.d.at[i] + a * (d.at[i] - g.d.at[i]); }
        d.fov = g.d.fov + a * (d.fov - g.d.fov);
    }
    g.shot = shot; g.at = now; g.d = d;
    for (int i = 0; i < 3; i++) { g.eye[i] = script->eye[i]; v->eye[i] = script->eye[i] + d.eye[i]; v->at[i] = script->at[i] + d.at[i]; }
    v->fov = script->fov + d.fov;
}
static DcView dc_view(const f32* eye, const f32* at, f32 fov)
{
    DcView v;
    for (int i = 0; i < 3; i++) { v.eye[i] = eye[i]; v.at[i] = at[i]; }
    v.fov = fov;
    return v;
}
static void dc_show(const DcView* v, f32* eye, f32* at, f32* fov)
{
    for (int i = 0; i < 3; i++) { eye[i] = v->eye[i]; at[i] = v->at[i]; }
    *fov = v->fov;
}
/* The entrance's last two shots (from the plates' opening on): the giant grows into the picture it will fill, then the
 * camera pulls back from its head and shoulders to the whole of it. While it is still small the lens looks to where it is now:
 * aimed at the middle of what it would be, it had Centiskorch at the picture's lower edge, half under it, for a second and a half. It turns there while the
 * flash fills the picture. */
static void dc_entrance(gptr model, f32 k, s32 f, const f32* feet, f32* eye, f32* at, f32* fov)
{
    if (!dc_on() || !model || f < 480 || !(k > 1.0f)) return;
    DcBody b, s;
    if (!dc_body(model, DC_FULL, k, &b)) return;
    memcpy(b.feet, feet, sizeof b.feet); dc_place(&b);
    const DcView script = dc_view(eye, at, *fov);
    DcView v = script;
    if (f < 849) {
        dc_keep(&b, 0.0f, 0.90f, 0.50f, 58.0f, feet[1], &v);
        const f32 w = xdmax_ramp(f, 540, 676);
        for (int i = 0; i < 3; i++) { v.eye[i] = eye[i] + w * (v.eye[i] - eye[i]); v.at[i] = at[i] + w * (v.at[i] - at[i]); }
        v.fov = *fov + w * (v.fov - *fov);
        if (f >= 498 && !dmh_off("COLO_DYNAMAX_GROWS")) {
            f32 mid[3];
            dc_body(model, DC_NOW, 0.0f, &s);
            memcpy(s.feet, feet, sizeof s.feet); dc_place(&s);
            dc_middle(&s, mid);
            dc_turn_to((const f32 (*)[3])s.p, mid, dc_aspect(), 0.90f, &v);
        }
    } else {
        const f32 back = xdmax_ramp(f, 849, 990);
        v.eye[1] = fminf(v.eye[1], feet[1] + fmaxf(4.0f, 0.60f * b.hi[1]));    /* (a low giant: from low down) */
        dc_keep(&b, 0.42f * (1.0f - back), 0.92f, 0.56f, 56.0f, feet[1], &v);
    }
    dc_glide(f < 849 ? 1 : 2, 9.0f, &script, &v);
    dc_show(&v, eye, at, fov);
}
/* A Pokemon's own body as it stood before it grew (a Gigantamax look's own model is gone while it is a giant) */
static struct { gptr out; DcBody b; } dc_before[SLOTS];
static void dc_remember(gptr out, gptr model)
{
    if (!out || !model || colo_dynamax_giant_weight(model) > 0.0f) return;
    int at = 0;
    for (int i = 0; i < SLOTS; i++) if (dc_before[i].out == out) { at = i; break; } else if (!dc_before[i].out) at = i;
    DcBody b;
    if (!dc_body(model, DC_OWN, 1.0f, &b)) return;
    dc_before[at].out = out; dc_before[at].b = b;
}
static f32 dc_large(const DcBody* b) { return fmaxf(b->hi[1] - b->lo[1], 0.75f * fmaxf(b->hi[0] - b->lo[0], b->hi[2] - b->lo[2])); }
/* The return: when the giant is gone from sight its Pokemon is back on its own place, nearer to the middle than a giant's. The
 * light that is left of it, and the camera with it, go there and do not leap. */
static void dc_go_home(int run, s32 f, f32* feet)
{
    static struct { s32 f, from_f; f32 raw[3], from[3], shown[3]; } w[DX_RUNS];
    if (!dc_on()) return;
    if (f <= 0 || f < w[run].f || f > w[run].f + 30) { w[run].from_f = -1000; memcpy(w[run].raw, feet, sizeof w[run].raw); memcpy(w[run].shown, feet, sizeof w[run].shown); }
    if (hypotf(feet[0] - w[run].raw[0], feet[2] - w[run].raw[2]) > 2.0f) { w[run].from_f = f; memcpy(w[run].from, w[run].shown, sizeof w[run].from); }
    const f32 a = xdmax_ramp(f, w[run].from_f, w[run].from_f + 27);
    w[run].f = f; memcpy(w[run].raw, feet, sizeof w[run].raw);
    if (w[run].from_f > -1000) for (int i = 0; i < 3; i++) feet[i] = w[run].from[i] + a * (feet[i] - w[run].from[i]);
    memcpy(w[run].shown, feet, sizeof w[run].shown);
}
/* The lights of the return are in the giant's centimetres, for Sword's one shot of it from 3,070 of them. Ours goes on to the
 * Pokemon at its own size, and a small one (Eevee) was behind its light there, or we were in it (Joltik: a white picture). On the
 * way there a centimetre becomes no more than leaves the lights (200 of them) less than half of our picture's height. */
static struct { gptr out; u32 at; f32 high; } dc_own_view;    /* how much our picture of it at its own size shows */
static f32 dc_lights(gptr out, s32 f, f32 cm)
{
    if (!dc_on() || dc_own_view.out != out || colo_retrace_count() - dc_own_view.at > 20 || !(cm > 0.0f)) return 1.0f;
    return 1.0f + xdmax_ramp(f, 74, 118) * (fminf(1.0f, dc_own_view.high / (440.0f * cm)) - 1.0f);
}
/* Its return and its faint: Sword's bearings and beats, the distance from the body: whole as a giant, whole at its own size
 * after, and between the two as near as its size then asks for. drawn: how large it is drawn now, of the giant (1: all of
 * it); home: the return's camera is on its way to the Pokemon at its own size, 0..1. */
static int dc_return(gptr out, gptr model, f32 k, int shown_giant, int faints, int shot, f32 drawn, f32 home, f32 fill, f32 settle, const f32* feet, f32* eye, f32* at, f32* fov)
{
    static struct { gptr out; int shot; u32 at; f32 turn; } side;
    static struct { gptr out; u32 at; DcBody g, o; } last;
    if (!dc_on() || !model) return 0;
    DcBody g, o;
    const u32 now = colo_retrace_count();
    int have = 0;
    f32 hangs = 0.0f;
    for (int i = 0; i < SLOTS; i++) if (dc_before[i].out == out) { hangs = dc_before[i].b.lo[1]; if (!faints) { o = dc_before[i].b; have = 1; } }
    if (shown_giant) {
        if (!dc_body(model, DC_FULL, k, &g)) return 0;
        if (!have) {        /* (as it lies now, at its own size: there one that floats hangs higher than its giant does) */
            o = g; dc_size(&o, dc_own_size(model) / k);
            const f32 up = fmaxf(0.0f, hangs - o.lo[1]);
            for (int i = 0; i < DC_POINTS; i++) o.own[i][1] += up;
            o.lo[1] += up; o.hi[1] += up; o.core[0][1] += up; o.core[1][1] += up;
        }
        if (faints) {       /* (and the pose its last blow leaves it in: some rear up far above the body they stand with, Falinks's row falls apart) */
            static struct { gptr out; int shot; u32 at; f32 own[DC_POINTS][3]; } up;
            if (up.out != out || up.shot != shot || now - up.at > 20) memcpy(up.own, g.own, sizeof up.own);
            up.out = out; up.shot = shot; up.at = now;
            if (drawn > 0.97f) colo_battle_body_poses(model, up.own[0]);
            memcpy(g.own, up.own, sizeof g.own);
            for (int i = 0; i < DC_POINTS; i++) g.hi[1] = fmaxf(g.hi[1], g.own[i][1]);
        }
        last.out = out; last.at = now; last.g = g; last.o = o;
    } else if (last.out == out && now - last.at < 400) { g = last.g; o = last.o; }
    else {
        if (!dc_body(model, DC_OWN, 1.0f, &o)) return 0;
        g = o; dc_size(&g, k / dc_own_size(model));
    }
    for (int i = 0; i < 3; i++) g.feet[i] = o.feet[i] = feet[i];
    g.face = o.face = rdf32(model + 0x28);
    const f32 G = dc_large(&g), O = dc_large(&o);
    for (int i = 0; i < DC_POINTS; i++) {          /* (and the ground under one that floats: the light and the bursts are there) */
        if (g.own[i][1] < g.lo[1] + 0.15f * (g.hi[1] - g.lo[1])) g.own[i][1] = 0.0f;
        if (o.own[i][1] < o.lo[1] + 0.15f * (o.hi[1] - o.lo[1])) o.own[i][1] = 0.0f;
    }
    dc_place(&g); dc_place(&o);
    const f32 size = G > 1.05f * O ? gmm_bound((drawn * G - O) / (G - O), 0.0f, 1.0f) * (1.0f - home) : 0.0f;
    f32 d[3], l = 0;
    for (int i = 0; i < 3; i++) { d[i] = eye[i] - at[i]; l += d[i] * d[i]; }
    l = sqrtf(l); if (l < 1e-3f) return 0;
    const f32 bear = atan2f(eye[2] - feet[2], eye[0] - feet[0]), elev = gmm_bound(asinf(gmm_bound(d[1] / l, -1, 1)), -14 * dc_rad, 14 * dc_rad);
    DcShot s;
    DcView v[2];
    memset(&s, 0, sizeof s);
    s.aspect = dc_aspect(); s.floor = feet[1]; s.wide = 72.0f; s.n = DC_POINTS;
    s.p = (const f32 (*)[3])g.p; s.fill = s.up = s.down = fill; s.fov = gmm_bound(*fov, 40.0f, 56.0f); s.low = 3.0f; s.high = fmaxf(26.0f, 0.55f * g.hi[1]); s.near = 14.0f;
    if (side.out != out || side.shot != shot || now - side.at > 20) {   /* (no room there, behind one that stands at the wall: from the nearest side that has it) */
        f32 best = 1e9f;
        side.out = out; side.shot = shot;
        for (int i = 0; i <= 24; i++) {
            const f32 turn = (i & 1 ? 1 : -1) * ((i + 1) / 2) * 15 * dc_rad, c = dc_solve(&s, bear + turn, elev, v) + 0.12f * fabsf(turn);
            if (c < best) { best = c; side.turn = turn; }
            if (c < 0.02f) break;
        }
    }
    side.at = now;
    dc_solve(&s, bear + side.turn, elev, v);
    s.p = (const f32 (*)[3])o.p; s.fill = s.up = s.down = settle; s.fov = 42.0f; s.low = gmm_bound(0.7f * o.hi[1], 1.2f, 2.0f); s.high = 14.0f + 0.6f * o.hi[1]; s.near = gmm_bound(2.5f * O, 5.0f, 9.0f);
    dc_solve(&s, bear + side.turn, gmm_bound(elev, -4 * dc_rad, 5 * dc_rad), v + 1);
    for (int i = 0; i < 3; i++) d[i] = v[1].eye[i] - v[1].at[i];
    dc_own_view.out = out; dc_own_view.at = now; dc_own_view.high = 2.0f * sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * tanf(0.5f * dc_rad * v[1].fov);
    for (int i = 0; i < 3; i++) { v[1].eye[i] += size * (v[0].eye[i] - v[1].eye[i]); v[1].at[i] += size * (v[0].at[i] - v[1].at[i]); }
    v[1].fov += size * (v[0].fov - v[1].fov);
    dc_show(v + 1, eye, at, fov);
    return 1;
}
static f32 dc_base[DX_RUNS][2];           /* how high the user's and the target's lowest points hang (dc_actor) */
static struct { gptr model; f32 fill; DcBody b; } dc_subject[DX_RUNS][2];     /* a Max Move's user and target, 0: its shots as composed */
/* What a Max Move's shot frames of a Pokemon: the height and reach the director counts in (its joints': 0.85 of the body's)
 * and how high its lowest point hangs; 0: not measured */
static int dc_actor(gptr model, int giant, f32* h, f32* reach, f32* base)
{
    DcBody b;
    if (!dc_on() || !model || !dc_body(model, DC_NOW, 0.0f, &b)) return 0;
    f32 far = 0;
    for (int i = 0; i < DC_POINTS; i++) far = fmaxf(far, hypotf(b.own[i][0], b.own[i][2]));
    *base = giant ? fmaxf(0.0f, b.lo[1]) : 0.0f;
    *h = 0.85f * (b.hi[1] - *base);
    *reach = 0.92f * far;
    return 1;
}
/* Whom the director's shots must not cut: a giant with a look of its own size. A Gigantamax look's user shots stay as they were
 * composed (looks: 1 it has one); as a target it is to be whole too. */
static void dc_actor_net(int run, gptr model, int target, int giant, int looks)
{
    dc_subject[run][target].model = 0;
    if (!dc_on() || !model || !giant || (looks && !target)) return;
    if (!dc_body(model, DC_NOW, 0.0f, &dc_subject[run][target].b)) return;
    dc_subject[run][target].model = model;
    dc_subject[run][target].fill = looks ? 1.0f : 0.97f;
}
/* the director's shot of the user or the target, where a wing or a tail would leave the picture, or what it lifts as it attacks:
 * from then on to the end of the shot there is room for it */
static void dc_actor_shot(int run, int target, const f32* feet, f32 floor, f32* eye, f32* at, f32* fov)
{
    if (!dc_on() || !dc_subject[run][target].model) return;
    DcBody* b = &dc_subject[run][target].b;
    if (colo_battle_body_lifts(dc_subject[run][target].model, b->own[0])) for (int j = 0; j < 3; j++) {
        b->lo[j] = 1e9f; b->hi[j] = -1e9f;
        for (int i = 0; i < DC_POINTS; i++) { b->lo[j] = fminf(b->lo[j], b->own[i][j]); b->hi[j] = fmaxf(b->hi[j], b->own[i][j]); }
    }
    memcpy(b->feet, feet, sizeof b->feet); dc_place(b);
    const DcView script = dc_view(eye, at, *fov);
    DcView v = script;
    dc_keep(b, 0.0f, dc_subject[run][target].fill, 0.0f, 66.0f, floor, &v);
    dc_glide(8 + 2 * (u32)run + (u32)target, 5.0f, &script, &v);
    dc_show(&v, eye, at, fov);
}
/* What comes down on the target, seen over it. In Max Flare and its two G-Max versions (eg757) Sword's camera goes from the user
 * to a place low behind the target, and the ball comes at it over the target's head, until the cut to the front just before it
 * strikes. Our shots of a target are taken from the front: there the ball comes from behind the camera, and for a second only
 * the one that waits is seen. So here too: from behind, both in the picture. from, to: how far up and ahead of the target's
 * middle it hangs at the cut and when it is `there`, in the script's centimetres, at one of normal size and at a giant. */
typedef struct { const char* key; int cut, end, there; f32 from[2][2], to[2][2]; } DcComes;
static const DcComes dc_comes[] = {
    { "max-fire",        90, 158, 160, { { 1326, 2624 }, { 2000, 2500 } }, { { 1010, 1410 }, { 1280, 1006 } } },
    { "gmax-centiferno", 90, 158, 160, { { 1326, 2624 }, { 2000, 2500 } }, { { 1010, 1410 }, { 1280, 1006 } } },
    { "gmax-wildfire",   90, 158, 159, { { 1326, 3724 }, { 2000, 3500 } }, { {  800,  600 }, {  920,  359 } } },
};
/* a view of it that holds the target and the ball as it is at two ticks, turned off the line behind the target; returns what is wrong with it */
static f32 dc_comes_at(const DcComes* c, const DcBody* b, const int* ticks, f32 turn, const f32* ez, f32 unit, f32 floor, DcView* v)
{
    f32 p[DC_POINTS + 16][3], m[3], ball[2][3];
    const int g = b->giant != 0;
    const f32 h = b->hi[1] - b->lo[1], more = g ? 1.06f : 1.35f;      /* (air round a small one) */
    dc_middle(b, m);
    for (int i = 0; i < DC_POINTS; i++) for (int k = 0; k < 3; k++) { p[i][k] = m[k] + more * (b->p[i][k] - m[k]); if (k == 1) p[i][k] = fmaxf(p[i][k], floor); }
    for (int j = 0; j < 2; j++) {
        const f32 t = dmh_ease(7, (f32)(ticks[j] - c->cut) / (f32)(c->there - c->cut)), on = unit * (c->from[g][1] + t * (c->to[g][1] - c->from[g][1])), r = unit * (120.0f + 230.0f * t);
        ball[j][0] = m[0] - on * ez[0]; ball[j][1] = m[1] + unit * (c->from[g][0] + t * (c->to[g][0] - c->from[g][0])); ball[j][2] = m[2] - on * ez[2];
        for (int i = 0; i < 8; i++) {
            const f32 a = i * 0.7853982f, x = r * cosf(a);
            p[DC_POINTS + 8 * j + i][0] = ball[j][0] + x * ez[2]; p[DC_POINTS + 8 * j + i][1] = ball[j][1] + r * sinf(a); p[DC_POINTS + 8 * j + i][2] = ball[j][2] - x * ez[0];
        }
    }
    DcShot s;
    memset(&s, 0, sizeof s);
    s.p = (const f32 (*)[3])p; s.n = DC_POINTS + 16; s.aspect = dc_aspect(); s.fill = s.up = s.down = 0.90f; s.fov = 46.0f; s.wide = 74.0f;
    s.floor = floor; s.low = g ? 5.0f : gmm_bound(0.3f * h, 1.5f, 4.0f); s.high = 10.0f + 0.4f * h; s.near = 10.0f;
    const f32 cuts = dc_solve(&s, atan2f(ez[2], ez[0]) + turn, (g ? -9.0f : -12.0f) * dc_rad, v);
    return 4.0f * cuts + fmaxf(0.0f, v->fov - 56.0f) / 30.0f + (dc_through(b, v->eye, ball[0], 0.9f) ? 0.4f : 0.0f) + (dc_through(b, v->eye, ball[1], 0.9f) ? 0.4f : 0.0f) + (dc_inside(b, v->eye, 5.0f) ? 6.0f : 0.0f);
}
/* Sword's shot has two camera keys, at the cut and at its end, and one even movement between them: so has this one. */
static int dc_incoming(int run, const GmmShot* plan, int f, gptr model, const f32* feet, const f32* ez, f32 h, f32 floor, f32* eye, f32* at, f32* fov)
{
    static struct { const DcComes* c; u32 at; int good; DcView v[2]; } w[DX_RUNS];
    const DcComes* c = 0;
    for (u32 i = 0; i < sizeof dc_comes / sizeof dc_comes[0]; i++) if (!strcmp(plan->key, dc_comes[i].key)) c = dc_comes + i;
    if (!dc_on() || !c || !model || f < c->cut || f >= c->end) return 0;
    const u32 now = colo_retrace_count();
    if (w[run].c != c || now - w[run].at > 20) {
        static const f32 turns[8] = { 32, 44, 20, -32, -44, 60, -20, -60 };      /* (first the side its front is shown from after it) */
        const int ticks[2][2] = { { c->cut, c->cut + (c->end - c->cut) * 6 / 10 }, { c->cut + (c->end - c->cut) * 6 / 10, c->end } };
        f32 best = 1e9f, off = 0.0f; (void)off;
        DcBody b;
        w[run].c = c; w[run].good = 0;
        if (dc_body(model, DC_NOW, 0.0f, &b)) {
            memcpy(b.feet, feet, sizeof b.feet); dc_place(&b);
            /* (a centimetre of the script there: port_src/xd/dmxfx.c dx_unit_of) */
            f32 unit = dxh_rf(run, DX_W_TUNIT);
            if (!(unit > 0.0f)) unit = b.giant ? dxh_rf(run, DX_W_UG) : h / 120.0f;
            for (int i = 0; i < 8; i++) {
                const f32 turn = (plan->attack < 0 ? -1.0f : 1.0f) * turns[i] * dc_rad;
                DcView v[2];
                const f32 cost = dc_comes_at(c, &b, ticks[0], turn, ez, unit, floor, &v[0]) + dc_comes_at(c, &b, ticks[1], turn, ez, unit, floor, &v[1])
                    + fabsf(fabsf(turns[i]) - 32.0f) / 90.0f + (turns[i] < 0 ? 0.1f : 0.0f);
                if (cost < best) { best = cost; off = turn; memcpy(w[run].v, v, sizeof v); }
            }
            w[run].good = best < 1.2f;
            G8D_LOG("gen8: max shot %s: from behind the target, %.0f degrees off, %.2f (%s), a centimetre %.4f\n", plan->key, (double)(off / dc_rad), (double)best, w[run].good ? "taken" : "no room", (double)unit);
        }
    }
    w[run].at = now;
    if (!w[run].good) return 0;
    const f32 t = (f32)(f - c->cut) / (f32)(c->end - c->cut);
    DcView v;
    for (int k = 0; k < 3; k++) { v.eye[k] = w[run].v[0].eye[k] + t * (w[run].v[1].eye[k] - w[run].v[0].eye[k]); v.at[k] = w[run].v[0].at[k] + t * (w[run].v[1].at[k] - w[run].v[0].at[k]); }
    v.fov = w[run].v[0].fov + t * (w[run].v[1].fov - w[run].v[0].fov);
    dc_show(&v, eye, at, fov);
    return 1;
}
/* What breaks up round a target of normal size. Under Max Lightning, G-Max Volt Crash and G-Max Stun Shock (eg759) the ground
 * bursts into plates, some of them higher than the target, all round our shot of it: one of them filled the picture. Sword goes
 * with its last camera key to the floor before them, 800 cm from their middle, back to 1,500 and up along the bolt while the
 * lens opens from 50 to 70 degrees; then still. Round a giant the plates are small. */
static const struct { const char* key; int from, still; } dc_plates[] = {
    { "max-electric", 195, 266 }, { "gmax-voltcrash", 195, 266 }, { "gmax-stunshock", 330, 401 } };
static int dc_broken_ground(int run, const GmmShot* plan, int f, int giant, const f32* feet, const f32* ez, f32 h, f32 floor, f32* eye, f32* at, f32* fov)
{
    int c = -1;
    if (!dc_on() || giant) return 0;
    for (u32 i = 0; i < sizeof dc_plates / sizeof dc_plates[0]; i++) if (!strcmp(plan->key, dc_plates[i].key)) c = (int)i;
    if (c < 0 || f < dc_plates[c].from || f >= plan->release) return 0;
    f32 unit = dxh_rf(run, DX_W_TUNIT);
    if (!(unit > 0.0f)) unit = h / 120.0f;
    const f32 t = gmm_progress(f, dc_plates[c].from, dc_plates[c].still);
    f32 away = (800.0f + 700.0f * t) * unit;
    DcView v;
    v.fov = 50.0f + 20.0f * t;
    for (int i = 0; i < 40; i++, away *= 0.96f) {        /* (as far as the room allows) */
        v.eye[0] = feet[0] - away * ez[0]; v.eye[1] = floor + fmaxf(100.0f * unit, 1.2f); v.eye[2] = feet[2] - away * ez[2];
        if (dc_room(v.eye, floor)) break;
    }
    v.at[0] = feet[0]; v.at[1] = floor + (100.0f + 900.0f * t) * unit; v.at[2] = feet[2];
    if (f == dc_plates[c].from) G8D_LOG("gen8: max shot %s: from the floor before the target, %.0f units away, a centimetre %.4f\n", plan->key, (double)away, (double)unit);
    dc_show(&v, eye, at, fov);
    return 1;
}
/* A newer move's view of both (host/move_camera_play.inc mvc_with) takes a body for no wider than three quarters of its height:
 * of one longer than high (Falinks's row, Centiskorch, Steelix) the ends were cut as the picture closed in on the blow. A giant
 * target is in it with all of its body, by the points the shots above go by: the eye goes back along its line, and aside, by as
 * little as that takes, and the user stays where it is in the picture. want: such a view is on, the target in sight; cut: a new
 * view; again: the same tick once more. The walls come after this and bring the eye nearer with a wider lens (mvc_settle), so
 * that is reckoned with. */
static void dc_target_whole(gptr out, int want, int cut, int again, const f32* user, f32 high, f32* eye, f32* at, f32 lens)
{
    static f32 part;
    const gptr model = g8_giants && dc_on() && out ? g8d_model_of(out) : 0;
    if (!model || !(colo_dynamax_giant_weight(model) > 0.5f)) { part = 0.0f; return; }
    if (!again) part = cut ? want : gmm_bound(want, part - 0.07f, part + 0.07f);
    DcBody b;
    if (part <= 0.0f || !dc_body(model, DC_NOW, 0.0f, &b)) return;
    f32 r[3], u[3], f[3], a[3], room, top, far = 0.0f;
    dc_axes(eye, at, r, u, f);
    for (int i = 0; i < 3; i++) { a[i] = at[i]; far += (at[i] - eye[i]) * (at[i] - eye[i]); }
    const f32 was = fmaxf(sqrtf(far), 1.0f), t = tanf(0.5f * dc_rad * gmm_bound(lens, 18.0f, 74.0f));
    far = was;
    gmm_fit_room(gmm_room(), &room, &top);
    room = fmaxf(room, 20.0f);
    for (int it = 0; it < 6; it++) {
        const f32 flat = f[0] * f[0] + f[2] * f[2], away = -(a[0] * f[0] + a[2] * f[2]), in = room * room - a[0] * a[0] - a[2] * a[2];
        const f32 wall = in > 0.0f && flat > 1e-4f ? (sqrtf(away * away + in * flat) - away) / flat : far, near = gmm_bound(wall, 1.0f, far), most = fmaxf(was, wall * fmaxf(1.0f, 0.60f / t));     /* (up to 62 degrees) */
        const f32 open = far / near, up = 0.92f * t * open, down = up, wide = up * dc_aspect();
        f32 A = -1e9f, B = -1e9f, C = -1e9f, D = -1e9f;
        for (int i = 0; i < DC_POINTS + 2; i++) {
            const f32* q = i < DC_POINTS ? b.p[i] : user;
            const f32 d[3] = { q[0] - a[0] + near * f[0], q[1] + (i > DC_POINTS ? high : 0.0f) - a[1] + near * f[1], q[2] - a[2] + near * f[2] };
            const f32 z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
            f32 x = d[0] * r[0] + d[2] * r[2], y = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
            if (i >= DC_POINTS) {        /* (the user: no further out than it is) */
                if (z < 1.0f) continue;
                x = gmm_bound(x, -wide * z, wide * z); y = gmm_bound(y, -down * z, up * z);
            }
            A = fmaxf(A, x - wide * z); B = fmaxf(B, -x - wide * z); C = fmaxf(C, y - up * z); D = fmaxf(D, -y - down * z);
        }
        const f32 back = fmaxf(0.0f, fmaxf((A + B) / (2.0f * wide), (C + D) / (up + down)));
        const f32 x = gmm_bound(0.0f, A - wide * back, wide * back - B), y = gmm_bound(0.0f, C - up * back, down * back - D);
        if (back + fabsf(x) + fabsf(y) < 0.004f * near) break;
        for (int i = 0; i < 3; i++) a[i] += x * r[i] + y * u[i];
        far = fminf(far + back * open, most);
    }
    const f32 w = part * part * (3.0f - 2.0f * part);
    for (int i = 0; i < 3; i++) { eye[i] += w * (a[i] - far * f[i] - eye[i]); at[i] += w * (a[i] - at[i]); }
}
/* The newer moves' camera takes the arena for a circle, as wide as the nearest thing in it (gmm_fit_room): that of a small one
 * lies nearly all inside a giant's own, and the lens ended right before its belly. Where the walls so take away from a giant
 * target what the view was meant to show of it, it is seen from where the arena really ends (dc_solve): from the user's side,
 * as near to that view as shows it whole, with the user in the picture if there is room for both, and so until the next
 * view. In the middle of a view only when it lasts, and gently. want: not a view of the user alone, the target in sight; shot:
 * a new view begins; user: its place (0: out of sight); meant: the view before the walls. */
static void dc_target_walls(gptr out, int want, int shot, const f32* user, f32 high, const DcView* meant, f32* eye, f32* at, f32* fov)
{
    static struct { u32 at, age, lost; f32 part, bear, elev, stood; int on, both; DcView own; } w;
    const gptr model = g8_giants && dc_on() && out ? g8d_model_of(out) : 0;
    if (!model || !(colo_dynamax_giant_weight(model) > 0.5f)) { w.at = 0; w.on = 0; w.part = 0.0f; return; }
    DcBody b[DC_BODIES];
    const int n = dc_bodies(b);
    int who = -1, first = 0;
    for (int i = 0; i < n; i++) if (b[i].model == model) who = i;
    if (who < 0) return;
    const u32 now = colo_retrace_count(), dt = now - w.at;
    const f32 aspect = dc_aspect(), stood = dc_stood, broad = dc_broad;
    const DcView v = dc_view(eye, at, *fov);
    f32 box[4], mid[3], p[DC_POINTS + 2][3];
    const int cut = dt > 8 || (shot && dt);
    w.at = now; w.age = cut ? 0 : w.age + dt;
    if (cut || !want) w.on = 0;
    if (cut) { w.part = 0.0f; w.lost = 0; }
    const f32 whole = dc_extent(meant, aspect, (const f32 (*)[3])b[who].p, DC_POINTS, box), seen = dc_extent(&v, aspect, (const f32 (*)[3])b[who].p, DC_POINTS, box);
    const int lost = want && whole > 0.5f && (seen < 0.9f * whole || dc_inside(b + who, v.eye, 2.0f));
    const int early = w.age <= 6;
    w.lost = lost ? w.lost + dt : 0;
    if (!lost && !w.on && w.part <= 0.0f) return;
    memcpy(p, b[who].p, sizeof b[who].p);
    for (int i = 0; i < 2; i++) for (int j = 0; j < 3; j++) p[DC_POINTS + i][j] = user ? user[j] + (j == 1 ? i * high : 0.0f) : b[who].feet[j];
    dc_middle(b + who, mid);
    DcShot s = { (const f32 (*)[3])p, DC_POINTS, 0.86f, 0.62f, 0.86f, gmm_bound(meant->fov, 36.0f, 50.0f), 66.0f, aspect, 1e9f, 5.0f, fmaxf(32.0f, 0.62f * b[who].hi[1]), 12.0f };
    for (int i = 0; i < n; i++) s.floor = fminf(s.floor, b[i].feet[1]);
    dc_broad = 0.8f;
    if (lost && !w.on && (early || w.lost > 24)) {
        const f32 d[3] = { meant->eye[0] - meant->at[0], meant->eye[1] - meant->at[1], meant->eye[2] - meant->at[2] };
        const f32 bear = atan2f(d[2], d[0]), lane = user ? atan2f(user[2] - mid[2], user[0] - mid[0]) : bear;
        f32 best = 1.0f - seen + dc_hidden(b, n, who, v.eye, 0) - 0.10f;         /* (worth it only when it shows more) */
        w.elev = gmm_bound(atan2f(d[1], hypotf(d[0], d[2])), -10 * dc_rad, 12 * dc_rad);
        dc_stood = -1.0f;
        for (int both = user != 0; both >= 0; both--) for (int t = 0; t < 24; t++) {
            const f32 off = (t + 1) / 2 * 15.0f * dc_rad, to = lane + (t & 1 ? -off : off), turn = fabsf(dc_wrap(to - bear));
            if (!early && turn > 0.6f) continue;                           /* (in the middle of a view no swing round the field) */
            DcView q;
            s.n = DC_POINTS + 2 * both;
            f32 c = dc_solve(&s, to, w.elev, &q) + 0.10f * off / 1.57f + 0.05f * turn / 1.57f + (t ? 0.0f : 0.05f) + (both ? 0.0f : 0.08f);
            if (c >= best) continue;
            c += dc_hidden(b, n, who, q.eye, 0) + dc_trainer(&q, aspect);
            for (int i = 0; i < n; i++) if (b[i].seen && dc_inside(b + i, q.eye, 8.0f)) c += 1.0f;
            if (c < best) { best = c; w.on = first = 1; w.both = both; w.bear = to; w.stood = q.eye[1] - s.floor; }
        }
        if (!first) w.lost = 0;                                          /* (nothing better: asked again later) */
        if (first) G8D_LOG("gen8: a giant target cut by the walls: %.2f of it in the picture, %.2f meant; from %.0f degrees off the lane, %s\n", (double)seen, (double)whole, (double)(dc_wrap(w.bear - lane) / dc_rad), w.both ? "with the user" : "alone");
    }
    if (first && early) w.part = 1.0f;
    else w.part = gmm_bound(w.on, w.part - 0.035f * dt, w.part + 0.035f * dt);
    if (w.part > 0.0f || w.on) {
        DcView q;
        s.n = DC_POINTS + (w.both && user ? 2 : 0);
        dc_stood = w.stood;
        dc_solve(&s, w.bear, w.elev, &q);
        const f32 a = first ? 1.0f : 1.0f - expf(-(f32)dt / 12.0f), k = w.part * w.part * (3.0f - 2.0f * w.part);
        for (int i = 0; i < 3; i++) {
            w.own.eye[i] += a * (q.eye[i] - w.own.eye[i]); w.own.at[i] += a * (q.at[i] - w.own.at[i]);
            eye[i] += k * (w.own.eye[i] - eye[i]); at[i] += k * (w.own.at[i] - at[i]);
        }
        w.own.fov += a * (q.fov - w.own.fov); *fov += k * (w.own.fov - *fov);
        w.stood = w.own.eye[1] - s.floor;
    }
    dc_stood = stood; dc_broad = broad;
}
