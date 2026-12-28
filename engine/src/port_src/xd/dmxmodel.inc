/* Sword's move models in a Max / G-Max Move (mode 3): the DMMD section of the particle file,
 * included by dmxfx.c. The host (host/gen8_dmxfx.inc, dmh_*) keeps the section's CPU part (positions,
 * normals, skin, each frame's bone matrices, materials, the keys' objects and their script commands) in the port's low
 * memory and puts what GX reads (texture coordinates, display lists, textures, and two vertex buffers per object) in a
 * block of the game's heap for the run; it writes one stage per run (DM_*).
 *
 * Each object is a c120 model of the key's script (cmn_locator: a place with nothing drawn). Its place each frame comes
 * from its c125 / c141 (a point on the user or the target), c124 (position), c128 (scale), c129 / c132 (turns),
 * c155 (an arc; Max Moves: a shake), c134 (shown / hidden), c150 / c151 (its motion and speed), c144 / c145 (material colours). Drawn
 * solid (never see-through), lit on the CPU with the material's ramp, shadow colour and fresnel rim; textures at their
 * own size. Particle sets placed on a model (DMPL kind 9) follow its object (its 'locator' joint when it has one).
 *
 * What the commands mean is read off the scripts, not from Sword's code. */
extern void GXSetArray(s32 attr, void* base, u8 stride);
extern void GXCallDisplayList(void* list, u32 nbytes);
extern void DCFlushRange(void* addr, u32 n);
extern u8* colo_dmxmodel_stage(void);   /* the host's: DX_RUNS stages of DM_WORDS words, 0 when there are no models */

enum { DM_ON = 0, DM_KEY, DM_BASE, DM_NOBJ, DM_UNITMODE, DM_LIGHT, DM_TAB = 8, DM_MAXOBJ = 16,
       DM_SCENE_FX = DM_TAB + 2 * DM_MAXOBJ, DM_WORDS = DM_SCENE_FX + 1 };

static u8* dm_stage(u32 ri) { u8* s = colo_dmxmodel_stage(); return s ? s + 4 * DM_WORDS * ri : 0; }
static u8* dm_key(u32 ri) { u8* s = dm_stage(ri); return s && SW(s, DM_ON) ? (u8*)SW(s, DM_KEY) : 0; }
static u8* dm_obj(u32 ri, u32 i) { u8* s = dm_stage(ri); u8* k = dm_key(ri); return k ? (u8*)SW(s, DM_BASE) + U32(k, 0x24) + 0x18 * i : 0; }
static u32 dm_sets_in_target_units(u32 ri) { u8* s = dm_stage(ri); return s && SW(s, DM_ON) && SW(s, DM_KEY) && SW(s, DM_UNITMODE) == 0; }
static u8* dm_model(u32 ri, s32 mi) { u8* s = dm_stage(ri); u8* b = (u8*)SW(s, DM_BASE); return mi < 0 ? 0 : b + U32(b, 0x0C) + 0x50 * mi; }

/* the easings (index: 0 linear, then Sine Quad Cubic Quart Quint Expo Circ Back Elastic Bounce, each In Out InOut) */
static f32 dm_ease_in(u32 fam, f32 t)
{
    switch (fam) {
    case 0: return 1.0f - dx_cos(t * 1.5707963f);
    case 1: return t * t;
    case 2: return t * t * t;
    case 3: return t * t * t * t;
    case 4: return t * t * t * t * t;
    case 5: { extern double pow(double x, double y); return t <= 0.0f ? 0.0f : (f32)pow(2.0, 10.0 * (double)(t - 1.0f)); }
    case 6: return 1.0f - dx_sqrt(1.0f - t * t);
    case 7: return t * t * (2.70158f * t - 1.70158f);
    case 8: { extern double pow(double x, double y);
              return t <= 0.0f || t >= 1.0f ? t : -(f32)pow(2.0, 10.0 * (double)(t - 1.0f)) * dx_sin((t - 1.075f) * DX_TAU / 0.3f); }
    default: {   /* bounce in = 1 - bounce out (1 - t) */
        f32 u = 1.0f - t, r;
        if (u < 1.0f / 2.75f) r = 7.5625f * u * u;
        else if (u < 2.0f / 2.75f) { u -= 1.5f / 2.75f; r = 7.5625f * u * u + 0.75f; }
        else if (u < 2.5f / 2.75f) { u -= 2.25f / 2.75f; r = 7.5625f * u * u + 0.9375f; }
        else { u -= 2.625f / 2.75f; r = 7.5625f * u * u + 0.984375f; }
        return 1.0f - r;
    }
    }
}
static f32 dm_ease(u32 e, f32 t)
{
    u32 fam, kind;
    t = dx_clamp01(t);
    if (!e || e > 33) return t;
    fam = (e - 1) / 3; kind = (e - 1) % 3;
    if (kind == 0) return dm_ease_in(fam, t);
    if (kind == 1) return 1.0f - dm_ease_in(fam, 1.0f - t);
    return t < 0.5f ? 0.5f * dm_ease_in(fam, 2.0f * t) : 1.0f - 0.5f * dm_ease_in(fam, 2.0f - 2.0f * t);
}

static f32 dm_cut_end(const u8* md);
/* an object's state at frame f */
typedef struct {
    f32 base[3];          /* its anchor in XD's world */
    f32 unit;             /* XD units a Sword unit about its anchor */
    f32 pos[3], scale[3], rot[3], rot2[3], shake[3];
    f32 mat[8][10];       /* per material: base rgb, fresnel rgb, strength, power, (used) */
    u8 vis, alive, nmat, aim;   /* aim: 0 no, 1 turns level to a point (c130), 2 turns to it in 3D */
    f32 frame;            /* its motion's frame */
    f32 ax[3][3];         /* the axes its turns are about, in XD's world (columns x y z) */
    f32 look[3], turn[3]; /* the point it looks at; a turn of its own before the others (c130's yaw, c136) */
    f32 span;             /* it reaches from its Pokemon to the other: so far ahead (centimetres; 0: it does not; below 0: from the user) */
    f32 cut;              /* its cut end is so far ahead of its place (centimetres; 0: it has none that our picture shows): dm_span */
    f32 round;            /* a ring that lies round the body it is put at: how wide it is inside (centimetres, half across; 0: none) */
    f32 low;              /* the ground under both: its heights, as a share of its breadth's measure (0: as the rest) */
    u8 at;                /* whom its last place names (c125: 0 the user, 1 the target) */
    f32 grip;             /* in a hand (held): how far up it that hand has it (centimetres) */
    u8 held;              /* it is in a Pokemon's hand (dm_hold) */
    u8 hung;              /* it hangs on the camera (c141) */
    u8 level;             /* its turn counts in the world's axes: no place turns it any more */
    u8 listed;            /* the placement list has its way (dm_listed): `m` is its whole matrix */
    f32 own;              /* 1: its last place is a point of the user's (c125): what hangs on it is as large as that one's things; on its way to another place less, down to 0 */
    f32 m[3][4];
} DmState;
/* XD units a Sword unit about a who, as Sword's shots of the move are placed (host gen8_dmxfx.inc dxh_camera_at): the
 * user (a giant) its height / 1,500, the target its height / 120 (a giant: / 1,500); DM_UNIT 1: the particles' unit. With
 * a file that has the scripts' own numbers: the centimetre its particles have there, so that both stay one thing. */
static f32 dm_unit(u8* st, u32 ri, u32 who)
{
    u8* stg = dm_stage(ri);
    if (stg && SW(stg, DM_UNITMODE) == 1) return SF(st, DX_W_UG);
    if (dx_max_script(st)) return dx_unit_of(st, who ? 1 : 0);
    if (!who) return SF(st, DX_W_HNOW) / 1500.0f;
    return SF(st, DX_W_THEIGHT) / (SW(st, DX_W_TSIZE) == 62 ? 1500.0f : 120.0f);
}
/* the field's unit: the distance between the two sides / Sword's 1,400 (0: they stand on one spot) */
static f32 dm_field(u8* st)
{
    f32 x = SF(st, DX_W_FEET) - SF(st, DX_W_TFEET), z = SF(st, DX_W_FEET + 2) - SF(st, DX_W_TFEET + 2);
    return dx_sqrt(x * x + z * z) / 1400.0f;
}
/* The script's own field: 0 is the middle between the two, which stand 440 apart, +z the user's side. Before a giant they are
 * 1,880 apart and the middle is not halfway: 220 from it to the user, 1,660 to the giant (its table default_placement).
 * What it puts there by absolute places (cups, a lock, a head that flies) is one scene with the effects and the camera of
 * that shot: all of it is scaled evenly about the middle, so that the two's distance is ours. */
static f32 dm_home(u8* st) { return SW(st, DX_W_TSIZE) == 62 ? 1880.0f : 440.0f; }
static f32 dm_scene(u8* st)
{
    f32 u = dm_field(st);
    return u <= 0.0f ? SF(st, DX_W_UG) : u * (1400.0f / dm_home(st));
}
/* Where the points of a body are, in shares of its height: up, and ahead (to where it faces). Sword's bodies carry them as
 * locators; the shares are the middle of all 708 of them (EffMouth01, EffOverHead01, EffFront01, EffHeadCenter01, EffEye01,
 * EffHand01), and the numbers go by what the scripts do with them: 5 the front of the body, where a hit lands (30 and 31 the
 * same place, but it does not go along with the motion), 15 the body's middle (32 as well: Topsy-Turvy turns about it),
 * 4 over the head, 2 and 8 the mouth, 6 the head, 7 the eyes, 11 and 12 the hands, 13 a foot, 16 and 34 the ground.
 * (Mouth, head and eyes a little higher than that middle, as host/move_motion.inc has them: many of the 708 go on four
 * legs or on none, and the tall ones are the ones to look right on.) */
static void dm_point_shares(u32 point, f32* up, f32* ahead)
{
    static const f32 T[17][2] = { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 0.7f, 0.29f }, { 0.5f, 0.0f }, { 0.9f, 0.1f }, { 0.5f, 0.28f },
        { 0.7f, 0.07f }, { 0.8f, 0.22f }, { 0.75f, 0.29f }, { 0.5f, 0.0f }, { 0.5f, 0.0f }, { 0.5f, 0.0f }, { 0.5f, 0.0f },
        { 0.05f, 0.0f }, { 0.5f, 0.0f }, { 0.5f, 0.0f }, { 0.0f, 0.0f } };
    if (point < 17) { *up = T[point][0]; *ahead = T[point][1]; return; }
    *up = point == 34 ? 0.0f : 0.5f;
    *ahead = point == 32 ? 0.0f : 0.28f;
}
/* centimetres of the script: near a body by its own size, what is more than 250 by the field's */
static f32 dm_reach_out(f32 d, f32 own, f32 field)
{
    f32 e = d < 0.0f ? -d : d, r;
    if (field <= 0.0f || e <= 250.0f) return d * own;
    r = 250.0f * own + (e - 250.0f) * field;
    return d < 0.0f ? -r : r;
}
/* The same ahead, toward the other one: ours are true to size and stand farther apart than the script's two. Near either by
 * the size of the two, what is longer here lies between them (as host/move_motion.inc has it, mvpose_lane): a thing that
 * the script lets begin at the other Pokemon begins there. */
static f32 dm_lane(f32 z, f32 own, f32 field, f32 home)
{
    const f32 gap = 1400.0f * field, last = home - 130.0f, there = gap - 130.0f * own;
    f32 more, u;
    if (z <= 0.0f || gap <= home * own) return dm_reach_out(z, own, field);
    if (z >= home) return gap + (z - home) * field;
    if (z >= last) return there + (z - last) * own;
    more = there - own * last; u = z / last;
    return own * z + more * u * u;
}
/* a point given by who (0 the user, 1 its target), a point id and an offset in that who's frame, Sword units */
static void dm_who_point(u8* st, u32 ri, u32 who, u32 point, const f32* off, f32* out)
{
    f32 org[3], ax[3][3], h, u = dm_unit(st, ri, who);
    u32 k;
    if (dx_max_script(st)) {        /* (where its particles have that point) */
        DxWork* w = dx_w();
        const s32 f = w ? w->run[ri].frame : 0;
        dxq_point(st, who ? 1 : 0, point, f, f - 1, f, off, u, out);
        return;
    }
    dx_who(st, who ? 1 : 0, org, ax, &h);
    if(point>0 && point<15) {
        extern f32 colo_move_point_offset(u32,u32,u32,u32);
        for(k=0;k<3;k++)org[k]+=colo_move_point_offset(ri,who?1:0,point,k);
    }
    for (k = 0; k < 3; k++)
        out[k] = org[k] + ax[k][1] * h * dx_point_h(point) + u * (ax[k][0] * off[0] + ax[k][1] * off[1] + ax[k][2] * off[2]);
}
/* The joint that stands for a point, as the body is this tick (host/move_points.inc). Declared only: a weak stand-in here
 * would win over the host's, because the game's image is linked by itself and asks the host for what it lacks alone. */
extern u32 colo_move_point_find(u32 run, u32 who, u32 point);
extern f32 colo_move_point_got(u32 axis);
/* Where the script's `x y z` from a point are on our field: the host's own answer for the effects (host/move_motion.inc),
 * so that a model and what bursts on it stand in one place. who 2: from the middle of the field (point 1: the giants');
 * got 0..2: the place, 3: the size of a centimetre there. */
extern u32 colo_move_set_find(u32 run, u32 who, u32 point, s32 from, s32 to, s32 f, f32 x, f32 y, f32 z, f32 unit);
extern f32 colo_move_set_got(u32 axis);
/* two against two (host/move_doubles.inc): the next of the other targets takes the first one's place while a model that the script has
 * at every target is drawn for it (after: the one before, 0 the first); and a model's place of the field there (3: 1 if it has one) */
extern u32 colo_move_model_for(u32 run, s32 group, u32 after);
extern f32 colo_move_model_at(u32 run, s32 group, u32 axis);
static u32 dm_each;      /* (whose turn it is) */
static s32 dm_whose;     /* (the object's group) */
/* the same for the placements as the script has them (dm_place): a body's own unit, its front, and its points. ru: that unit;
 * from .. to: the command's ticks (the point is taken at its first) */
static void dm_body_point(u8* st, u32 ri, u32 who, u32 point, const f32* off, s32 from, s32 to, s32 f, f32* out, f32* ru)
{
    extern f32 colo_move_point_offset(u32,u32,u32,u32);
    extern f32 colo_move_actor_set(u32,u32,u32,f32);
    f32 org[3], ax[3][3], h, uf = dm_field(st), up, ahead, u, v[3];
    u32 k, joint = point < 16 ? point : point == 30 || point == 31 || point == 33 ? 5 : 0;
    who = who ? 1 : 0;
    u = colo_move_actor_set(ri, who, 3, SF(st, DX_W_UG));   /* (its height / 120, between 1 and 3 field units) */
    if (ru) *ru = u;
    if (colo_move_set_find(ri, who, (joint == 5 ? 5 : point == 32 ? 15 : point == 34 ? 0 : point) | (dx_is_move(st) ? 0x800 : 0),   /* (0x800: from as high as it is large) */
                           from, to, f, off[0], off[1], off[2], u)) {
        for (k = 0; k < 3; k++) out[k] = colo_move_set_got(k);
        if (ru && colo_move_set_got(10) > 0.0f) *ru = colo_move_set_got(10);     /* (before a very small body: as large as our lens makes the way to it) */
        return;
    }
    dx_who(st, who, org, ax, &h);
    dm_point_shares(point, &up, &ahead);
    if (point) for (k = 0; k < 3; k++) org[k] += colo_move_point_offset(ri, who, point, k);
    if (ahead > 0.2f) {   /* (component 4: how far this very body reaches ahead, once the host tells it; now it answers a unit) */
        f32 r = colo_move_actor_set(ri, who, 4, 0.0f);
        if (r > 1.0f) ahead = r / h;
    }
    if (joint && colo_move_point_find(ri, who, joint)) {   /* its height and side are the joint's; ahead at least the body's front */
        f32 d[3], z = 0.0f;
        for (k = 0; k < 3; k++) { d[k] = colo_move_point_got(k) - org[k]; z += d[k] * ax[k][2]; }
        for (k = 0; k < 3; k++) org[k] += d[k];
        up = 0.0f;
        ahead = ahead > 0.2f && z < ahead * h ? ahead - z / h : 0.0f;
    }
    v[0] = dm_reach_out(off[0], u, uf); v[1] = dm_reach_out(off[1], u, uf); v[2] = dm_lane(off[2], u, uf, dm_home(st));
    for (k = 0; k < 3; k++)
        out[k] = org[k] + ax[k][1] * h * up + ax[k][2] * h * ahead + ax[k][0] * v[0] + ax[k][1] * v[1] + ax[k][2] * v[2];
}
static f32 dm_t(u8* ev, s32 f)
{
    s32 a = S16(ev, 0), b = S16(ev, 2);
    return b > a ? dm_ease(U8(ev, 7), (f32)(f - a) / (f32)(b - a)) : 1.0f;
}
static void dm_lerp3(f32* cur, const f32* to, f32 t, u32 mask)
{
    u32 k;
    for (k = 0; k < 3; k++) if (mask & (1u << k)) cur[k] = cur[k] + (to[k] - cur[k]) * t;
}
/* Sword's world axes in XD's: x = -ex, y = ey, z = -ez (z from the target's side to the user's) */
static void dm_world(u8* st, f32 W[3][3])
{
    u32 k;
    for (k = 0; k < 3; k++) { W[k][0] = -SF(st, DX_W_EX + k); W[k][1] = SF(st, DX_W_EY + k); W[k][2] = -SF(st, DX_W_EZ + k); }
}
static void dm_mul33(f32 a[3][3], f32 b[3][3], f32 o[3][3])
{
    f32 t[3][3];
    u32 i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) o[i][j] = t[i][j];
}
/* a place that turns the thing to face as that Pokemon does (0x81: 561's mat before its user, the one row that is not the script's) */
static u32 dm_faces(u32 mode) { return (mode & 0x80) && ((mode & 4) || mode == 0x81); }
/* A turn without the relative flag counts in the world's axes (as an effect's c105): the way the thing faced till then becomes a part of
 * the turn that it leaves (all turns begin with the one about y). The user's own is half a turn, never minus half a turn. */
static void dm_level(DmState* S, f32 W[3][3])
{
    f32 x = 0.0f, z = 0.0f, ax, az, q, r;
    u32 k, j;
    for (k = 0; k < 3; k++) { x += S->ax[k][2] * W[k][0]; z += S->ax[k][2] * W[k][2]; }
    ax = x < 0.0f ? -x : x; az = z < 0.0f ? -z : z;
    if (ax + az < 1e-6f || (ax < 1e-5f && z > 0.0f)) return;
    q = ax < az ? ax / az : az / ax;
    r = q * (1.0f + q * q * (-0.327622764f + q * q * (0.15931422f - 0.0464964749f * q * q)));      /* (the arc tangent up to 1) */
    if (ax > az) r = 0.25f * DX_TAU - r;
    if (z < 0.0f) r = 0.5f * DX_TAU - r;
    r *= 57.29578f;
    S->rot[1] += x < 0.0f && r < 179.9f ? -r : r;
    for (k = 0; k < 3; k++) for (j = 0; j < 3; j++) S->ax[k][j] = W[k][j];
}
/* The placement commands as the script has them (mode bit 0x80), of the ordinary moves:
 *  c125 who point xyz percent reach: the object goes that share of the way to the point, only along the axes in its mask;
 *       bit 4 of the mode: it turns to face as the who does (z = that way), else it keeps the way it faced (at first the move world's);
 *       reach: dm_span
 *  c126 who xyz: a ground place (who 2: the middle of the field; 3: the world's origin, which is the same place: the
 *       scripts mirror their absolute places between side 1 and side 2, the user on +z, the target on -z); dm_scene
 *  c130 who point yaw: its +z looks at that point (level, or in 3D), and a turn about y
 *  c136 who xyz: the who's axes and a turn      c141 distance x y: in front of the camera, facing it */
static f32 dm_reach;     /* (how far the object's model goes to the side, in its own centimetres: dm_wide) */
static f32 dm_wide(u32 ri, u8* md)
{
    static struct { u32 id[8]; f32 wide; } was[4];
    static u32 next;
    u32 i, k, n;
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 8 && was[i].id[k] == U32(md, 4 * k); k++) {}     /* (by its name) */
        if (k == 8) return was[i].wide;
    }
    {
        u8 *low = (u8*)SW(dm_stage(ri), DM_BASE) + U32(md, 0x30), *pos = low + U32(low, 0x00);
        f32 most = 0.0f, x;
        n = (U32(low, 0x04) - U32(low, 0x00)) / 12;
        for (i = 0; i < n; i++) { x = F32(pos + 12 * i, 0); if (x < 0.0f) x = -x; if (x > most) most = x; }
        i = next++ & 3u; was[i].wide = most;
        for (k = 0; k < 8; k++) was[i].id[k] = U32(md, 4 * k);
        return most;
    }
}
/* A club in a Pokemon's hand (mode bit 6 of a c125 at a hand; Ivy Cudgel with a mask on, where the script has the club on its owner
 * and only the light of it as a thing of its own): it goes where the hand goes, square to the arm as a stick in a fist, and does
 * not dip into the ground; Ogerpon, whose rig says how its cudgel lies in its hand, has it so. Its size is the body's own. */
static void dm_hold(u8* st, u32 ri, u32 who, u32 point, f32 grip, DmState* S)
{
    extern f32 colo_move_actor_set(u32,u32,u32,f32);
    f32 org[3], ax[3][3], way[3] = { 0.0f, 0.0f, 0.0f }, x[3], y[3], z[3], h;
    const u32 found = colo_move_point_find(ri, who, point | 0x1000);
    u32 j, k;
    dx_who(st, who, org, ax, &h);
    for (k = 0; k < 3; k++) S->base[k] = found ? colo_move_point_got(k) : org[k] + 0.45f * h * ax[k][1];
    if (found) for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) way[j] += ax[k][j] * colo_move_point_got(3 + k);
    if (!found || colo_move_point_got(6) <= 0.0f) {
        h = way[1]; way[1] = way[2]; way[2] = -h;     /* (a quarter turn about its side: hanging down it points ahead, stretched ahead up) */
        if (way[1] < -0.3f) way[1] = -0.3f;
    }
    if (dx_dot(way, way) < 0.25f) { way[0] = way[2] = 0.0f; way[1] = 1.0f; }
    for (k = 0; k < 3; k++) { y[k] = ax[k][0] * way[0] + ax[k][1] * way[1] + ax[k][2] * way[2]; x[k] = ax[k][way[0] * way[0] > 0.8f ? 2 : 0]; }
    dx_unit(y);
    dx_cross(x, y, z); dx_unit(z); dx_cross(y, z, x);
    for (k = 0; k < 3; k++) { S->ax[k][0] = x[k]; S->ax[k][1] = y[k]; S->ax[k][2] = z[k]; }
    S->unit = colo_move_actor_set(ri, who, 3, SF(st, DX_W_UG));
    S->held = 1; S->grip = grip; S->at = (u8)who;
    S->span = 0.0f; S->hung = 0; S->aim = 0;
}
/* The moves of horns (dmxplaces.inc): Megahorn's bare locator, on which its light hangs, lies on the user's horn. That light is 85 cm long and has its foot 62.8 behind the locator once it has swung
 * down: so its foot stands on the horn's, it looks along it, and it is as large as goes about it, but no less than 0.3 of the script's size. */
static u32 dm_horned(u8* st, u32 ri, u32 point, DmState* S)
{
    extern f32 colo_move_actor_set(u32,u32,u32,f32);
    const u32 was = dm_cur_ri;
    const f32 least = 0.3f * colo_move_actor_set(ri, 0, 3, SF(st, DX_W_UG));
    f32 x[3], y[3], z[3];
    const DxqHorn* q;
    u32 k;
    dm_cur_ri = ri;
    q = dxq_horn(DX_SETS, point, 74);                   /* (74: it flies) */
    dm_cur_ri = was;
    if (!q) return 0;
    S->unit = q->light / 85.0f;
    if (S->unit < least) S->unit = least;
    for (k = 0; k < 3; k++) {
        z[k] = q->way[k]; y[k] = dx_abs(q->way[1]) > 0.95f ? -SF(st, DX_W_EZ + k) : k == 1 ? 1.0f : 0.0f;
        S->base[k] = q->foot[k] + 62.8f * S->unit * z[k];
        dxq_by[k] = S->base[k] - q->put[k] - 62.8f * S->unit * q->led[k];
    }
    dx_cross(y, z, x); dx_unit(x); dx_cross(z, x, y);
    for (k = 0; k < 3; k++) { S->ax[k][0] = x[k]; S->ax[k][1] = y[k]; S->ax[k][2] = z[k]; }
    S->own = 1.0f; S->level = S->hung = S->aim = 0; S->span = S->low = 0.0f; S->at = 0;
    return 1;
}
static f32 dm_lens(const DxRun* run) { return run->lens > 0.0f ? run->lens : 1.0f; }   /* our lens over the script's (dmxshots.inc) */
static s32 dm_until;     /* (a bare locator, put once: the tick of the script's next word about where it is; 0: another thing) */
static void dm_place(u8* st, u32 ri, u8* ev, s32 f, f32 W[3][3], DmState* S)
{
    s32 ea = S16(ev, 0), eb = S16(ev, 2);
    u32 cmd = U16(ev, 4), mode = U8(ev, 8), mask = U8(ev, 9) & 7, who = U8(ev, 0x0A), point = U8(ev, 0x0B), j, k;
    f32 v[5], to[3], ax[3][3], h, t = eb > ea ? dm_t(ev, f) : 1.0f, zero[3] = { 0.0f, 0.0f, 0.0f };
    u32 hung = 0;
    for (k = 0; k < 5; k++) v[k] = F32(ev, 0x0C + 4 * k);
    if (dm_each && who < 2) who = 1;
    if (cmd == 125 && colo_move_model_at(ri, dm_whose, 3) > 0.0f) {
        cmd = 126; who = 2; mask = 7; hung = 1;
        for (k = 0; k < 3; k++) v[k] = colo_move_model_at(ri, dm_whose, k);
    }
    if (cmd == 125 && (mode & 0x40)) { dm_hold(st, ri, who ? 1 : 0, point, v[1], S); return; }
    if (cmd == 125 && !who && dm_reach <= 0.0f && dx_prefix(dm_key(ri), "move-224") && dm_horned(st, ri, point, S)) return;
    if (cmd == 125 || cmd == 126) S->hung = 0;
    if (cmd == 125 || cmd == 126) {
        f32 u = 0.0f;
        if (cmd == 126 && who >= 2) {
            u = dm_scene(st);
            if (SW(st, DX_W_TSIZE) == 62 && dx_is_move(st) && dm_reach * S->scale[0] > 1000.0f) {
                /* The scene's own ground and sky (Earthquake: 20 m to every side, the arena is away). It was made for two that stand 440
                 * apart: before a giant too it holds them both and our eye. */
                u = dm_field(st) * 1400.0f / 440.0f;
                for (k = 0; k < 3; k++) {
                    to[k] = 0.5f * (SF(st, DX_W_FEET + k) + SF(st, DX_W_TFEET + k));
                    for (j = 0; j < 3; j++) to[k] += u * W[k][j] * v[j];
                }
            } else if (colo_move_set_find(ri, 2, SW(st, DX_W_TSIZE) == 62, ea, eb, f, v[0], v[1], v[2], u)) {
                for (k = 0; k < 3; k++) to[k] = colo_move_set_got(k);
                if (colo_move_set_got(3) > 0.0f) u = colo_move_set_got(3);
                if (hung) {        /* (as high over the heads and as large as it is over its user with two on the field) */
                    extern f32 colo_move_actor_set(u32,u32,u32,f32);
                    u = colo_move_actor_set(ri, 0, 3, SF(st, DX_W_UG));
                    to[1] = SF(st, DX_W_FEET + 1) + v[1] * u;
                }
            } else for (k = 0; k < 3; k++) {
                const f32 own = 1.0f - 220.0f / dm_home(st);   /* (the user's share of the middle: a half, before a giant more) */
                to[k] = own * SF(st, DX_W_FEET + k) + (1.0f - own) * SF(st, DX_W_TFEET + k);
                for (j = 0; j < 3; j++) to[k] += u * W[k][j] * v[j];
            }
        } else if (cmd == 126 && colo_move_set_find(ri, 3 + who, SW(st, DX_W_TSIZE) == 62, ea, eb, f, v[0], v[1], v[2], u)) {
            /* (two against two: the middle of that one's side) */
            for (k = 0; k < 3; k++) to[k] = colo_move_set_got(k);
            u = colo_move_set_got(3);
        } else {
            /* Put once at the user's mouth, eyes, hands or head it goes along with that joint, as a set of particles put there does
             * (host/move_motion.inc, mvset_led): on it hang the light that gathers and the shot (Flash Cannon, Barrage). */
            const u32 led = cmd == 125 && !who && ea == eb && dm_until > ea && dxq_hand(point, v);
            if (led) colo_move_set_limb(dm_until);
            dm_body_point(st, ri, who, cmd == 125 ? point : 0, v, ea, eb, f, to, &u);
            for (k = 0; k < 3; k++) dxq_by[k] = led ? colo_move_set_got(7 + k) : 0.0f;
            dxq_by[3] = led ? colo_move_set_got(5) : 0.0f;
            if (cmd == 125 && !who && point == 2 && dm_reach > 0.0f && dx_prefix(dm_key(ri), "move-30") && !dm_key(ri)[7]) {   /* (Horn Attack's is born at the tip) */
                const u32 was = dm_cur_ri;
                const DxqHorn* q;
                dm_cur_ri = ri; q = dxq_horn(DX_SETS, point, ea); dm_cur_ri = was;
                if (q) for (k = 0; k < 3; k++) to[k] = q->foot[k] + q->len * q->way[k];
            }
        }
        S->span = cmd == 125 ? v[4] : 0.0f;
        S->at = (u8)(cmd == 125 && who);
        S->low = 0.0f;
        if (cmd == 126 && who >= 2 && !hung && dx_is_move(st) && dm_reach * S->scale[0] > 1000.0f) {
            /* It holds both, so it is as broad as our lane is long; but its waves are waves about their feet: at that measure
             * Earthquake's floor, 10 cm high in the script, stood at a Pikachu's chin. They go by the smaller of the two, before a
             * giant by the giant: the sky is one model with the ground, and by a Pikachu's measure it hung below the giant's head and
             * before our eye (a black picture to the end of the move). */
            extern f32 colo_move_actor_set(u32,u32,u32,f32);
            const f32 one = colo_move_actor_set(ri, 0, 3, u), two = colo_move_actor_set(ri, 1, 3, u), small = one < two && SW(st, DX_W_TSIZE) != 62 ? one : two;
            if (u > 0.0f && small > 0.0f && small < u) S->low = small / u;
        }
        t *= v[3];
        for (j = 0; j < 3; j++) {
            f32 d = 0.0f;
            if (!(mask & (1u << j))) continue;
            for (k = 0; k < 3; k++) d += W[k][j] * (to[k] - S->base[k]);
            for (k = 0; k < 3; k++) S->base[k] += W[k][j] * d * t;
        }
        S->unit += (u - S->unit) * dx_clamp01(t);
        S->own += ((cmd == 125 && !who ? 1.0f : 0.0f) - S->own) * dx_clamp01(t);
        /* Its third flag (word 8): it turns to face as that Pokemon does; without it the thing keeps the way it faces, as an effect's c99.
         * Proof: rows for both sides at once turn by 30 or 90 degrees from there (ew134 ew143 ew147 ew174 ew208), and Solar Beam's goes
         * down by 40 toward its target from either side. */
        if (cmd == 125 && dm_faces(mode) && !S->level) dx_who(st, who ? 1 : 0, to, S->ax, &h);
    } else if (cmd == 130) {
        dm_body_point(st, ri, who, point, zero, ea, eb, f, S->look, 0);
        S->turn[0] = S->turn[2] = 0.0f; S->turn[1] = v[0];
        S->aim = (u8)((mode & 1) ? 2 : 1);
    } else if (cmd == 136) {
        dx_who(st, who ? 1 : 0, to, S->ax, &h);
        for (k = 0; k < 3; k++) S->turn[k] = v[k];
        S->aim = 0;
    } else if (cmd == 141) {
        DxWork* w = dx_w();
        DxRun* run = w ? &w->run[ri] : 0;
        f32 u = SF(st, DX_W_UG), d = v[0] * u, near, side;
        (void)ax;
        if (!run || !run->have_view) return;
        side = dx_beside(run, v[1], v[0]);
        /* Sword's camera sees things 20 units (an arm's length) in front of it; XD's cuts them off. Farther and larger
         * by the same share is the same picture. (Drawn at its depth by our lens over the script's: dm_draw_object) */
        near = 12.0f / dm_lens(run);
        if (d > 0.0f && d < near) { u *= near / d; d = near; }
        for (k = 0; k < 3; k++) {
            S->base[k] = run->campos[k] + d * run->camfwd[k] + u * (side * run->camright[k] + v[2] * run->camup[k]);
            S->ax[k][0] = run->camright[k]; S->ax[k][1] = run->camup[k]; S->ax[k][2] = -run->camfwd[k];
        }
        S->unit = u; S->own = 0.0f;
        S->aim = 0;
        S->hung = 1;
    }
}
/* The things of a Max Move stand where its script puts them, and by the same rules as its particles: their commands (c124 to c155)
 * are the particles' own (c98 to c118) with other numbers. A file that knows them has one entry for each thing in the key's
 * placement list, after those of the particles: its name begins with '@', its byte 0x37 is 1 (no particles), its group and its
 * first tick are the object's. Found: S->m is its matrix (dmxplaces.inc: places, glides, arcs, turns, aims, sizes, the camera).
 * Not found (older files): the rows in the object's events, as before. */
static s32 dm_listed(u32 ri, u8* ob, s32 f, DmState* S)
{
    static DxSet own;
    u8 *st = dx_stage(ri), *place = (u8*)SW(st, DX_W_PLACE), *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *ents;
    DxWork* w = dx_w();
    const u32 was = dm_cur_ri, tsize = SW(st, DX_W_TSIZE);
    u32 n, i, k;
    if (!w || !place || !pbase || !dxq_on(st) || dx_is_move(st)) return 0;
    n = U32(place, 0x20); ents = pbase + U32(place, 0x24);
    for (i = 0; i < n; i++) {
        u8* e = ents + 0x50 * i;
        if (U8(e, 0x37) != 1 || e[0] != '@' || S16(e, 0x3A) != S16(ob, 0) || S16(e, 0x30) != S16(ob, 4) || (U8(e, 0x36) && U8(e, 0x36) != tsize)) continue;
        for (k = 0; k < sizeof own; k++) ((u8*)&own)[k] = 0;
        own.entry = (u16)i;
        dm_cur_ri = ri;
        dx_set_matrix(&w->run[ri], st, pbase, e, &own, f < S16(ob, 4) ? S16(ob, 4) : f, S->m);
        dm_cur_ri = was;
        S->unit = own.unit; S->hung = own.hung;
        return 1;
    }
    return 0;
}
/* A ring round a body (Bind's) has a body of middling size inside it in the script. Ours are of every girth, and the joint that it hangs on
 * lies far back in a shell: where the ring is narrower than the body is there, it takes that body's own middle and goes round
 * all of it (host/move_motion.inc, mvpose_round: 0 where nothing is known). Wide enough, it stays as the script has it. */
static void dm_round(u32 ri, DmState* S)
{
    extern f32 colo_move_actor_set(u32,u32,u32,f32);
    const f32 need = colo_move_actor_set(ri, S->at, 16, 0.0f), have = S->round * S->unit;
    if (have <= 0.0f || need <= have) return;
    S->scale[0] *= need / have; S->scale[2] *= need / have;
    S->base[0] = colo_move_actor_set(ri, S->at, 17, S->base[0]);
    S->base[2] = colo_move_actor_set(ri, S->at, 18, S->base[2]);
}
/* 1 if the script puts something that is drawn at the same point in the same tick (Soft-Boiled's egg): the locator for its light stays with it */
static u32 dm_shown_at(u32 ri, u8* ev)
{
    u8 *key = dm_key(ri), *base = (u8*)SW(dm_stage(ri), DM_BASE);
    const u32 n = key ? U32(key, 0x20) : 0;
    u32 i, k;
    for (i = 0; i < n && i < DM_MAXOBJ; i++) {
        u8 *o = dm_obj(ri, i), *q = base + U32(o, 0x0C);
        if (S16(o, 2) < 0) continue;
        for (k = 0; k < U16(o, 0x0A); k++, q += 0x20)
            if (U16(q, 4) == 125 && S16(q, 0) == S16(ev, 0) && U8(q, 0x0A) == U8(ev, 0x0A) && U8(q, 0x0B) == U8(ev, 0x0B)) return 1;
    }
    return 0;
}
static void dm_state(u32 ri, u8* ob, s32 f, DmState* S)
{
    u8* st = dx_stage(ri);
    u8* stg = dm_stage(ri);
    u8* base = (u8*)SW(stg, DM_BASE);
    s32 a = S16(ob, 4), b = S16(ob, 6), mi = S16(ob, 2);
    u32 n = U16(ob, 0x0A), i, k, tsize = SW(st, DX_W_TSIZE);
    u8* evs = base + U32(ob, 0x0C);
    f32 zero[3] = { 0.0f, 0.0f, 0.0f }, W[3][3], arc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    dm_world(st, W);
    dm_whose = S16(ob, 0);
    dm_reach = mi >= 0 ? dm_wide(ri, dm_model(ri, mi)) : 0.0f;
    S->aim = 0;
    S->hung = 0;
    S->level = 0;
    S->span = 0.0f;
    S->cut = mi >= 0 && tsize == 62 && dx_is_move(st) ? dm_cut_end(dm_model(ri, mi)) : 0.0f;
    S->round = S->low = 0.0f; S->at = 0;
    S->held = 0; S->grip = 0.0f; S->own = 0.0f;
    for (i = 0; i < 4; i++) dxq_by[i] = 0.0f;
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) { S->ax[i][k] = W[i][k]; S->turn[k] = 0.0f; S->look[k] = 0.0f; }
    S->alive = (u8)(f >= a && f <= b && !(U8(ob, 8) && U8(ob, 8) != tsize));
    S->vis = 1;
    S->nmat = 0;
    for (k = 0; k < 3; k++) { S->pos[k] = 0.0f; S->scale[k] = 1.0f; S->rot[k] = 0.0f; S->rot2[k] = 0.0f; S->shake[k] = 0.0f; }
    dm_who_point(st, ri, 1, 0, zero, S->base);   /* (no c125: the target's feet: Sword's move world has its origin there) */
    S->unit = dm_unit(st, ri, 1);
    if (mi >= 0) {   /* the materials' own values */
        u8* md = dm_model(ri, mi);
        u8* low = base + U32(md, 0x30);
        u32 nm = U32(low, 0x20);
        u8* mats = low + U32(low, 0x18);
        S->nmat = (u8)(nm < 8 ? nm : 8);
        for (i = 0; i < S->nmat; i++) {
            u8* m = mats + 0x80 * i;
            for (k = 0; k < 3; k++) { S->mat[i][k] = F32(m, 4 * k); S->mat[i][3 + k] = F32(m, 0x18 + 4 * k); }
            S->mat[i][6] = F32(m, 0x28); S->mat[i][7] = F32(m, 0x24);
        }
    }
    S->frame = 0.0f;
    S->listed = (u8)dm_listed(ri, ob, f, S);
    if (!S->alive) return;
    {   /* its motion */
        f32 sp = F32(ob, 0x10);
        S->frame = (f32)(f - S16(ob, 0x14)) * (sp > 0.0f ? sp : 1.0f);
        if (S->frame < 0.0f) S->frame = 0.0f;
    }
    for (i = 0; i < n; i++) {
        u8* ev = evs + 0x20 * i;
        s32 ea = S16(ev, 0), eb = S16(ev, 2);
        u32 cmd = U16(ev, 4), mode = U8(ev, 8), mask = U8(ev, 9) & 7;
        f32 v[5], t;
        if (ea > f) break;
        if (U8(ev, 6) && U8(ev, 6) != tsize) continue;
        for (k = 0; k < 5; k++) v[k] = F32(ev, 0x0C + 4 * k);
        if (S->listed && cmd != 134 && cmd != 144 && cmd != 145) continue;     /* (its place has been found) */
        if ((mode & 0x80) && cmd != 155) {
            dm_until = dm_reach > 0.0f || !dx_is_move(st) || dm_shown_at(ri, ev) ? 0 : b;
            for (k = i + 1; k < n && dm_until; k++) {
                u8* q = evs + 0x20 * k;
                const u32 c = U16(q, 4);
                if ((c != 125 && c != 126 && c != 141) || (U8(q, 6) && U8(q, 6) != tsize)) continue;
                if (S16(q, 0) < dm_until) dm_until = S16(q, 0);
                break;
            }
            dm_place(st, ri, ev, f, W, S);
            continue;
        }
        t = dm_t(ev, f);
        if (!mask) mask = 7;
        switch (cmd) {
        case 125: {   /* its anchor: a point of the user or the target, glided to over the span */
            f32 to[3], u = dm_unit(st, ri, U8(ev, 0x0A));
            if (S->held) { S->held = 0; for (k = 0; k < 9; k++) S->ax[k / 3][k % 3] = W[k / 3][k % 3]; }   /* (out of the hand) */
            dm_who_point(st, ri, U8(ev, 0x0A), U8(ev, 0x0B), v, to);
            dm_lerp3(S->base, to, eb > ea ? t : 1.0f, 7);
            S->unit += (u - S->unit) * (eb > ea ? t : 1.0f);
            break;
        }
        case 141: {   /* round the user: radius, height, angle (a guess) */
            f32 to[3], off[3], an = v[2] * 0.017453293f;
            off[0] = v[0] * dx_sin(an); off[1] = v[1]; off[2] = v[0] * dx_cos(an);
            dm_who_point(st, ri, 0, 0, off, to);
            dm_lerp3(S->base, to, eb > ea ? t : 1.0f, 7);
            S->unit += (dm_unit(st, ri, 0) - S->unit) * (eb > ea ? t : 1.0f);
            break;
        }
        case 124: {
            f32 to[3];
            /* Absolute field points for ordinary props, including the arc
             * in Mind Blown. Preserve the target's feet as the origin and
             * map the source field to the combatants' actual separation. */
            if (mode == 2 && SW(stg, DM_UNITMODE) == 1) {
                u8* key = dm_key(ri);
                if (dx_ordinary_key(key)) {
                    f32 x = SF(st,DX_W_FEET)-SF(st,DX_W_TFEET);
                    f32 z = SF(st,DX_W_FEET+2)-SF(st,DX_W_TFEET+2);
                    dm_who_point(st,ri,1,0,zero,S->base);
                    S->unit = x*x+z*z>1.f ? dx_sqrt(x*x+z*z)/1400.f : SF(st,DX_W_UG);
                }
            }
            for (k = 0; k < 3; k++) to[k] = mode == 1 ? S->pos[k] + v[k] : v[k];
            dm_lerp3(S->pos, to, t, mask);
            break;
        }
        case 128: {
            f32 to[3];
            for (k = 0; k < 3; k++) to[k] = mode == 1 ? S->scale[k] * v[k] : v[k];
            dm_lerp3(S->scale, to, t, 7);
            if (v[3] > 1.0f) S->round = v[3];
            break;
        }
        case 129: case 132: {
            f32* r = cmd == 129 ? S->rot : S->rot2;
            f32 to[3];
            if (cmd == 129 && mode != 1 && !S->hung && !S->aim && !S->level) {
                u32 j;        /* (a tick's turns stand before its places in the file, in the script after them) */
                for (j = i + 1; j < n && S16(evs + 0x20 * j, 0) == ea; j++) {
                    u8* p = evs + 0x20 * j;
                    f32 at[3], h;
                    if (U16(p, 4) == 125 && dm_faces(U8(p, 8)) && !(U8(p, 6) && U8(p, 6) != tsize))
                        dx_who(st, U8(p, 0x0A) || dm_each ? 1 : 0, at, S->ax, &h);
                }
                dm_level(S, W);
                S->level = 1;
            }
            for (k = 0; k < 3; k++) to[k] = mode == 1 ? r[k] + v[k] : v[k];
            dm_lerp3(r, to, t, 7);
            break;
        }
        case 155: {   /* a shake over its span (a guess): type 1 amplitudes x y z; type 0 the first value on every axis */
            if (mode & 0x80) {
                /* An arc beside its way, as c118 of the particle sets (dmxplaces.inc): lerp(a, b) * sin(turns p..q), along
                 * x, y or z (mode's low bits), and it stays where that ends. Proof: the wheel of Steel Roller, 131 cm in
                 * radius, falls from 450 cm (a quarter turn) to 450 sin(.45 turns) - 5 = 134 and rolls on from there. */
                const f32 q = eb > ea ? dx_clamp01((f32)(f - ea) / (f32)(eb - ea)) : 1.0f;
                arc[mode & 3] = (v[0] + (v[1] - v[0]) * q) * dx_sin(DX_TAU * (v[2] + (v[3] - v[2]) * q));
                break;
            }
            if (f <= eb) {
                f32 fade = 1.0f - (eb > ea ? (f32)(f - ea) / (f32)(eb - ea) : 1.0f) * 0.5f;
                f32 amp[3];
                if (mode == 1) { amp[0] = v[0]; amp[1] = v[1]; amp[2] = v[2]; }
                else { amp[0] = amp[1] = amp[2] = v[0]; }
                S->shake[0] += amp[0] * fade * dx_sin((f32)f * 2.3f);
                S->shake[1] += amp[1] * fade * dx_sin((f32)f * 3.1f + 1.0f);
                S->shake[2] += amp[2] * fade * dx_sin((f32)f * 2.7f + 2.0f);
            }
            break;
        }
        case 134: S->vis = U8(ev, 0x0A) ? 1 : 0; break;
        case 150: if (ea == f) {} break;
        case 144: case 145: {
            u32 m = U8(ev, 0x0A), p = U8(ev, 0x0B);
            f32 tt = eb > ea ? dx_clamp01((f32)(f - ea) / (f32)(eb - ea)) : 1.0f;
            if (m >= S->nmat) break;
            if (p == 1) { for (k = 0; k < 3; k++) S->mat[m][3 + k] += (v[k] - S->mat[m][3 + k]) * tt; }
            else if (p == 2) S->mat[m][6] += (v[0] - S->mat[m][6]) * tt;
            else if (p == 3) S->mat[m][7] += (v[0] - S->mat[m][7]) * tt;
            else if (p == 4 || p == 5) { for (k = 0; k < 3; k++) S->mat[m][k] += (v[k] - S->mat[m][k]) * tt; }
            break;
        }
        default: break;
        }
    }
    for (k = 0; k < 3; k++) S->base[k] += S->unit * (arc[0] * S->ax[k][0] + arc[1] * S->ax[k][1] + arc[2] * S->ax[k][2]);
    if (S->round > 0.0f && dx_is_move(st)) dm_round(ri, S);
}
/* the turns of a script, in degrees: about z first, then x, then y (R = Ry Rx Rz). Proof: scripts that write the same turn once for
 * each side of the field, which lie half a turn about y apart: ew781 (0,0,20) and (180,0,-160), ew413 (90,0,0) and (90,180,0),
 * (-25,0,5) and (-25,180,5). Of the six orders this is the only one that makes all three pairs the same picture; ew529's drill
 * then spins about its own axis and ew401's water tail sweeps over the floor. Max Moves keep the order they were made with. */
static void dm_turned(u8* st, const f32* deg, f32 r[3][3])
{
    const f32 x = deg[0] * 0.017453293f, y = deg[1] * 0.017453293f, z = deg[2] * 0.017453293f;
    f32 cx, sx, cy, sy, cz, sz;
    if (!dx_is_move(st)) { dx_euler(x, y, z, r); return; }      /* (4, as it stood here, is the host's own number for them) */
    cx = dx_cos(x); sx = dx_sin(x); cy = dx_cos(y); sy = dx_sin(y); cz = dx_cos(z); sz = dx_sin(z);
    r[0][0] = cy * cz + sy * sx * sz; r[0][1] = sy * sx * cz - cy * sz; r[0][2] = sy * cx;
    r[1][0] = cx * sz;                r[1][1] = cx * cz;                r[1][2] = -sx;
    r[2][0] = cy * sx * sz - sy * cz; r[2][1] = sy * sz + cy * sx * cz; r[2][2] = cy * cx;
}
/* the object's matrix (its model's units to XD's world): its anchor, its axes (Sword's world turned to the user's frame,
 * the who's, the camera's, or looking at a point), its turns, its scale, its unit */
static void dm_matrix(u32 ri, DmState* S, f32 m[3][4])
{
    f32 ug = S->unit, R[3][3], Q[3][3], W[3][3], X[3][3];
    const f32 flat = S->low > 0.0f ? S->low : 1.0f;      /* (Earthquake's ground is laid 2 cm above the floor: by the measure of its waves, too) */
    u32 a, b;
    if (S->listed) { for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) m[a][b] = S->m[a][b]; return; }
    dm_world(dx_stage(ri), W);
    for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) X[a][b] = S->ax[a][b];
    for (a = 0; a < 3; a++)
        m[a][3] = S->base[a] + ug * (W[a][0] * (S->pos[0] + S->shake[0]) + W[a][1] * (S->pos[1] + S->shake[1]) * flat +
                                    W[a][2] * (S->pos[2] + S->shake[2]));
    if (S->aim) {   /* +z looks at a point (from where the object is now) */
        f32 z[3], x[3], y[3], up[3] = { 0.0f, 1.0f, 0.0f };
        for (a = 0; a < 3; a++) z[a] = S->look[a] - m[a][3];
        if (S->aim == 1) z[1] = 0.0f;
        dx_cross(up, z, x);
        if (dx_dot(x, x) > 1e-4f * ug * ug) {
            dx_unit(z); dx_unit(x); dx_cross(z, x, y);
            for (a = 0; a < 3; a++) { X[a][0] = x[a]; X[a][1] = y[a]; X[a][2] = z[a]; }
        }
    }
    if (S->held) {   /* (as the hand has it: none of its own turns) */
        for (a = 0; a < 3; a++) {
            m[a][3] -= ug * S->scale[1] * S->grip * X[a][1];
            for (b = 0; b < 3; b++) m[a][b] = X[a][b] * S->scale[b] * ug;
        }
        return;
    }
    dm_turned(dx_stage(ri), S->turn, Q);
    dm_mul33(X, Q, X);
    dm_turned(dx_stage(ri), S->rot, R);
    dm_turned(dx_stage(ri), S->rot2, Q);
    dm_mul33(R, Q, R);
    dm_mul33(X, R, R);
    for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) m[a][b] = R[a][b] * S->scale[b] * ug * (b == 1 ? flat : 1.0f);
}
/* a bone's matrix at the object's motion frame (between two baked frames) */
static void dm_bone(u8* low, u32 nb, u32 nf, f32 frame, u32 bone, f32 out[3][4])
{
    u8* an = low + U32(low, 0x0C);
    s32 k0 = (s32)frame;
    f32 t = frame - (f32)k0;
    u32 i;
    if (k0 >= (s32)nf - 1) { k0 = (s32)nf - 1; t = 0.0f; }
    {
        u8* r0 = an + 48 * (nb * (u32)k0 + bone);
        u8* r1 = t > 0.0f ? an + 48 * (nb * (u32)(k0 + 1) + bone) : r0;
        for (i = 0; i < 12; i++) out[i / 4][i % 4] = F32(r0, 4 * i) + (F32(r1, 4 * i) - F32(r0, 4 * i)) * t;
    }
}

/* is any object of the run still to come or alive (the run is not done) */
static u32 dm_busy(u32 ri, s32 f)
{
    u8* k = dm_key(ri);
    u8* st = dx_stage(ri);
    u32 i, n;
    if (!k) return 0;
    /* For ordinary moves the host releases the key at its exact authored
     * end. Never freeze the screen and tint tracks on the last particle. */
    if (dx_ordinary_key(k)) return 1;
    n = U32(k, 0x20);
    for (i = 0; i < n && i < DM_MAXOBJ; i++) {
        u8* ob = dm_obj(ri, i);
        if (U8(ob, 8) && U8(ob, 8) != SW(st, DX_W_TSIZE)) continue;
        if (S16(ob, 2) >= 0 && S16(ob, 6) >= f) return 1;
    }
    return 0;
}

/* a particle set placed on a model's group: its object's place (its 'locator' joint when its model has one) */
static s32 dm_group_pose(u32 ri, u32 group, s32 f, DxPose* o)
{
    u8* k = dm_key(ri);
    u32 i, n, a, b;
    if (!k) return 0;
    n = U32(k, 0x20);
    for (i = 0; i < n && i < DM_MAXOBJ; i++) {
        u8* ob = dm_obj(ri, i);
        DmState S;
        f32 m[3][4];
        if ((u32)(s32)S16(ob, 0) != group) continue;
        if (dx_is_move(dx_stage(ri)) && f > S16(ob, 6)) f = S16(ob, 6);   /* (gone after its last tick: what hung on it stays there; its motion goes on) */
        dm_state(ri, ob, f, &S);
        if (U8(ob, 8) && U8(ob, 8) != SW(dx_stage(ri), DX_W_TSIZE)) continue;
        dm_matrix(ri, &S, m);
        if (S16(ob, 2) >= 0) {
            u8* md = dm_model(ri, S16(ob, 2));
            if (U32(md, 0x40) != 0xFFFFFFFFu) {   /* its 'locator' joint */
                u8* base = (u8*)SW(dm_stage(ri), DM_BASE);
                u8* low = base + U32(md, 0x30);
                u8* at = low + U32(low, 0x10);
                u32 nf = U32(md, 0x28), kf = (u32)S.frame;
                f32 j[3][4], mj[3][4];
                if (kf >= nf) kf = nf - 1;
                for (a = 0; a < 12; a++) j[a / 4][a % 4] = F32(at, 48 * kf + 4 * a);
                dx_mul(m, j, mj);
                for (a = 0; a < 3; a++) for (b = 0; b < 4; b++) m[a][b] = mj[a][b];
            }
        }
        for (a = 0; a < 3; a++) {
            f32 c[3];
            o->p[a] = m[a][3];
            for (b = 0; b < 3; b++) c[b] = m[b][a];
            dx_unit(c);
            for (b = 0; b < 3; b++) o->ax[b][a] = c[b];
        }
        if (S.listed) o->cam = S.hung;                      /* (what hangs on a thing that hangs on the camera) */
        /* (a locator at the user: its things go by the user's measure, not by the target's as those of the field do: Megahorn's horn, Focus
         * Blast's ball. dx_state_pos takes it from here; it had put the target's in its place again) */
        {
            const f32 own = dx_max_script(dx_stage(ri)) ? 1.0f : dxq_on(dx_stage(ri)) ? S.own : 0.0f;
            o->unit = own * S.unit + (1.0f - own) * SF(dx_stage(ri), DX_W_UG);
        }
        return 1;
    }
    return 0;
}

/* ---- drawing ---- */
static u8 dm_srgb(f32 x) { return dx_u8(dx_sqrt(dx_clamp01(x))); }   /* (linear to display: gamma 2) */
/* ---- the ordinary moves' models with their own materials (a model whose low part names an 'MX01' block at its word 10,
 * made by the formulas of Sword's own model shaders) ----
 *
 * Every vertex gets two numbers a frame: h, how much it faces the light (0..1), and v, how much it faces the eye. Two
 * small pictures over (h, v), A and B, hold the material's light table, its shadow colour, its highlight and its rim. On
 * the display:   colour = (A(h, v) + relief) x picture x vertex colour, then the reflection, then + B(h, v), then an added
 * and an overlaid second picture. The relief is a normal map: the light along the surface (T', B', scaled by A's slope at
 * h) times the map's x and y, a pixel. An outline is the back of the mesh, a little larger, in one colour. */
extern void GXLoadTexMtxImm(f32 mtx[][4], u32 id, u32 type);
extern void GXSetTevKColorSel(u32 stage, u32 sel);
extern void GXSetTevKColor(u32 id, DxColor color);
extern void* HSD_CObjGetCurrent(void);
enum { MX_T = 1, MX_N = 2, MX_VC = 4, MX_SPH = 8, MX_OVER = 16, MX_ADD = 32, MX_A = 64, MX_B = 128, MX_MASK = 256,
       MX_BLEND = 512, MX_KONST = 1024, MX_VA = 2048, MX_ASUB = 4096, MX_SMUL = 8192, MX_OUT = 16384, MX_NOZ = 32768,
       MX_CULL = 65536, MX_FAR = 131072 };
#define MX_REC 0x70
#define MXC_KONST 14   /* (a stage's constant colour as an input: GX_CC_KONST) */
#define MX_STRIDE 32
#define S8(p, o) (*(signed char*)((u8*)(p) + (o)))
static u32 mx_ns;   /* texture stages set so far */
static u32 mx_stage(s32 coord, u32 map, u32 a, u32 b, u32 c, u32 d)   /* (its alpha: the stage's before) */
{
    u32 s = mx_ns++;
    GXSetTevOrder(s, coord < 0 ? 0xFF : (u32)coord, coord < 0 ? 0xFF : map, 4);
    GXSetTevDirect(s); GXSetTevSwapMode(s, 0, 0);
    GXSetTevColorIn(s, a, b, c, d);
    GXSetTevColorOp(s, 0, 0, 0, 1, TEV_PREV);
    if (s) GXSetTevAlphaIn(s, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV); else GXSetTevAlphaIn(s, CA_ZERO, CA_ZERO, CA_ZERO, CA_KONST);
    GXSetTevAlphaOp(s, 0, 0, 0, 1, TEV_PREV);
    GXSetTevKColorSel(s, 0x0C); GXSetTevKAlphaSel(s, 0);   /* (constant colour 0; constant alpha 1) */
    return s;
}
static void mx_texture(u8* gx, u8* te, u32 map)
{
    DxTexObj t;
    u32 n = U8(te, 0x0B);
    GXInitTexObj(&t, gx + U32(te, 0), U16(te, 4), U16(te, 6), U8(te, 8), U8(te, 9), U8(te, 10), n > 1);
    GXInitTexObjLOD(&t, n > 1 ? 5 : 1, 1, 0.0f, n > 1 ? (f32)(n - 1) : 0.0f, 0.0f, 0, 0, 0);
    GXLoadTexObj(&t, map);
}
static void mx_lookup(u8* p, u32 w, u32 h, u32 map)
{
    DxTexObj t;
    GXInitTexObj(&t, p, (u16)w, (u16)h, 6, 0, 0, 0);
    GXInitTexObjLOD(&t, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
    GXLoadTexObj(&t, map);
}
static DxColor mx_colour(u32 v)
{
    DxColor c;
    c.r = (u8)(v >> 24); c.g = (u8)(v >> 16); c.b = (u8)(v >> 8); c.a = (u8)v;
    return c;
}
/* one mesh of the model, its stages; fr: its motion's frame */
static void mx_mesh(u8* low, u8* gx, u8* dyn, u8* r, u8* texs, u32 fr)
{
    const u32 fl = U32(r, 0);
    const u32 light = fl & (MX_A | MX_B), clr = fl & (MX_VC | MX_VA | MX_N), second = fl & (MX_SPH | MX_OVER | MX_ADD);
    s32 cA = -1, cL = -1, cB = -1;
    u32 n = 0, s, attr = 13, map = 0, any = 0;
    f32 m[2][4];
    GXClearVtxDesc();
    GXSetVtxDesc(9, 3);
    GXSetArray(9, dyn, MX_STRIDE);
    if (clr) {
        GXSetVtxDesc(11, 3);
        if (fl & MX_N) GXSetArray(11, dyn + 20, MX_STRIDE); else GXSetArray(11, gx + U32(r, 0x1C), 4);
    }
    if (fl & (MX_T | MX_N)) {
        GXSetVtxDesc((s32)attr, 3); GXSetArray((s32)attr, gx + U32(r, 0x14), 8);
        if (U32(r, 0x44)) {
            f32* k = (f32*)(low + U32(r, 0x44) + 24 * fr);
            for (s = 0; s < 2; s++) { m[s][0] = k[3 * s]; m[s][1] = k[3 * s + 1]; m[s][2] = 0.0f; m[s][3] = k[3 * s + 2]; }
            GXLoadTexMtxImm(m, 30, 1);
        }
        GXSetTexCoordGen2(n, 1, 4 + attr - 13, U32(r, 0x44) ? 30 : 60, 0, 125);
        cA = (s32)n++; attr++;
    }
    if (light) {
        GXSetVtxDesc((s32)attr, 3); GXSetArray((s32)attr, dyn + 12, MX_STRIDE);
        GXSetTexCoordGen2(n, 1, 4 + attr - 13, 60, 0, 125);
        cL = (s32)n++; attr++;
    }
    if (second) {
        GXSetVtxDesc((s32)attr, 3);
        if (fl & MX_SPH) GXSetArray((s32)attr, dyn + 24, MX_STRIDE); else GXSetArray((s32)attr, gx + U32(r, 0x18), 8);
        if (U32(r, 0x48)) {
            f32* k = (f32*)(low + U32(r, 0x48) + 24 * fr);
            for (s = 0; s < 2; s++) { m[s][0] = k[3 * s]; m[s][1] = k[3 * s + 1]; m[s][2] = 0.0f; m[s][3] = k[3 * s + 2]; }
            GXLoadTexMtxImm(m, 33, 1);
        }
        GXSetTexCoordGen2(n, 1, 4 + attr - 13, U32(r, 0x48) ? 33 : 60, 0, 125);
        cB = (s32)n++; attr++;
    }
    GXSetNumTexGens((u8)n);
    mx_ns = 0;
    if (fl & MX_KONST) GXSetTevKColor(0, mx_colour(U32(r, 0x4C)));
    if (fl & MX_ADD) GXSetTevKColor(0, mx_colour(U32(r, 0x50) ? U32(low + U32(r, 0x50), 4 * fr) : 0xFFFFFFFFu));
    if (fl & MX_N) {   /* relief = ((2 T' - 1)(x - 1/2) + (2 B' - 1)(y - 1/2)) x 2^kN: not clamped */
        mx_texture(gx, texs + 0x10 * S8(r, 0x29), map);
        s = mx_stage(cA, map, CC_RASA, CC_RASC, CC_TEXC, CC_ZERO);
        GXSetTevSwapMode(s, 2, 0); GXSetTevColorOp(s, 0, 2, 0, 0, TEV_PREV);
        s = mx_stage(cA, map, CC_RASA, CC_RASC, CC_TEXC, CC_CPREV);
        GXSetTevSwapMode(s, 1, 3); GXSetTevColorOp(s, 0, 2, U8(r, 0x2E), 0, TEV_PREV);
        map++; any = 1;
    }
    if (light) {
        const u32 cnt = U16(r, 0x3C), step = U16(r, 0x3E) ? U16(r, 0x3E) : 1, w = U16(r, 0x38), h = U16(r, 0x3A);
        u32 k = fr / step;
        if (k >= cnt) k = cnt ? cnt - 1 : 0;
        if (fl & MX_A) {
            mx_lookup(gx + U32(r, 0x30) + U32(r, 0x40) * k, w, h, map);
            mx_stage(cL, map, any ? CC_TEXC : CC_ZERO, CC_ZERO, CC_ZERO, any ? CC_CPREV : CC_TEXC);
            map++; any = 1;
        }
        if (fl & MX_B) mx_lookup(gx + U32(r, 0x34) + U32(r, 0x40) * k, w, h, 7);
    }
    if (fl & MX_T) {
        mx_texture(gx, texs + 0x10 * S8(r, 0x28), map);
        s = any ? mx_stage(cA, map, CC_ZERO, CC_CPREV, CC_TEXC, CC_ZERO) : mx_stage(cA, map, CC_ZERO, CC_ZERO, CC_ZERO, CC_TEXC);
        GXSetTevColorOp(s, 0, 0, U8(r, 0x2D), 1, TEV_PREV);
        if (fl & (MX_MASK | MX_BLEND)) {
            if (fl & MX_VA) GXSetTevAlphaIn(s, CA_ZERO, CA_TEXA, CA_RASA, CA_ZERO); else GXSetTevAlphaIn(s, CA_ZERO, CA_ZERO, CA_ZERO, CA_TEXA);
        }
        map++; any = 1;
    }
    if (fl & MX_KONST) {
        s = any ? mx_stage(-1, 0, CC_ZERO, CC_CPREV, MXC_KONST, CC_ZERO) : mx_stage(-1, 0, CC_ZERO, CC_ZERO, CC_ZERO, MXC_KONST);
        GXSetTevColorOp(s, 0, 0, U8(r, 0x2D), 1, TEV_PREV);
        any = 1;
    }
    if (fl & MX_VC) { mx_stage(-1, 0, CC_ZERO, CC_CPREV, CC_RASC, CC_ZERO); any = 1; }
    if (fl & MX_SPH) {   /* (the steel's reflection takes its share of what is left to white; a bare metal's is all it shows) */
        mx_texture(gx, texs + 0x10 * S8(r, 0x2A), map);
        if (fl & MX_SMUL) { s = mx_stage(cB, map, CC_ZERO, CC_CPREV, CC_TEXC, CC_ZERO); GXSetTevColorOp(s, 0, 0, U8(r, 0x2E), 1, TEV_PREV); }
        else mx_stage(cB, map, CC_CPREV, CC_ONE, CC_TEXC, CC_ZERO);
        map++; any = 1;
    }
    if (fl & MX_B) { mx_stage(cL, 7, any ? CC_TEXC : CC_ZERO, CC_ZERO, CC_ZERO, any ? CC_CPREV : CC_TEXC); any = 1; }
    if (fl & MX_ADD) {
        mx_texture(gx, texs + 0x10 * S8(r, 0x2C), map);
        s = mx_stage(cB, map, CC_ZERO, CC_TEXC, MXC_KONST, CC_ZERO); GXSetTevColorOp(s, 0, 0, 0, 1, 1);   /* (into register 0) */
        mx_stage(-1, 0, CC_CPREV, CC_ONE, CC_C0, CC_ZERO);
        map++;
    }
    if (fl & MX_OVER) {
        mx_texture(gx, texs + 0x10 * S8(r, 0x2B), map);
        s = mx_stage(cB, map, CC_CPREV, CC_TEXC, CC_TEXA, CC_ZERO);
        if (fl & MX_ASUB) { GXSetTevAlphaIn(s, CA_TEXA, CA_ZERO, CA_ZERO, CA_APREV); GXSetTevAlphaOp(s, 1, 0, 0, 1, TEV_PREV); }
        map++;
    }
    if (!any) mx_stage(-1, 0, CC_ZERO, CC_ZERO, CC_ZERO, CC_ZERO);
    GXSetNumTevStages((u8)mx_ns);
    if (fl & (MX_MASK | MX_BLEND)) { GXSetZCompLoc(0); GXSetAlphaCompare(4, U8(r, 0x2F), 0, 7, 0); }
    else { GXSetZCompLoc(1); GXSetAlphaCompare(7, 0, 0, 7, 0); }
    if (fl & MX_BLEND) GXSetBlendMode(1, 4, 5, 0); else GXSetBlendMode(0, 1, 0, 0);
    GXSetZMode(1, 3, (fl & MX_NOZ) ? 0 : 1);
    GXSetCullMode((fl & MX_CULL) ? 1 : 0);   /* (Sword's front faces turn the other way than GX's) */
    GXCallDisplayList(gx + U32(r, 0x04), U32(r, 0x08));
}
/* An arm, a whip or a chain that in the script reaches from the target to the user (S->span: how far; Hammer Arm's cut end is
 * inside its owner there), or from the user to the target (below zero: Vine Whip's). Our two stand farther apart: what lies between is drawn out, its end at the target and what is at
 * the user stay as they are. The script's own distances count for that: a thing whose origin stands at the user already
 * (Aqua Tail's, Poison Tail's and Iron Tail's tail, 350 to 420 cm before the target) has it where our user is; it is put back to where
 * the script has it, and what reaches on from there to the target is drawn out. Its origin itself never moves.
 * q: how far ahead a point of the model is (a row, centimetres), then what one centimetre
 * ahead is in the model's own space; e: where it begins, how much there is to add, over how far, the world's direction,
 * and what the origin has had of it.
 * A thing whose script says nothing of the kind, for its shot goes so near that the cut end is far outside of the picture (S->cut), but whose target is
 * a giant: ours shows all of the giant and there with the end, and Lick's tongue, whose owner is out of sight meanwhile, hung in the air. The part of it
 * that nothing moves, before the end, is drawn out to beyond its owner's place, out of the picture. */
static f32 dm_cut_end(const u8* md)      /* (of all the ordinary moves two have such an end before the target; the other is the thin joint of Crabhammer's claw) */
{
    static const char tongue[] = "ew122_tanM";
    u32 i;
    for (i = 0; i < sizeof tongue - 1; i++) if (md[i] != (u8)tongue[i]) return 0.0f;
    return 243.0f;
}
static s32 dm_span(u8* st, u32 ri, DmState* S, f32 m[3][4], f32 R[3][3], f32 q[7], f32 e[7])
{
    extern f32 colo_move_actor_set(u32,u32,u32,f32);
    const u32 me = S->span > 0.0f || S->cut > 0.0f ? 1u : 0u;
    f32 far = me ? S->span : -S->span;
    f32 org[3], other[3], ax[3][3], h, gap = 0.0f, len;
    u32 a, b;
    if ((far <= 0.0f && S->cut <= 0.0f) || S->unit <= 0.0f) return 0;
    dx_who(st, 1u - me, other, ax, &h);
    dx_who(st, me, org, ax, &h);
    q[3] = 0.0f;
    for (a = 0; a < 3; a++) {
        const f32 at = org[a] + colo_move_actor_set(ri, me, a, 0.0f);
        gap += ax[a][2] * (other[a] + colo_move_actor_set(ri, 1u - me, a, 0.0f) - at);
        q[3] += ax[a][2] * (m[a][3] - at) / S->unit;
        e[3 + a] = ax[a][2];
    }
    e[0] = 100.0f;
    if (S->cut > 0.0f) { far = q[3] + S->cut; e[0] = q[3] + 0.8f * S->cut; gap *= 1.6f; }
    e[2] = far - e[0]; e[1] = gap / S->unit - far;
    if (e[1] <= 1.0f || e[2] <= 1.0f) return 0;
    e[6] = e[1] * dx_clamp01((q[3] - e[0]) / (e[2] + e[1]));
    q[3] -= e[6];
    for (b = 0; b < 3; b++) {
        q[b] = q[4 + b] = len = 0.0f;
        for (a = 0; a < 3; a++) { q[b] += ax[a][2] * m[a][b] / S->unit; q[4 + b] += ax[a][2] * R[a][b]; len += m[a][b] * R[a][b]; }
        q[4 + b] *= S->unit / (len > 1e-6f || len < -1e-6f ? len : 1.0f);
    }
    return 1;
}
/* Scenery (MX_FAR): the forest of Jungle Healing is 150 metres across and stands in for the stage. While the script has the stage
 * taken away (c191, backdrop.inc) it stands at its own depth like all else. With the stage there the walls of our arenas would hide
 * it: then its depths go, in their own order, into a thin layer just behind the two Pokemon, where the old sheet of c333 lies too: it
 * covers the arena there and nothing that stands before it. Only the depth's own registers are written, straight into the pipe: the
 * game sets its picture and its lens past the library, whose own copy of both (GXGetViewportv, GXGetProjectionv) is the last shadow's. */
extern f32 HSD_CObjGetNear(void*);
extern f32 HSD_CObjGetFar(void*);
static f32 dm_back_depth(u32 ri, f32 view[3][4]);
static u32 dm_stage_away(u32 ri, s32 f);
static void mx_xf(u32 reg, f32 v)
{
    *(volatile u8*)0xCC008000 = 0x10;
    *(volatile u16*)0xCC008000 = 0;
    *(volatile u16*)0xCC008000 = (u16)reg;
    *(volatile f32*)0xCC008000 = v;
}
static void mx_scenery(u32 ri, f32 view[3][4], u32 on)
{
    void* c = HSD_CObjGetCurrent();
    f32 near = HSD_CObjGetNear(c), far = HSD_CObjGetFar(c), d0 = 0.0f, d1 = 1.0f;
    if (on) {
        const f32 z = dm_back_depth(ri, view), k = far / (far - near);
        d0 = k * (1.0f - near / z); d1 = k * (1.0f - near / (1.25f * z));   /* (the window's depth z ahead) */
        near = 0.25f * z;
    }
    mx_xf(0x1024, -near / (far - near));        /* the projection's third row */
    mx_xf(0x1025, -far * near / (far - near));
    mx_xf(0x101C, (d1 - d0) * 16777216.0f);     /* the window's depths */
    mx_xf(0x101F, d1 * 16777216.0f);
}
/* The sheet of plates under a place of a ground model (x and z in its own measure): its bone, and how high its top is there. -1: none */
static s32 dm_plate(u8* low, u8* gx, f32 x, f32 z, f32* up)
{
    u8 *mx = low + U32(low, 0x28), *pos = low + U32(low, 0x00), *skin = low + U32(low, 0x08);
    const u32 nr = U32(mx, 4);
    s32 bone = -1;
    u32 i, j, k;
    *up = 0.0f;
    for (i = 0; i < nr; i++) {
        u8 *r = mx + 16 + MX_REC * i, *dl = gx + U32(r, 4);
        const u32 fl = U32(r, 0), n = U32(r, 8);
        const u32 step = 2 * (1 + ((fl & (MX_VC | MX_VA | MX_N)) != 0) + ((fl & (MX_T | MX_N)) != 0) + ((fl & (MX_A | MX_B)) != 0) +
                              ((fl & (MX_SPH | MX_OVER | MX_ADD)) != 0));      /* (as mx_mesh describes a vertex: its place first) */
        u32 at = 0;
        while (at + 3 <= n && ((dl[at] & 0xF8) == 0x90 || (dl[at] & 0xF8) == 0x98)) {
            const u32 one = (dl[at] & 0xF8) == 0x98 ? 1 : 3, c = U16(dl, at + 1);
            at += 3;
            for (j = 2; j < c; j += one) {
                f32 p[3][3], d, v, w, y;
                u32 q = 0;
                for (k = 0; k < 3; k++) {
                    q = U16(dl, at + step * (j - 2 + k));
                    p[k][0] = F32(pos, 12 * q); p[k][1] = F32(pos, 12 * q + 4); p[k][2] = F32(pos, 12 * q + 8);
                }
                for (k = 1; k < 3; k++) { p[k][0] -= p[0][0]; p[k][1] -= p[0][1]; p[k][2] -= p[0][2]; }
                d = p[1][0] * p[2][2] - p[2][0] * p[1][2];
                if (dx_abs(d) < 1e-6f) continue;
                v = ((x - p[0][0]) * p[2][2] - p[2][0] * (z - p[0][2])) / d;
                w = (p[1][0] * (z - p[0][2]) - (x - p[0][0]) * p[1][2]) / d;
                if (v < 0.0f || w < 0.0f || v + w > 1.0f) continue;
                y = p[0][1] + v * p[1][1] + w * p[2][1];
                if (y < -4.0f || y > 8.0f || (bone >= 0 && y <= *up)) continue;      /* (the bottom of a crack is no ground to stand on, the sky neither) */
                *up = y; bone = U8(skin, 8 * q);
            }
            at += step * c;
        }
    }
    return bone;
}
/* Earthquake's ground is five sheets of plates, each on a bone of its own, that go up and down by 8 cm of the script, all of it above the feet: one of 30 cm
 * stood in it up to its belly (in Sword too, but our near picture of the one struck shows it large). Now a sheet that somebody stands on has its highest
 * point at his feet, and goes down from there by no more than 6 hundredths of his height: for one of a metre that is all of it. The others heave as before.
 * COLO_MOVES_FX_TREADS=0: as in the script */
static void dm_treads(u8* md, u8* low, u8* gx, u32 nb, u32 nf, f32 m[3][4], f32 floor, f32 B[64][3][4])
{
    extern f32 colo_move_body(u32 i, u32 what);        /* (host/move_camera_play.inc) */
    static struct { u8* of; f32 x, z, up; s32 bone; } on[4];
    f32 relief[8], least[8];
    u32 i, k;
    const f32 det = m[0][0] * m[2][2] - m[0][2] * m[2][0];
    if (nb > 8 || dx_abs(det) < 1e-9f || m[1][1] < 1e-6f || !(colo_move_body(0, 6) > 0.0f)) return;
    for (k = 0; k < 8; k++) relief[k] = least[k] = 0.0f;
    for (i = 0; i < 4; i++) {
        const f32 h = colo_move_body(i, 4), dx = colo_move_body(i, 0) - m[0][3], dz = colo_move_body(i, 2) - m[2][3];
        const f32 x = (m[2][2] * dx - m[0][2] * dz) / det, z = (m[0][0] * dz - m[2][0] * dx) / det;
        if (!(h > 0.0f)) continue;
        if (on[i].of != md || dx_abs(x - on[i].x) + dx_abs(z - on[i].z) > 0.05f) {
            on[i].of = md; on[i].x = x; on[i].z = z;
            on[i].bone = dm_plate(low, gx, x, z, &on[i].up);
        }
        if (on[i].bone < 0 || on[i].bone >= (s32)nb) continue;
        k = (u32)on[i].bone;
        if (least[k] <= 0.0f || h < least[k]) least[k] = h;
        if (on[i].up > relief[k]) relief[k] = on[i].up;
    }
    for (k = 0; k < nb; k++) {
        u8* an = low + U32(low, 0x0C) + 48 * k + 28;      /* (how high the bone stands in the first picture of its motion) */
        f32 top = 0.0f, a;
        if (least[k] <= 0.0f) continue;
        for (i = 0; i < nf; i++) { const f32 y = F32(an, 48 * nb * i); if (y > top) top = y; }
        a = top > 0.0f ? dx_clamp01(0.06f * least[k] / (top * m[1][1])) : 1.0f;
        B[k][1][3] = a * (B[k][1][3] - top) - relief[k] + (floor - m[1][3]) / m[1][1];
    }
}
static void dm_draw_mx(u32 ri, u8* md, u8* low, u8* gx, u8* dyn, DmState* S, f32 m[3][4], f32 R[3][3], const f32* L, f32 view[3][4],
                       DxRun* run)
{
    static f32 B[64][3][4];
    u8 *mx = low + U32(low, 0x28), *texs = low + U32(low, 0x1C), *pos = low + U32(low, 0x00), *nrm = low + U32(low, 0x04),
       *skin = low + U32(low, 0x08);
    const u32 nv = U32(md, 0x20), nb = U32(md, 0x24), nf = U32(md, 0x28), nr = U32(mx, 4), nbu = nb < 64 ? nb : 64;
    u32 k, j, i, v, w, pass, outline = 0, far = 0, fr = (u32)S->frame;
    const u32 behind = dm_stage_away(ri, run->frame - 1) ? 0 : MX_FAR;
    f32 mv[3][4], px, fov = 40.0f, aspect = 1.333f, q[7], e[7];
    const s32 span = dm_span(dx_stage(ri), ri, S, m, R, q, e);
    u8* out = dyn + MX_STRIDE * nv;
    extern void HSD_CObjGetPerspective(void*, f32*, f32*);
    if (fr >= nf) fr = nf - 1;
    for (k = 0; k < nbu; k++) dm_bone(low, nb, nf, S->frame, k, B[k]);
    if (dx_prefix(md, "ew089_floor")) dm_treads(md, low, gx, nb, nf, m, SF(dx_stage(ri), DX_W_FEET + 1), B);
    HSD_CObjGetPerspective(HSD_CObjGetCurrent(), &fov, &aspect);
    if (fov < 1.0f || fov > 170.0f) fov = 40.0f;
    px = fov * 0.5f * 0.017453293f; px = 2.0f * dx_sin(px) / dx_cos(px) / 480.0f;   /* the world's size of a line, a unit away */
    for (i = 0; i < nr; i++) {
        u8* r = mx + 16 + MX_REC * i;
        const u32 fl = U32(r, 0), lo = U32(r, 0x0C), hi = U32(r, 0x10);
        const f32 lw = (f32)U16(r, 0x38), lh = (f32)U16(r, 0x3A), wide = F32(r, 0x58);
        f32* tan = (f32*)(low + U32(r, 0x20));
        f32* slope = (f32*)(low + U32(r, 0x24));
        if (hi >= nv) continue;
        if (fl & MX_OUT) outline = 1;
        for (v = lo; v <= hi; v++) {
            f32 p[3] = { 0.0f, 0.0f, 0.0f }, n[3] = { 0.0f, 0.0f, 0.0f }, tg[3] = { 0.0f, 0.0f, 0.0f }, P[3], N[3], T[3] = { 0.0f, 0.0f, 0.0f };
            f32 wp[3], wn[3], vd[3], h, nv2;
            u8* sk = skin + 8 * v;
            u8* o = dyn + MX_STRIDE * v;
            for (k = 0; k < 3; k++) {
                P[k] = F32(pos, 12 * v + 4 * k); N[k] = F32(nrm, 12 * v + 4 * k);
                if (fl & MX_N) T[k] = tan[4 * v + k];
            }
            for (w = 0; w < 4; w++) {
                u32 bi = U8(sk, w);
                f32 wt = (f32)U8(sk, 4 + w) * (1.0f / 255.0f);
                if (!wt) continue;
                if (bi >= nbu) bi = 0;
                for (j = 0; j < 3; j++) {
                    p[j] += wt * (B[bi][j][0] * P[0] + B[bi][j][1] * P[1] + B[bi][j][2] * P[2] + B[bi][j][3]);
                    n[j] += wt * (B[bi][j][0] * N[0] + B[bi][j][1] * N[1] + B[bi][j][2] * N[2]);
                    if (fl & MX_N) tg[j] += wt * (B[bi][j][0] * T[0] + B[bi][j][1] * T[1] + B[bi][j][2] * T[2]);
                }
            }
            for (k = 0; k < 3; k++) wn[k] = R[k][0] * n[0] + R[k][1] * n[1] + R[k][2] * n[2];
            if (span) {
                const f32 z = q[0] * p[0] + q[1] * p[1] + q[2] * p[2] + q[3], s = dx_clamp01((z - e[0]) / e[2]);
                for (k = 0; k < 3; k++) p[k] += q[4 + k] * (e[1] * s - e[6]);
                if (s > 0.0f && s < 1.0f) {   /* (a surface drawn out turns its face away from that direction) */
                    const f32 d = dx_dot(wn, e + 3) * (e[2] / (e[2] + e[1]) - 1.0f);
                    for (k = 0; k < 3; k++) wn[k] += d * e[3 + k];
                }
            }
            for (k = 0; k < 3; k++) {
                wp[k] = m[k][0] * p[0] + m[k][1] * p[1] + m[k][2] * p[2] + m[k][3];
                vd[k] = run->campos[k] - wp[k];
            }
            dx_unit(wn);
            h = dx_dot(wn, L) * 0.5f + 0.5f;
            if (dx_dot(vd, vd) > 1e-8f) dx_unit(vd);
            nv2 = dx_clamp01(dx_abs(dx_dot(wn, vd)));
            F32(o, 0) = p[0]; F32(o, 4) = p[1]; F32(o, 8) = p[2];
            if (fl & (MX_A | MX_B)) { F32(o, 12) = (dx_clamp01(h) * (lw - 1.0f) + 0.5f) / lw; F32(o, 16) = (nv2 * (lh - 1.0f) + 0.5f) / lh; }
            if (fl & MX_N) {   /* the light along the surface's own two directions */
                f32 wt[3], wb[3], d, sl = slope[(u32)(dx_clamp01(h) * 63.0f + 0.5f)] * 0.5f, a, b;
                for (k = 0; k < 3; k++) wt[k] = R[k][0] * tg[0] + R[k][1] * tg[1] + R[k][2] * tg[2];
                d = dx_dot(wt, wn);
                for (k = 0; k < 3; k++) wt[k] -= d * wn[k];
                dx_unit(wt);
                dx_cross(wn, wt, wb);
                a = 0.5f + sl * dx_dot(wt, L); b = 0.5f + sl * dx_dot(wb, L) * tan[4 * v + 3];
                U8(o, 20) = dx_u8(a); U8(o, 21) = dx_u8(b); U8(o, 22) = dx_u8(1.0f - b); U8(o, 23) = dx_u8(1.0f - a);
            }
            if (fl & MX_SPH) {
                F32(o, 24) = dx_dot(wn, run->camright) * 0.5f + 0.5f;
                F32(o, 28) = 0.5f - dx_dot(wn, run->camup) * 0.5f;
            }
            if (fl & MX_OUT) {
                f32 d = -(view[2][0] * wp[0] + view[2][1] * wp[1] + view[2][2] * wp[2] + view[2][3]);
                d = (d > 0.0f ? d : 0.0f) * px * (wide > 0.0f ? wide : 1.0f);
                for (k = 0; k < 3; k++) F32(out, 12 * v + 4 * k) = wp[k] + d * wn[k];
            }
        }
    }
    DCFlushRange(dyn, (outline ? MX_STRIDE + 12 : MX_STRIDE) * nv);
    dx_mul(view, m, mv);
    GXLoadPosMtxImm(mv, 0);
    GXSetCurrentMtx(0);
    GXSetNumIndStages(0);
    GXSetTevSwapModeTable(1, 1, 1, 1, 2);   /* (a relief's second direction: raster colour green, alpha blue) */
    GXSetTevSwapModeTable(2, 0, 0, 0, 3);
    GXSetTevSwapModeTable(3, 3, 3, 3, 3);   /* (its map's second channel) */
    for (pass = 0; pass < 2; pass++)   /* the see-through meshes after the solid ones */
        for (i = 0; i < nr; i++) {
            u8* r = mx + 16 + MX_REC * i;
            if (((U32(r, 0) & MX_BLEND) != 0) != pass || U32(r, 0x10) >= nv) continue;
            if (((U32(r, 0) & behind) != 0) != far) { far ^= 1; mx_scenery(ri, view, far); }
            mx_mesh(low, gx, dyn, r, texs, fr);
        }
    if (outline) {
        GXLoadPosMtxImm(view, 0);
        GXClearVtxDesc();
        GXSetVtxDesc(9, 3);
        GXSetArray(9, out, 12);
        GXSetNumTexGens(0);
        mx_ns = 0;
        mx_stage(-1, 0, CC_ZERO, CC_ZERO, CC_ZERO, MXC_KONST);
        GXSetNumTevStages(1);
        GXSetZCompLoc(1); GXSetAlphaCompare(7, 0, 0, 7, 0); GXSetBlendMode(0, 1, 0, 0); GXSetZMode(1, 3, 1);
        GXSetCullMode(2);
        for (i = 0; i < nr; i++) {
            u8* r = mx + 16 + MX_REC * i;
            if (!(U32(r, 0) & MX_OUT) || U32(r, 0x10) >= nv) continue;
            if (((U32(r, 0) & behind) != 0) != far) { far ^= 1; mx_scenery(ri, view, far); }
            GXSetTevKColor(0, mx_colour(U32(r, 0x54)));
            GXCallDisplayList(gx + U32(r, 0x5C), U32(r, 0x60));
        }
    }
    if (far) mx_scenery(ri, view, 0);
    GXSetCullMode(0);
}
static void dm_draw_object(u32 ri, u32 oi, u8* ob, s32 f, f32 view[3][4], DxRun* run)
{
    u8* stg = dm_stage(ri);
    u8* base = (u8*)SW(stg, DM_BASE);
    s32 mi = S16(ob, 2);
    u8 *md, *low, *gx, *dyn, *pos, *nrm, *skin, *subs, *mats, *texs;
    u32 nv, nb, nf, nsub, v, k, s, flags;
    DmState S;
    f32 m[3][4], mv[3][4], own[3][4], R[3][3], L[3], V[3], bones_cache[1];
    if (mi < 0) return;
    md = dm_model(ri, mi);
    flags = U32(md, 0x3C);
    if (flags & 1) return;   /* (a locator's dummy) */
    gx = (u8*)SW(stg, DM_TAB + 2 * oi);
    dyn = (u8*)SW(stg, DM_TAB + 2 * oi + 1);
    if (!gx || !dyn) return;
    dm_state(ri, ob, f, &S);
    if (!S.alive || !S.vis) return;
    (void)bones_cache;
    dm_matrix(ri, &S, m);
    if (S.hung) {   /* laid out for the script's lens: its depth by our lens over that, and it fills our picture the same way (as dxl_top) */
        for (k = 0; k < 3; k++) for (v = 0; v < 4; v++) own[k][v] = view[k][v] * (k == 2 ? dm_lens(run) : 1.0f);
        view = own;
    }
    dx_mul(view, m, mv);
    nv = U32(md, 0x20); nb = U32(md, 0x24); nf = U32(md, 0x28); nsub = U32(md, 0x2C);
    low = base + U32(md, 0x30);
    pos = low + U32(low, 0x00); nrm = low + U32(low, 0x04); skin = low + U32(low, 0x08);
    subs = low + U32(low, 0x14); mats = low + U32(low, 0x18); texs = low + U32(low, 0x1C);
    dyn += (u32)(run->frame & 1) * U32(md, 0x44);
    /* the object's turn without its scale (normals), the light and the eye's direction in the world */
    for (k = 0; k < 3; k++) {
        f32 c[3];
        u32 j;
        for (j = 0; j < 3; j++) c[j] = m[j][k];
        dx_unit(c);
        for (j = 0; j < 3; j++) R[j][k] = c[j];
    }
    for (k = 0; k < 3; k++) {
        V[k] = -run->camfwd[k];
        L[k] = 0.55f * run->camup[k] - 0.6f * run->camfwd[k] - 0.35f * run->camright[k];
    }
    dx_unit(L);
    if (U32(low, 0x28)) { dm_draw_mx(ri, md, low, gx, dyn, &S, m, R, L, view, run); return; }
    {   /* skin, light, colour every vertex (by its first submesh's material: one material a submesh) */
        static f32 B[64][3][4];
        static u8 vmat[1];
        u32 nbu = nb < 64 ? nb : 64;
        (void)vmat;
        for (k = 0; k < nbu; k++) dm_bone(low, nb, nf, S.frame, k, B[k]);
        for (s = 0; s < nsub; s++) {
            u8* sb = subs + 0x10 * s;
            u32 mt = U32(sb, 8);
            u8* mat = mats + 0x80 * mt;
            f32 bc[3], sc[3], fc[3], fs, fp;
            u8* dl = gx + U32(sb, 0);
            u32 dls = U32(sb, 4);
            u32 lo = 0xFFFFFFFFu, hi = 0;
            for (k = 0; k < 3; k++) {
                bc[k] = mt < S.nmat ? S.mat[mt][k] : F32(mat, 4 * k);
                sc[k] = F32(mat, 0x0C + 4 * k);
                fc[k] = mt < S.nmat ? S.mat[mt][3 + k] : F32(mat, 0x18 + 4 * k);
            }
            fs = mt < S.nmat ? S.mat[mt][6] : F32(mat, 0x28);
            fp = mt < S.nmat ? S.mat[mt][7] : F32(mat, 0x24);
            /* the vertices this submesh uses: the display list's index range (its first u16 of each vertex) */
            {
                u32 at = 0, stride = U32(sb, 12) & 1 ? 8 : 6;
                while (at + 3 <= dls && U8(dl, at) == 0x97) {
                    u32 cnt = U16(dl, at + 1), q;
                    at += 3;
                    for (q = 0; q < cnt; q++, at += stride) { u32 ix = U16(dl, at); if (ix < lo) lo = ix; if (ix > hi) hi = ix; }
                }
            }
            if (lo > hi || hi >= nv) continue;
            for (v = lo; v <= hi; v++) {
                f32 p[3] = { 0.0f, 0.0f, 0.0f }, n[3] = { 0.0f, 0.0f, 0.0f }, wn[3], nl, nv2, sh, fr;
                f32 P[3], N[3];
                u8* sk = skin + 8 * v;
                u8* o = dyn + 20 * v;
                u32 w;
                for (k = 0; k < 3; k++) { P[k] = F32(pos, 12 * v + 4 * k); N[k] = F32(nrm, 12 * v + 4 * k); }
                for (w = 0; w < 4; w++) {
                    u32 bi = U8(sk, w), j;
                    f32 wt = (f32)U8(sk, 4 + w) * (1.0f / 255.0f);
                    if (!wt) continue;
                    if (bi >= nbu) bi = 0;
                    for (j = 0; j < 3; j++) {
                        p[j] += wt * (B[bi][j][0] * P[0] + B[bi][j][1] * P[1] + B[bi][j][2] * P[2] + B[bi][j][3]);
                        n[j] += wt * (B[bi][j][0] * N[0] + B[bi][j][1] * N[1] + B[bi][j][2] * N[2]);
                    }
                }
                for (k = 0; k < 3; k++) wn[k] = R[k][0] * n[0] + R[k][1] * n[1] + R[k][2] * n[2];
                dx_unit(wn);
                nl = dx_dot(wn, L);
                {   /* the eye's direction from this vertex (a near model's rim follows the perspective) */
                    f32 vd[3];
                    for (k = 0; k < 3; k++)
                        vd[k] = run->campos[k] - (m[k][0] * p[0] + m[k][1] * p[1] + m[k][2] * p[2] + m[k][3]);
                    if (dx_dot(vd, vd) > 1e-8f) dx_unit(vd); else for (k = 0; k < 3; k++) vd[k] = V[k];
                    nv2 = dx_abs(dx_dot(wn, vd));
                }
                {
                    u32 ri2 = (u32)(dx_clamp01(nl * 0.5f + 0.5f) * 63.0f + 0.5f);
                    sh = (f32)U8(mat, 0x40 + ri2) * (1.0f / 255.0f);
                }
                {   /* Sword's rim: (1 - |N.V|) ^ FresnelPowerCol x FresnelStrengthCol */
                    extern double pow(double x, double y);
                    f32 e = 1.0f - nv2, pw = fp > 0.0f ? fp : 2.0f;
                    fr = (e > 0.0f ? (f32)pow((double)e, (double)pw) : 0.0f) * (fs > 0.0f ? fs : 0.0f);
                }
                F32(o, 0) = p[0]; F32(o, 4) = p[1]; F32(o, 8) = p[2];
                for (k = 0; k < 3; k++) {
                    U8(o, 12 + k) = dm_srgb(bc[k] * (sc[k] + (1.0f - sc[k]) * sh));
                    U8(o, 16 + k) = dm_srgb(fc[k] * fr);
                }
                U8(o, 15) = 255; U8(o, 19) = 255;
            }
        }
    }
    DCFlushRange(dyn, 20 * nv);
    GXLoadPosMtxImm(mv, 0);
    GXSetCurrentMtx(0);
    GXSetArray(9, dyn, 20);
    GXSetArray(11, dyn + 12, 20);
    GXSetArray(12, dyn + 16, 20);
    GXSetArray(13, gx, 8);
    GXSetZMode(1, 3, 1);
    GXSetZCompLoc(1);
    GXSetAlphaCompare(7, 0, 0, 7, 0);
    GXSetBlendMode(0, 1, 0, 0);
    GXSetCullMode(0);
    GXSetNumIndStages(0);
    for (s = 0; s < nsub; s++) {
        u8* sb = subs + 0x10 * s;
        u32 mt = U32(sb, 8), textured = U32(sb, 12) & 1;
        u8* mat = mats + 0x80 * mt;
        s32 ti = S32(mat, 0x3C);
        u32 masked = (U32(sb,12)&2) && textured && ti>=0 && (u32)ti<U32(low,0x24);
        if (masked) { GXSetZCompLoc(0); GXSetAlphaCompare(4,127,0,7,0); }
        GXClearVtxDesc();
        GXSetVtxDesc(9, 3); GXSetVtxDesc(11, 3); GXSetVtxDesc(12, 3);
        if (textured && ti >= 0 && (u32)ti < U32(low,0x24)) {
            u8* te = texs + 0x10 * (u32)ti;
            DxTexObj tob;
            GXSetVtxDesc(13, 3);
            GXInitTexObj(&tob, gx + U32(te, 0), U16(te, 4), U16(te, 6), U8(te, 8), U8(te, 9), U8(te, 10), 0);
            GXInitTexObjLOD(&tob, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
            GXLoadTexObj(&tob, 0);
            GXSetNumTexGens(1);
            GXSetTexCoordGen2(0, 1, 4, 60, 0, 125);
            GXSetTevOrder(0, 0, 0, 4);
            GXSetTevColorIn(0, CC_ZERO, CC_TEXC, CC_RASC, CC_ZERO);
        } else {
            GXSetNumTexGens(0);
            GXSetTevOrder(0, 0xFF, 0xFF, 4);
            GXSetTevColorIn(0, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
        }
        GXSetTevDirect(0); GXSetTevSwapMode(0, 0, 0);
        GXSetTevAlphaIn(0, CA_ZERO, CA_ZERO, CA_ZERO, masked ? CA_TEXA : CA_RASA);
        GXSetTevColorOp(0, 0, 0, 0, 1, TEV_PREV); GXSetTevAlphaOp(0, 0, 0, 0, 1, TEV_PREV);
        GXSetTevOrder(1, 0xFF, 0xFF, 5);
        GXSetTevDirect(1); GXSetTevSwapMode(1, 0, 0);
        GXSetTevColorIn(1, CC_CPREV, CC_ZERO, CC_ZERO, CC_RASC);
        GXSetTevAlphaIn(1, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
        GXSetTevColorOp(1, 0, 0, 0, 1, TEV_PREV); GXSetTevAlphaOp(1, 0, 0, 0, 1, TEV_PREV);
        GXSetNumTevStages(2);
        GXCallDisplayList(gx + U32(sb, 0), U32(sb, 4));
        if (masked) { GXSetZCompLoc(1); GXSetAlphaCompare(7,0,0,7,0); }
    }
}
/* every object of the run (before its particles: solid, they write depth) */
static void dm_draw(u32 ri, DxRun* run, f32 view[3][4])
{
    u8* k = dm_key(ri);
    s32 f = run->frame - 1;
    u32 i, n;
    if (!k) return;
    n = U32(k, 0x20);
    for (i = 0; i < n && i < DM_MAXOBJ; i++) {
        u8* ob = dm_obj(ri, i);
        dm_draw_object(ri, i, ob, f, view, run);
        while ((dm_each = colo_move_model_for(ri, S16(ob, 0), dm_each)) != 0) dm_draw_object(ri, i, ob, f, view, run);
    }
}

/* ---- the key's screen commands (DMMD key's screen events; a Max / G-Max Move's, and a return's: eg_down_ball,
 * eg_down_switch, eg_down_timeout): c197 a fade to a colour, c196 the fade back, c333 the
 * background's colour and strength (c332 0 / c341: back to none). (c334-c350, the picture as a whole: dmxpicture.inc) ---- */
typedef struct { f32 fade[4], dim[4], mul[3]; s32 away; u32 sheet; } DmScreen;   /* (mul, away: the stage, backdrop.inc; sheet: the fade is a Max script's dark sheet) */
static u8 dm_sheet_laid[DX_RUNS];         /* (that sheet is in the picture already: dmxlayer.inc dxl_sheet) */
static void dm_screen(u32 ri, s32 f, DmScreen* o)
{
    u8* k = dm_key(ri);
    u8* stg = dm_stage(ri);
    u32 n, i, j, tsize = SW(dx_stage(ri), DX_W_TSIZE);
    u8* evs;
    for (j = 0; j < 4; j++) { o->fade[j] = 0.0f; o->dim[j] = 0.0f; }
    o->mul[0] = o->mul[1] = o->mul[2] = 1.0f;
    o->away = 0;
    o->sheet = 0;
    if (!k) return;
    n = U32(k, 0x28);
    evs = (u8*)SW(stg, DM_BASE) + U32(k, 0x2C);
    for (i = 0; i < n; i++) {
        u8* ev = evs + 0x20 * i;
        s32 a = S16(ev, 0), b = S16(ev, 2);
        f32 t, v[5];
        if (a > f) break;
        if (U8(ev, 6) && U8(ev, 6) != tsize) continue;
        t = b > a ? dx_clamp01((f32)(f - a) / (f32)(b - a)) : 1.0f;
        for (j = 0; j < 5; j++) v[j] = F32(ev, 0x0C + 4 * j);
        switch (U16(ev, 4)) {
        case 197:
            if (o->fade[3] <= 0.0f) { o->fade[0] = v[0]; o->fade[1] = v[1]; o->fade[2] = v[2]; }
            else for (j = 0; j < 3; j++) o->fade[j] += (v[j] - o->fade[j]) * t;
            /* A half-black card is drawn *after* the illuminated water,
             * sparks and hit pose here. Lower that specific dimmer at its
             * source so entry and decay stay continuous. Leave the full
             * black wipes, colour changes and return animations alone. */
            o->sheet = 0;
            if (SW(dx_stage(ri),DX_W_MODE)==3 && v[0]+v[1]+v[2]<.005f && v[3]>.49f && v[3]<.52f) {
                /* (a file with the scripts' own effects: the same dimmer mixed in linear light like all else there, 1 - .49^(1 / 2.2)) */
                if (dx_max_script(dx_stage(ri))) { v[3]=.277f; o->sheet=1; }
                else if (SW(dx_stage(ri),DX_W_ACCENT) && !dx_prefix(k,"gmax-fireball")) v[3]=.23f;
            }
            o->fade[3] += (v[3] - o->fade[3]) * t;
            break;
        case 196: o->fade[3] *= 1.0f - t; break;
        case 333:
            if (U8(ev, 8)) {   /* (Scarlet's: the stage times a colour, x = packed / 0.3 + 1 - strength) */
                for (j = 0; j < 3; j++) o->mul[j] += (v[j] / 0.3f + 1.0f - v[3] - o->mul[j]) * t;
                break;
            }
            if (o->dim[3] <= 0.0f) { o->dim[0] = v[0]; o->dim[1] = v[1]; o->dim[2] = v[2]; }
            else for (j = 0; j < 3; j++) o->dim[j] += (v[j] - o->dim[j]) * t;
            o->dim[3] += (v[3] - o->dim[3]) * t;
            break;
        case 332: for (j = 0; j < 4; j++) o->dim[j] = v[j]; if (!U8(ev, 0x0A)) o->dim[3] = 0.0f; break;   /* (on with this
             colour and strength at once, mostly none: Encore and Eerie Spell have no other darkness) */
        case 191: o->away = !U8(ev, 0x0A); break;
        case 341: o->dim[3] = 0.0f; break;
        default: break;
        }
    }
}
/* How many steps the sheet before all of the picture (c197) still needs until it has opened again (the key's last c196). Sword's Max Moves are full
 * white or black at the release, give the battle its picture back under it and open on that 10 to 29 ticks later. (Ordinary moves: the host's.) */
static s32 dm_fade_left(u32 ri, s32 f)
{
    u8* k = dm_key(ri);
    u8* evs;
    u32 i, n;
    s32 end = 0;
    if (!k || dx_ordinary_key(k)) return 0;
    n = U32(k, 0x28);
    evs = (u8*)SW(dm_stage(ri), DM_BASE) + U32(k, 0x2C);
    for (i = 0; i < n; i++) {
        u8* ev = evs + 0x20 * i;
        if (U16(ev, 4) != 196 || (U8(ev, 6) && U8(ev, 6) != SW(dx_stage(ri), DX_W_TSIZE))) continue;
        if (S16(ev, 2) > end) end = S16(ev, 2);
    }
    return end > f ? end - f : 0;
}
/* Untextured camera-space effects, with vertex colour and no depth writes. */
static void dm_flat_pass(u32 add, u32 ztest)
{
    f32 id[3][4];
    dx_ident(id);
    GXLoadPosMtxImm(id, 0);
    GXSetCurrentMtx(0);
    GXSetNumTexGens(0);
    GXSetTevOrder(0, 0xFF, 0xFF, 4); GXSetTevDirect(0); GXSetTevSwapMode(0, 0, 0);
    GXSetTevColorIn(0, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
    GXSetTevAlphaIn(0, CA_ZERO, CA_ZERO, CA_ZERO, CA_RASA);
    GXSetTevColorOp(0, 0, 0, 0, 1, TEV_PREV); GXSetTevAlphaOp(0, 0, 0, 0, 1, TEV_PREV);
    GXSetNumTevStages(1);
    GXSetBlendMode(1, 4, add ? 1 : 5, 0);
    GXSetZMode(ztest ? 1 : 0, 3, 0);
    GXSetAlphaCompare(7, 0, 0, 7, 0);
    GXSetCullMode(0);
}
/* a quad over the whole view at depth z (view space), one colour; ztest: drawn behind what is nearer */
static void dm_quad(f32 z, const f32* c, u32 add, u32 ztest, f32 floor_y)
{
    f32 h = z * 4.0f, q[4][3];
    u8 col[4], none[4] = { 0, 0, 0, 0 };
    f32 uv0[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
    u32 k;
    if (c[3] <= 0.004f) return;
    for (k = 0; k < 3; k++) col[k] = dx_u8(c[k]);
    col[3] = dx_u8(c[3]);
    q[0][0] = -h; q[0][1] = h; q[1][0] = h; q[1][1] = h; q[2][0] = h; q[2][1] = -h; q[3][0] = -h; q[3][1] = -h;
    for (k = 0; k < 4; k++) q[k][2] = -z;
    dm_flat_pass(add, ztest);
    if (ztest && floor_y > -h && floor_y < h - 0.23f * z) {
        /* The darkening plane intersects the floor behind a shrinking
         * actor. Feather its lower edge in camera space. Four bands give
         * a smooth transition at the floor with no extra depth passes. */
        const f32 a[5] = {1.0f, 1.0f, 0.84375f, 0.15625f, 0.0f};
        f32 y[5];
        u32 i;
        y[0] = h; y[1] = floor_y + 0.22f * z; y[2] = floor_y + 0.17f * z;
        y[3] = floor_y + 0.07f * z; y[4] = floor_y + 0.02f * z;
        GXBegin(0x80, 7, 16);
        for (i = 0; i < 4; ++i) for (k = 0; k < 4; ++k) {
            u32 b = i + (k >> 1);
            q[k][1] = y[b]; col[3] = dx_u8(c[3] * a[b]);
            dx_emit_vertex(q[k], col, none, uv0);
        }
    } else {
        GXBegin(0x80, 7, 4);
        for (k = 0; k < 4; k++) dx_emit_vertex(q[k], col, none, uv0);
    }
    GXEnd();
}
/* the view-space depth just behind both Pokemon (the background's dimming goes there) */
static f32 dm_back_depth(u32 ri, f32 view[3][4])
{
    u8* st = dx_stage(ri);
    f32 best = 5.0f, p[3], v[3];
    u32 ordinary = dx_ordinary_key(dm_key(ri));
    u32 who, k, nwho = ordinary || SW(st, DX_W_MODE) == 3 ? 2 : 1;   /* (a return: its Pokemon alone) */
    for (who = 0; who < nwho; who++) {
        f32 h = who ? SF(st, DX_W_THEIGHT) : SF(st, DX_W_HNOW), d;
        for (k = 0; k < 3; k++) p[k] = (who ? SF(st, DX_W_TFEET + k) : SF(st, DX_W_FEET + k)) + (k == 1 ? 0.5f * h : 0.0f);
        dx_xform(view, p, v);
        d = -v[2] + 0.75f * h;
        if (ordinary) {
            extern f32 colo_move_depth_shift(u32,u32,f32,f32,f32,f32);
            d += colo_move_depth_shift(ri,who,view[2][0],view[2][1],view[2][2],h);
        }
        if (d > best) best = d;
    }
    return best;
}
extern s32 colo_backdrop_on(void);
static u32 dm_stage_away(u32 ri, s32 f)   /* has the script the stage taken away (backdrop.inc draws none then) */
{
    DmScreen S;
    if (!colo_backdrop_on() || !dm_key(ri)) return 0;
    dm_screen(ri, f, &S);
    return S.away != 0;
}
static void dm_draw_back(u32 ri, DxRun* run, f32 view[3][4])
{
    DmScreen S;
    if (!dm_key(ri) || colo_backdrop_on()) return;   /* (the stage itself is darkened: backdrop.inc) */
    dm_screen(ri, run->frame - 1, &S);
    if (S.dim[3] > 0.004f) {
        u8* st = dx_stage(ri);
        f32 z = dm_back_depth(ri, view), floor_y = -4.0f * z;
        if ((SW(dm_stage(ri), DM_SCENE_FX) & 1) && view[1][1] > 0.1f) {
            /* Transform the world's floor plane into the actual display
             * camera. Its intersection with the panel at view Z = -z is
             * horizontal for XD's upright battle cameras. */
            f32 eye_y = -(view[0][1] * view[0][3] + view[1][1] * view[1][3] + view[2][1] * view[2][3]);
            floor_y = (SF(st, DX_W_FEET + 1) - eye_y + z * view[2][1]) / view[1][1];
        }
        S.dim[3] = dx_clamp01(S.dim[3]);
        dm_quad(z, S.dim, 0, 1, floor_y);
    }
}
/* The timeout command swaps model assemblies at 105 and releases at
 * 141. Give its pink spark a halo while both bodies are hidden. Place
 * the light at the base of the shrink, locked to the actual projection. */
static void dm_timeout_light(u8* st, s32 f, f32 view[3][4])
{
    f32 v[3], p[3], gain, wave;
    f32 uv0[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
    u8 inner[4], outer[4] = { 224, 7, 121, 0 }, none[4] = { 0, 0, 0, 0 };
    u32 j, layer;
    if (f < 83 || f >= 160) return;
    for (j = 0; j < 3; ++j) p[j] = SF(st, DX_W_FEET + j);
    p[1] += 0.003f * SF(st, DX_W_HFULL);
    dx_xform(view, p, v);
    if (v[2] >= -0.1f) return;
    gain = dx_clamp01((f32)(f - 83) / 20.f) * dx_clamp01((f32)(160 - f) / 19.f);
    wave = 0.92f + 0.08f * dx_cos((f32)(f - 111) * 0.23f);
    dm_flat_pass(1, 0);   /* a lens flare: the floor must not cut it in half */
    for (layer = 0; layer < 3; ++layer) {
        f32 radius = -v[2] * (layer == 0 ? .21f : layer == 1 ? .108f : .037f) * wave * (.65f + .35f * gain);
        inner[0] = 255; inner[1] = layer == 0 ? 76 : layer == 1 ? 144 : 237;
        inner[2] = 241; inner[3] = dx_u8(gain * (layer == 0 ? .48f : layer == 1 ? .80f : 1.f));
        GXBegin(0xA0, 7, 26);
        dx_emit_vertex(v, inner, none, uv0);
        for (j = 0; j <= 24; ++j) {
            f32 angle = DX_TAU * (f32)j / 24.0f;
            p[0] = v[0] + radius * dx_cos(angle);
            p[1] = v[1] + radius * dx_sin(angle);
            p[2] = v[2];
            dx_emit_vertex(p, outer, none, uv0);
        }
        GXEnd();
    }
}
static void dm_draw_front(u32 ri, DxRun* run, f32 view[3][4])
{
    DmScreen S;
    f32 z;
    const u32 laid = dm_sheet_laid[ri];
    dm_sheet_laid[ri] = 0;
    if (!dm_key(ri)) return;
    dm_screen(ri, run->frame - 1, &S);
    if (S.sheet && laid) return;
    if (SW(dx_stage(ri), DX_W_MODE) == 2 && (SW(dm_stage(ri), DM_SCENE_FX) & 2))
        dm_timeout_light(dx_stage(ri), run->frame - 1, view);
    z = dm_back_depth(ri, view) * 0.5f;
    if (SW(dx_stage(ri),DX_W_MODE)==3 && dx_prefix(dm_key(ri),"gmax-fireball") && !dx_max_script(dx_stage(ri))
        && S.fade[0]+S.fade[1]+S.fade[2]<.42f && S.fade[3]<.95f)
        S.fade[3]*=.29f;
    if (S.fade[3] > 0.004f) { S.fade[3] = dx_clamp01(S.fade[3]); dm_quad(z, S.fade, 0, 0, 0.f); }
}
