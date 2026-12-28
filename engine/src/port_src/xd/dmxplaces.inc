/* Where a move's effect sets stand, turn and grow, as the games' own scripts say it: part of dmxfx.c.
 *
 * For particle files whose placements were written again from the scripts' commands (header flag
 * 0x100): the moves', and the Max Moves', the entrance's and the returns' as soon as
 * their files have it. Older keys keep dx_state_pos.
 *
 * A script counts in centimetres on its own field: from a point of one of the two, or from the middle of the field, +z to
 * the user's side. Sword's two stand 440 apart, a giant target 1,400. Which place of ours that is the host knows
 * (host/move_motion.inc: colo_move_set_find), because it moves the Pokemon by the same rules.
 *
 * In a Max Move the user is always a giant. Sword's giants stand 1,660 from the middle of the field and its others 220
 * (romfs/bin/battle/default_placement: the homes of all of them), so 1,880 or 3,320 apart. One new bit: byte 0x19 | 0x80,
 * the set goes along with its point (c99's own flag); without it it stays where the point was as the command began.
 *
 * What else a command says is in byte 0x05 of an entry of kind 5 (a point) or 9 (a joint of a move's model), with bit 0x80 as
 * the sign that it is written there (then no table of the host has a say): 0x08 it goes along with its point or joint;
 * 0x01, 0x02, 0x04 its x, y, z is not set by the command, the set stays there on that axis (plus the offset given for it);
 * 0x10 (kind 9) it does not take the joint's turn but keeps the script's world axes. An entry of kind 5 may name the tick on
 * which its point counts (0x14, -1: the entry's own first). */

extern double pow(double x, double y);
extern u32 colo_move_set_find(u32 run, u32 who, u32 point, s32 from, s32 to, s32 f, f32 x, f32 y, f32 z, f32 unit);
extern f32 colo_move_set_got(u32 axis);                         /* 0..2 the place found; 3 the field's own unit */
extern f32 colo_move_actor_set(u32 run, u32 who, u32 component, f32 unit);
extern f32 colo_move_set_floor(u32 run, u32 who, s32 from, s32 till, f32 cm, f32 unit);     /* (how much broader a floor is that reaches the other one) */
extern f32 colo_move_set_unit(u32 run, u32 point, s32 from, f32 unit, f32 lens);     /* (born at the user's body while it stands in the target) */
extern void colo_move_set_way(u32 who, s32 from, s32 to, u32 ease, u32 share, f32 z);
extern void colo_move_set_limb(s32 until);
extern u32 colo_move_set_view(u32 run, s32 from, s32 till, f32 x, f32 y, f32 z);
extern u32 colo_dynamax_field_alone(u32 run, s32 from, s32 till);   /* (host/max_points.inc) before a giant: this is seen with the user alone in the picture, so its field is as without one */

static u32 dxq_on(u8* st) { return dx_exact && dx_scripted(st); }

/* the scripts' eases: eleven families, each as begin, end, both */
static f32 dxq_curve(u32 fam, f32 x)
{
    switch (fam) {
    case 0: return 1.0f - dx_cos(x * 1.57079633f);
    case 1: return x * x;
    case 2: return x * x * x;
    case 3: return x * x * x * x;
    case 4: return x * x * x * x * x;
    case 5: return x > 0.0f ? (f32)pow(2.0, 10.0 * ((double)x - 1.0)) : 0.0f;
    case 6: return 1.0f - (x < 1.0f ? dx_sqrt(1.0f - x * x) : 0.0f);
    case 7: return x * x * (2.70158f * x - 1.70158f);
    }
    return x * x * (3.0f - 2.0f * x);
}
static f32 dxq_ease(u32 code, f32 t)
{
    u32 fam = (code - 1) / 3, part = (code - 1) % 3;
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    if (!code || code > 33) return t;
    if (part == 0) return dxq_curve(fam, t);
    if (part == 1) return 1.0f - dxq_curve(fam, 1.0f - t);
    return t < 0.5f ? 0.5f * dxq_curve(fam, 2.0f * t) : 1.0f - 0.5f * dxq_curve(fam, 2.0f - 2.0f * t);
}
static f32 dxq_share(s32 a, s32 b, s32 f, u32 code)
{
    return f >= b ? 1.0f : f <= a ? 0.0f : dxq_ease(code, (f32)(f - a) / (f32)(b - a));
}

static const u8 dxq_node_point[8] = { 0, 15, 5, 13, 6, 11, 11, 15 };    /* Origin Waist upper lower Head RHand ball locator */

/* ---- a Max Move, a return ---- */
static void dm_point_shares(u32 point, f32* up, f32* ahead);
/* `off` centimetres from a point of the user (0) or its target (1), in that one's own axes: the host's answer, by the
 * body's real joints; without one the point's share of the height */
static void dxq_point(u8* st, u32 who, u32 point, s32 a, s32 b, s32 f, const f32* off, f32 unit, f32* p)
{
    f32 org[3], ax[3][3], h, up, ahead;
    u32 k;
    if (colo_move_set_find(dm_cur_ri, who, point, a, b, f, off[0], off[1], off[2], unit)) {
        for (k = 0; k < 3; k++) p[k] = colo_move_set_got(k);
        return;
    }
    dx_who(st, who, org, ax, &h);
    dm_point_shares(point, &up, &ahead);
    if (point == 32) up = 0.0f;     /* (the floor at its home) */
    for (k = 0; k < 3; k++)
        p[k] = org[k] + ax[k][1] * h * up + ax[k][2] * h * ahead + unit * (ax[k][0] * off[0] + ax[k][1] * off[1] + ax[k][2] * off[2]);
}
extern f32 colo_dynamax_aura_at(u32 a, u32 point, u32 k);
extern f32 colo_dynamax_blow(u32 run, f32 unit, u32 what);
extern f32 colo_dynamax_rock(u32 run, f32 unit, u32 what);
static void dxq_pos_max(u8* st, u8* tr, s32 f, DxPose* o)
{
    u32 kind = U8(tr, 4), node = U8(tr, 5), point = U8(tr, 7), k;
    u32 who = SW(st, DX_W_MODE) == 3 && U8(tr, 6) == 1;         /* (a return is about one alone) */
    s32 a = S16(tr, 0), b = S16(tr, 2);
    f32 off[3], org[3], h;
    for (k = 0; k < 3; k++) off[k] = F32(tr, 8 + 4 * k);
    o->extra = 1.0f; o->cam = 0; o->kind = (u8)kind;
    dx_who(st, who, org, o->ax, &h);
    if (dm_cur_ri >= DX_RUNS) {      /* (a giant's own storm, lightning and light: host/gen8_dmxaura.inc) */
        o->unit = colo_dynamax_aura_at(dm_cur_ri - DX_RUNS, point, 3);
        for (k = 0; k < 3; k++)
            o->p[k] = colo_dynamax_aura_at(dm_cur_ri - DX_RUNS, point, k) +
                      o->unit * (o->ax[k][0] * off[0] + o->ax[k][1] * off[1] + o->ax[k][2] * off[2]);
        return;
    }
    if ((U8(tr, 0x19) & 0x0F) && SW(st, DX_W_MODE) == 3) {
        /* What belongs to the whole field: the script's scene laid evenly over ours, home on home. (The file has it as from
         * the target's home, a giant's: the middle is 1,660 before that.) x is to the left of the one who looks to +z. */
        const f32 mine = 1660.0f, its = SW(st, DX_W_TSIZE) == 62 ? 1660.0f : 220.0f, z = off[2] - 1660.0f;
        f32 way[3], u;
        for (k = 0; k < 3; k++) way[k] = SF(st, DX_W_TFEET + k) - SF(st, DX_W_FEET + k);
        way[1] = 0.0f;
        u = dx_len(way) / (mine + its);
        if (!(u > 0.0f)) u = SF(st, DX_W_UG);
        dx_unit(way);
        for (k = 0; k < 3; k++) {
            const f32 left = k == 0 ? -way[2] : k == 2 ? way[0] : 0.0f;    /* (y cross -way) */
            o->p[k] = SF(st, DX_W_FEET + k) + u * ((mine - z) * way[k] + off[0] * left + (k == 1 ? off[1] : 0.0f));
            o->ax[k][0] = left; o->ax[k][1] = k == 1 ? 1.0f : 0.0f; o->ax[k][2] = -way[k];
        }
        o->unit = u;
        return;
    }
    if (kind != 5) point = dxq_node_point[node < 8 ? node : 1];
    o->unit = dx_unit_of(st, who);
    if (kind != 5 || (U8(tr, 0x19) & 0x80) || (node & 0x88) == 0x88) { a = f; b = f - 1; }      /* (goes along: an empty span) */
    else if (S16(tr, 0x14) >= 0) a = S16(tr, 0x14);     /* (its point counts as it was on that tick: a command before the set began) */
    if (who && point == 32 && off[2] > 200.0f && off[2] < 1500.0f && SW(st, DX_W_TSIZE) == 62) {
        /* (what comes out of the floor before a giant: turned to our eye, before what lies there, larger. host/max_points.inc) */
        const f32 more = colo_dynamax_blow(dm_cur_ri, o->unit, 0);
        if (more > 0.0f) {
            const f32 sn = colo_dynamax_blow(dm_cur_ri, o->unit, 1), cs = colo_dynamax_blow(dm_cur_ri, o->unit, 2);
            off[2] = colo_dynamax_blow(dm_cur_ri, o->unit, 3) / more + (off[2] > 750.0f ? 240.0f + (off[2] - 750.0f) * colo_dynamax_blow(dm_cur_ri, o->unit, 4) : off[2] > 510.0f ? off[2] - 510.0f : 0.0f);
            o->unit *= more;
            for (k = 0; k < 3; k++) {
                const f32 ax = o->ax[k][0], az = o->ax[k][2];
                o->ax[k][0] = cs * ax - sn * az; o->ax[k][2] = cs * az + sn * ax;
                o->p[k] = org[k] + o->unit * (o->ax[k][0] * off[0] + o->ax[k][1] * off[1] + o->ax[k][2] * off[2]);
            }
            return;
        }
    }
    /* (what comes out of the floor over the user of Max Rockfall: before its body. host/max_points.inc) */
    if (!who && !point && off[2] > 2400.0f) off[2] += colo_dynamax_rock(dm_cur_ri, o->unit, 0);
    dxq_point(st, who, point, a, b, f, off, o->unit, o->p);
}

static u32 dxq_called(const u8* set, const char* const* names, u32 count)
{
    u32 i, n, k;
    for (n = 0; n < count; n++)
        for (i = 0; i < 40 && set[i]; i++) {
            for (k = 0; names[n][k] && (set[i + k] | 0x20) == (u8)names[n][k]; k++) {}
            if (!names[n][k] && (n || !i || (set[i - 1] | 0x20) != 'w')) return 1;     /* (not white) */
        }
    return 0;
}
/* A blow on a giant: the mark of it stands at the joint it is struck at, deep in a body 100 units wide (Quick Attack at
 * Gigantamax Venusaur: nothing to be seen), while at a normal size it is larger than the body. The host puts what the scripts
 * call a hit, a slash, a claw, a fist, a bite before the body, where the attacker stands. */
static u32 dxq_blow(const u8* set)
{
    static const char* const names[] = { "hit", "slash", "srash", "claw", "punch", "tooth", "kick", "fang", "bite", "impact", "clap" };
    return dxq_called(set, names, sizeof names / sizeof names[0]);
}
/* and what else goes off at the one struck (Hyper Beam's burst, Night Shade's, Frost Breath's) or burns on it. Not
 * what is called a flash: Electrify's is a glow round the body, before it a lamp */
static u32 dxq_burst(const u8* set)
{
    static const char* const names[] = { "bom", "explo", "burst", "break", "damage", "splash", "spark", "df_fire", "after_fire" };
    return dxq_blow(set) || dxq_called(set, names, sizeof names / sizeof names[0]);
}
/* By how much the burst of a blow on the target is tested nearer to the lens than it stands (host/move_motion.inc: a body that would have it under its
 * skin): what stands at a point of the body, not on the ground, in the field or on the way. A little of it stays while it goes, so nothing flickers. */
extern f32 colo_move_set_skin_round(void);
static f32 dxq_skin(const DxRun* run, u8* tracks, u32 nt, u32 tsize, s32 f, const u8* set, const DxPose* cur, f32 was)
{
    extern f32 colo_move_set_skin(u32 run, u32 set, f32 x, f32 y, f32 z, f32 lx, f32 ly, f32 lz, f32 unit);
    u8* t = 0;
    u32 i;
    f32 now;
    for (i = 0; i < nt; i++) {
        u8* q = tracks + dx_trk_stride * i;
        if ((U8(q, 0x18) && U8(q, 0x18) != tsize) || U8(q, 4) == 2) continue;
        if (t && S16(q, 0) > f) break;
        t = q;
    }
    if (!t || cur->kind != 5 || U8(t, 4) != 5 || U8(t, 6) != 1 || (U8(t, 0x19) & 0x0F)) return 0.0f;
    i = U8(t, 7);
    if ((i != 5 && i != 6 && i != 15 && i != 30 && i != 31 && i != 33) || !dxq_burst(set)) return 0.0f;
    now = colo_move_set_skin(dm_cur_ri, (u32)(unsigned long)set, cur->p[0], cur->p[1], cur->p[2], run->campos[0], run->campos[1], run->campos[2], cur->unit * cur->extra);
    return now < was ? was + 0.2f * (now - was) : now;
}
/* What comes down on it from far above (Weather Ball's elements, a stone of Rock Throw): the places it glides through */
static u32 dxq_falls(u8* st, const u8* set)
{
    const u32 n = U8(set, 56);
    u8* t = (u8*)SW(st, DX_W_PLACE_BASE) + U32(set, 60);
    return n > 1 && F32(t, 12) > 250.0f && F32(t + 0x1C * (n - 1), 12) < F32(t, 12) - 100.0f;
}

/* A room for both that hangs on one of them: Trick-or-Treat's sky (600 cm to every side of its user), Blast Burn's (1,000). In the script the
 * other one stands 440 cm away, inside; by a body's measure the wall would pass before it here. */
static int dxq_room(const u8* set) { return dx_prefix(set, "ew567_bg_02") || dx_prefix(set, "ew307_bg"); }

/* What lies on the floor at a body and in the script goes on past the other one or under the lens, and how far from it, cm: measured from
 * the meshes as they are played. Not here: rings, waves and marks of a blow, that belong to one body. */
static f32 dxq_floor(const u8* set)
{
    static const struct { const char* name; s16 cm; } floors[] = {
        { "ew057_base_wave02", 1232 }, { "ew330_base_wave01", 1232 }, { "ew482_ground_Poison", 816 }, { "ew329_under_field", 1882 },
        { "ew523_floorCover", 1230 }, { "ew616_floorCover", 1376 }, { "ew619_at_ground", 745 }, { "ew808_at_zimen_move", 756 },
        { "ew825_at_zimen", 1230 }, { "ew200_zimen", 3577 }, { "ew0905_charge_ground", 635 } };
    u32 i;
    if (set[0] == 'e') for (i = 0; i < sizeof floors / sizeof floors[0]; i++) if (dx_prefix(set, floors[i].name)) return (f32)floors[i].cm;
    return 0.0f;
}
/* Shots whose particles fly to the other one by themselves, straight on from a set that stays at the user, and how far they get, cm (from their
 * own numbers); leaves and blades of air fly on past it: 440, which is how far apart Sword's two stand, about as large as each other.
 * Ours stand 70 to 180 units apart, which is 700 to 2,000 cm by the user's measure, and differ in height: Pin Missile's pins ended half way, high over an
 * Umbreon. Their way is laid to the point at which the target is struck, so they are there when the script has the blow (what its script turns itself,
 * Powder Snow, Razor Leaf, Air Slash, is only made as long). Not in it: what shows one of the two at a time and has a set of its own at the target
 * (Dragon Breath, Strange Steam, String Shot, Seed Bomb, Aurora Beam, Uproar). */
static f32 dxq_flies(const u8* set)
{
    static const struct { const char* name; s16 cm; } shots[] = { { "ew042_at_missile", 425 }, { "ew331_bullet", 474 }, { "ew181_at_snow", 457 },
                                                                  { "ew075_bullet", 440 }, { "ew345_bullet", 440 }, { "ew403_bullet", 440 } };
    u32 i;
    if (set[0] == 'e') for (i = 0; i < sizeof shots / sizeof shots[0]; i++) if (dx_prefix(set, shots[i].name)) return (f32)shots[i].cm;
    return 0.0f;
}
/* a: the tick its place counts from; turned: the script turns it itself; size: its scale along its way */
static void dxq_shoot(s32 a, s32 f, f32 cm, u32 turned, f32 size, DxPose* cur, DxSet* s)
{
    const f32 unit = cur->unit * cur->extra;
    f32 x[3], y[3], z[3], up[3] = { 0.0f, 1.0f, 0.0f }, much;
    u32 k;
    if (!(unit > 1.e-7f) || !colo_move_set_find(dm_cur_ri, 1, 5 | 0x100, a, a, f, 0.0f, 0.0f, 0.0f, unit)) return;
    for (k = 0; k < 3; k++) z[k] = colo_move_set_got(k) - cur->p[k];
    if (turned) z[1] = 0.0f;
    much = dx_len(z) / (cm * unit);
    if (!(much > 0.25f)) return;                         /* (the user stands in the target) */
    dx_unit(z);
    if (!turned && dx_abs(z[1]) < 0.95f) {
        dx_cross(up, z, x); dx_unit(x);
        dx_cross(z, x, y);
        for (k = 0; k < 3; k++) { cur->ax[k][0] = x[k]; cur->ax[k][1] = y[k]; cur->ax[k][2] = z[k]; }
    }
    s->along = size * much; s->slim = 1.0f / much;
}
/* Where a set flies to from the place `tr`, for the host (host/move_motion.inc, mvset_alone): the next command, if it glides to one of the two */
static void dxq_way(u8* st, u8* tr, const u8* set)
{
    u8 *t = tr + dx_trk_stride, *end = (u8*)SW(st, DX_W_PLACE_BASE) + U32(set, 60) + dx_trk_stride * U8(set, 56);
    if (U8(tr, 0x17)) return;
    for (; t < end; t += dx_trk_stride) {
        if (U8(t, 0x18) && U8(t, 0x18) != SW(st, DX_W_TSIZE)) continue;
        if (U8(t, 4) == 5 && U8(t, 0x17) && !(U8(t, 0x19) & 0x0F))
            colo_move_set_way(U8(t, 6) == 1, S16(t, 0), S16(t, 2), U8(t, 0x1A), U8(t, 0x1B), F32(t, 0x10));
        return;
    }
}

/* 1 if another set of the move goes along with the same point of the target while this one lives, as the script says itself */
static u32 dxq_meets(u8* st, u8* tr, const u8* set)
{
    u8 *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *key = (u8*)SW(st, DX_W_PLACE), *ents = pbase + U32(key, 0x24);
    const u32 n = U32(key, 0x20), tsize = SW(st, DX_W_TSIZE);
    const s32 end = S16(set, 0x34) >= 0 ? S16(set, 0x34) : S16(set, 0x32);
    u32 i, k;
    for (i = 0; i < n; i++) {
        u8 *q = ents + 0x50 * i, *t = pbase + U32(q, 0x3C);
        if (q == set || (U8(q, 0x36) && U8(q, 0x36) != tsize) || (S16(q, 0x34) >= 0 ? S16(q, 0x34) : S16(q, 0x32)) <= S16(tr, 0)) continue;
        for (k = 0; k < U8(q, 0x38); k++, t += dx_trk_stride)
            if (!(U8(t, 0x18) && U8(t, 0x18) != tsize) && U8(t, 4) == 5 && (U8(t, 5) & 0x88) == 0x88 && U8(t, 6) == 1 && U8(t, 7) == U8(tr, 7) &&
                !(U8(t, 0x19) & 0x0F) && S16(t, 0) < end) return 1;
    }
    return 0;
}
/* What is put once at the user's mouth, eyes, hands or head goes along with that joint here (host/move_motion.inc, mvset_led): until the
 * script's next word about it or its stop, or, if its particles hang far off in the air (a cloud of powder), until the last of those is out.
 * Not what stands in the field before it (Conversion's wall). At the target only what burns on where a stream arrives that the script lets
 * go along with its head (Flamethrower), and a blow that goes on bursting at its body (mvset_led). 1: the host was asked. */
static u32 dxq_led;                     /* 1: the set placed last goes along so just now (its aim is worked out anew then) */
static void dxq_carried(DxRun* run, u8* st, const u8* set, u32 led);
static f32 dxq_by[4];                   /* the same for a thing of the move that others hang on (dmxmodel.inc, dm_place): by how much; 3: 1 just now */
static u32 dxq_hand(u32 point, const f32* off)      /* one of those points of the user's, and no place far before it */
{
    u32 k;
    if (point != 2 && point != 4 && point != 6 && point != 7 && point != 8 && point != 11 && point != 12) return 0;
    for (k = 0; k < 3; k++) if (dx_abs(off[k]) > 120.0f) return 0;
    return 1;
}
/* ---- the moves of horns ----
 * Sword's scripts know no horn. Megahorn (224) hangs its horn of light on a bare locator 150 cm before the breast of whoever uses it, Horn Leech's antlers (532) stand 60 cm before it, Horn Drill's
 * drill (32) comes out of it, Horn Attack's horn (30) is born at the mouth, the light of Smart Strike (684) and Secret Sword (548) stands over the head and ahead of it. Our Pokemon carry their
 * horns where they like: the light stood beside Heracross's horn and before Wyrdeer's neck. So they take the user's own (host/move_points.inc, mvpt_horn), and where it has none the script's places
 * serve. The camera and all that is at the target stay the script's. */
extern u32 colo_move_point_find(u32 run, u32 who, u32 point);
extern f32 colo_move_point_got(u32 axis);
typedef struct { f32 use, foot[3], way[3], len, light, put[3], led[3], from[3]; } DxqHorn;     /* put, led: where its foot was first, and its way; from: the script's own point now */
/* The user's horn as it is now, until the script's tick `until`; later as it was then (what has left it goes on from there). slot: who asks (a set's number, DX_SETS a thing of the move). 0: none */
static const DxqHorn* dxq_horn(u32 slot, u32 point, s32 until)
{
    static DxqHorn all[DX_STAGES][DX_SETS + 1];
    DxWork* w = dx_w();
    DxqHorn* q = &all[dm_cur_ri < DX_STAGES ? dm_cur_ri : 0][slot < DX_SETS ? slot : DX_SETS];
    const u32 found = w && dm_cur_ri < DX_STAGES ? colo_move_point_find(dm_cur_ri, 0, 0x2000) : 0;
    u32 k;
    if (q->use != colo_move_point_got(8)) { q->use = colo_move_point_got(8); q->len = 0.0f; }
    if (found && (q->len <= 0.0f || w->run[dm_cur_ri].frame <= until)) {
        for (k = 0; k < 3; k++) { q->foot[k] = colo_move_point_got(k); q->way[k] = colo_move_point_got(3 + k); if (q->len <= 0.0f) { q->put[k] = q->foot[k]; q->led[k] = q->way[k]; } }
        q->len = colo_move_point_got(6); q->light = colo_move_point_got(7);
        colo_move_point_find(dm_cur_ri, 0, point);
        for (k = 0; k < 3; k++) q->from[k] = colo_move_point_got(k);
    }
    return q->len > 0.0f ? q : 0;
}
#define DXQ_ALL 0x7FFF
static const struct { char set[16]; u8 point, foot, on; s16 until; } dxq_horns[] = {      /* foot 1: at its foot (dxq_horned has the rest), 0: at its tip; on: the script's way ahead stays */
    { "ew030_muzzle", 2, 0, 0, 0 }, { "ew032_", 5, 0, 1, 0 }, { "ew684_charge", 4, 0, 0, DXQ_ALL }, { "ew548_at_light", 4, 0, 0, DXQ_ALL }, { "ew532_horn", 5, 1, 0, 55 } };
/* 1: a set that the script puts there at the user's own point has its place on the horn. o: where it is by the script */
static u32 dxq_on_horn(DxRun* run, u8* st, u8* tr, const u8* set, const f32* off, f32 unit, DxPose* o)
{
    const u32 at = (u32)(set - ((u8*)SW(st, DX_W_PLACE_BASE) + U32((u8*)SW(st, DX_W_PLACE), 0x24))) / 0x50;
    const DxqHorn* q;
    f32 p[3];
    u32 i, k;
    for (i = 0; i < sizeof dxq_horns / sizeof *dxq_horns; i++) if (dxq_horns[i].point == U8(tr, 7) && dx_prefix(set, dxq_horns[i].set)) break;
    if (i == sizeof dxq_horns / sizeof *dxq_horns || at >= DX_SETS || !(q = dxq_horn(at, U8(tr, 7), dxq_horns[i].until ? dxq_horns[i].until : S16(tr, 0)))) return 0;
    for (k = 0; k < 3; k++) p[k] = q->foot[k] + (dxq_horns[i].foot ? 0.0f : q->len * q->way[k]);
    if (!dxq_horns[i].on) for (k = 0; k < 3; k++) o->p[k] = p[k];
    else if (off[2] < 120.0f) for (k = 0; k < 3; k++) o->p[k] = p[k] + unit * off[2] * o->ax[k][2];
    else for (k = 0; k < 3; k++) o->p[k] += p[k] - q->from[k] - unit * off[1] * o->ax[k][1];          /* (it flies as far as it did) */
    for (k = 0; k < 3; k++) dxq_by[k] = dxq_horns[i].until ? q->foot[k] - q->put[k] : 0.0f;
    if (dxq_horns[i].until) dxq_carried(run, st, set, 2);
    return 1;
}
static u32 dxq_beside(DxRun* run, u8* st, u8* tr, const u8* set);
/* A set's record, 0 if the file has none. run->set[..].pset has its number from its start on; before that it is what the move before left there
 * (asked of a set that comes a few ticks later, dxq_beside: it read past the file's end and crashed in Salt Cure) */
static u8* dxq_pset(const DxRun* run, u8* blob, const u8* set, u32 at)
{
    const u32 n = U32(blob, 0x08);
    u32 i, k;
    if (run->set[at].on) return dx_pset(blob, run->set[at].pset);
    for (i = 0; i < n; i++) {
        u8* ps = dx_pset(blob, i);
        for (k = 0; k < 47 && ps[k] == set[k] && set[k]; k++) {}
        if (ps[k] == set[k]) return ps;
    }
    return 0;
}
static u32 dxq_limb(DxRun* run, u8* st, u8* tr, const u8* set)
{
    extern double pow(double x, double y);
    const u32 point = U8(tr, 7), place = U8(tr, 0x19) & 0x0F;
    u8 *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *blob = (u8*)SW(st, DX_W_BLOB), *key = (u8*)SW(st, DX_W_PLACE);
    u8 *t = tr + dx_trk_stride, *end = pbase + U32(set, 60) + dx_trk_stride * U8(set, 56), *x = pbase + U32(set, 64), *ps;
    const u32 at = (u32)(set - (pbase + U32(key, 0x24))) / 0x50;
    const u32 target = U8(tr, 6) == 1, struck = target && (point == 5 || point == 15 || point == 30 || point == 31 || point == 33);
    u32 blow = 0;
    s32 until = S16(set, 0x34), last = -1, out = 0;
    f32 wide = 0.0f;
    u32 i, k, n, all = 0, stand = 0;
    if (U8(tr, 4) != 5 || (U8(tr, 5) & 0x8F) != 0x80 || U8(tr, 0x17) || (place && place != 3) || at >= DX_SETS) return 0;
    if (point != 2 && point != 4 && point != 6 && point != 7 && point != 8 && (target ? !struck : point != 11 && point != 12)) return 0;
    for (k = 0; k < 3; k++) if (dx_abs(F32(tr, 8 + 4 * k)) > 120.0f) return 0;
    if (target && (place || point > 8 || !dxq_meets(st, tr, set))) {
        if (!struck || place || SW(st, DX_W_TSIZE) == 62) return 0;
        blow = dxq_blow(set);
        if (!blow) return dxq_beside(run, st, tr, set);
    }
    if (until < 0) until = 0x7FFF;
    for (; t < end; t += dx_trk_stride) {
        if (U8(t, 0x18) && U8(t, 0x18) != SW(st, DX_W_TSIZE)) continue;
        if (S16(t, 0) < until) until = S16(t, 0);
        break;
    }
    for (i = 0; i < U8(set, 57); i++) for (k = 0; k < 3; k++) if (F32(x + 0x14 * i, 4 + 4 * k) > wide) wide = F32(x + 0x14 * i, 4 + 4 * k);
    ps = dxq_pset(run, blob, set, at);
    if (!ps) return 0;
    n = U16(ps, 0x32);
    for (i = 0; i < n; i++) {
        u8* r = dx_rec(blob, U16(ps, 0x30) + i);
        const f32 life = U8(r, R_INFINITE) || S32(r, R_LIFE) > 200 ? 200.0f : (f32)S32(r, R_LIFE), air = F32(r, R_AIR_RES);
        f32 v = 0.0f;
        s32 to;
        if (S16(r, R_PARENT) != -1) continue;
        for (k = 0; k < 3; k++) if (dx_abs(F32(r, R_VEL_DIR + 4 * k)) > v) v = dx_abs(F32(r, R_VEL_DIR + 4 * k));
        v = dx_abs(F32(r, R_VEL_ALL)) + v * dx_abs(F32(r, R_VEL_DIR_SCALE));
        v *= (air < 0.9999f && air > 0.0f ? (1.0f - (f32)pow((double)air, (double)life)) / (1.0f - air) : life) * (wide > 0.0f ? wide : 1.0f);
        to = U8(r, R_ONE_TIME) ? S32(r, R_EMIT_START) + S32(r, R_EMIT_DURATION) : 0x7FFF;
        all++;
        if (to > out) out = to;
        if (U8(r, R_FOLLOW) == 1) { if (v < 30.0f) stand++; continue; }
        if (v < 150.0f || life < 45.0f) continue;           /* (what is gone in less than a second does not show that it goes along) */
        if (to > last) last = to;
    }
    if (F32(tr, 0x10) > 50.0f && 2 * stand >= all) return 0;
    if (target && out < (blow ? 16 : 40)) return 0;
    if (blow && out < 0x7FFF && S16(set, 0x30) + out < until) until = S16(set, 0x30) + out;
    if (last >= 0 && last < 0x7FFF) {
        last += S16(set, 0x30) - (U8(set, 0x37) > 1 ? (s32)U8(set, 0x37) : 0);
        if (last < until) until = last;
    }
    if (until <= S16(tr, 0)) return 0;
    colo_move_set_limb(blow ? until | 0x10000 : until);      /* (MVL_BLOW) */
    return 1;
}
/* What the script puts beside such a blow, at the same point of the target within 16 ticks of it and no more than 20 cm off, goes along by the
 * blow's own answer: the end of a beam that goes on (Blue Flare's; the fire on the head that is thrown back went up with it, and the beam ended
 * at the feet), a second cloud. Not what has another command to come, nor what is out within 16 ticks. */
static u32 dxq_beside(DxRun* run, u8* st, u8* tr, const u8* set)
{
    u8 *pbase = (u8*)SW(st, DX_W_PLACE_BASE), *blob = (u8*)SW(st, DX_W_BLOB), *key = (u8*)SW(st, DX_W_PLACE), *ents = pbase + U32(key, 0x24), *ps;
    u8 *t = tr + dx_trk_stride, *end = pbase + U32(set, 60) + dx_trk_stride * U8(set, 56);
    const u32 n = U32(key, 0x20), tsize = SW(st, DX_W_TSIZE), at = (u32)(set - ents) / 0x50;
    s32 out = 0;
    u32 i, k, m;
    for (; t < end; t += dx_trk_stride) if (!U8(t, 0x18) || U8(t, 0x18) == tsize) return 0;
    ps = dxq_pset(run, blob, set, at);
    if (!ps) return 0;
    for (i = 0, m = U16(ps, 0x32); i < m; i++) {
        u8* r = dx_rec(blob, U16(ps, 0x30) + i);
        const s32 to = U8(r, R_ONE_TIME) ? S32(r, R_EMIT_START) + S32(r, R_EMIT_DURATION) : 0x7FFF;
        if (S16(r, R_PARENT) == -1 && to > out) out = to;
    }
    if (out < 16) return 0;
    for (i = 0; i < n && i < DX_SETS; i++) {
        u8* q = ents + 0x50 * i;
        if (q == set || (U8(q, 0x36) && U8(q, 0x36) != tsize) || !dxq_blow(q)) continue;
        t = pbase + U32(q, 0x3C);
        for (k = 0; k < U8(q, 0x38) && U8(t, 0x18) && U8(t, 0x18) != tsize; k++) t += dx_trk_stride;
        if (k == U8(q, 0x38) || U8(t, 4) != 5 || (U8(t, 5) & 0x8F) != 0x80 || U8(t, 6) != 1 || U8(t, 7) != U8(tr, 7) || U8(t, 0x17) || (U8(t, 0x19) & 0x0F)) continue;
        if (S16(t, 0) - S16(tr, 0) > 16 || S16(tr, 0) - S16(t, 0) > 16) continue;
        for (k = 0; k < 3; k++) if (dx_abs(F32(t, 8 + 4 * k) - F32(tr, 8 + 4 * k)) > 20.0f) break;
        if (k == 3 && dxq_limb(run, st, t, q)) return 1;
    }
    return 0;
}
/* What our joint carries a set by is no movement of the script's. A particle that takes over a share of its set's speed (Secret Sword's halo:
 * five times it, the other way), is let out by the way its set goes or looks along it must not know of it: the places a step ago of the set and
 * of its emitters go along. by: how far it is carried now, 0: not at all (each command of the set's list says it anew, the last one counts). */
static void dxq_carry(DxWork* w, u8* blob, s16 ii, const f32* d)
{
    DxInst* e = &w->inst[ii];
    u8* r = dx_rec(blob, e->rec);
    s16 pi;
    u32 k;
    for (k = 0; k < 3; k++) e->pm[k][3] += d[k];
    for (pi = e->first_p; pi >= 0; pi = w->pool[pi].next) {
        DxP* p = &w->pool[pi];
        if (p->has_bm && U8(r, R_FOLLOW) == 1) continue;
        for (k = 0; k < p->nkid; k++) if (p->kid[k] >= 0) dxq_carry(w, blob, p->kid[k], d);
    }
}
static void dxq_carried(DxRun* run, u8* st, const u8* set, u32 led)       /* (led 2: by dxq_by) */
{
    static f32 by[DX_STAGES][DX_SETS][3];
    u8 *key = (u8*)SW(st, DX_W_PLACE), *blob = (u8*)SW(st, DX_W_BLOB);
    const u32 at = (u32)(set - ((u8*)SW(st, DX_W_PLACE_BASE) + U32(key, 0x24))) / 0x50;
    DxWork* w = dx_w();
    f32 d[3];
    u32 k;
    s16 t;
    if (at >= DX_SETS || dm_cur_ri >= DX_STAGES || !w) return;
    for (k = 0; k < 3; k++) { const f32 now = led == 2 ? dxq_by[k] : led ? colo_move_set_got(7 + k) : 0.0f; d[k] = now - by[dm_cur_ri][at][k]; by[dm_cur_ri][at][k] = now; }
    if (!run->set[at].on || (d[0] == 0.0f && d[1] == 0.0f && d[2] == 0.0f)) return;
    for (k = 0; k < 3; k++) run->set[at].was[k] += d[k];
    for (t = run->set[at].tops; t >= 0; t = w->inst[t].next) dxq_carry(w, blob, t, d);
}

/* What the script puts in the field for a picture of one of the two alone (host/move_motion.inc, colo_move_set_view): 1 if it has its place
 * from there. The place it glides to decides for both. Beside models of the move that stand there it keeps their measure. */
static u8* dm_key(u32 ri);
static u8* dm_obj(u32 ri, u32 i);
static u32 dxq_view(u8* st, u8* tr, const u8* set, f32 x, f32 y, f32 z, DxPose* o)
{
    u8 *t = tr + dx_trk_stride, *end = (u8*)SW(st, DX_W_PLACE_BASE) + U32(set, 60) + dx_trk_stride * U8(set, 56), *key = dm_key(dm_cur_ri);
    s32 at = S16(tr, 0);
    u32 i;
    for (i = 0; key && i < U32(key, 0x20); i++) if (S16(dm_obj(dm_cur_ri, i), 2) >= 0) return 0;
    if (U8(tr, 0x17)) at = S16(tr, 2);
    else for (; t < end; t += dx_trk_stride) {
        if (U8(t, 0x18) && U8(t, 0x18) != SW(st, DX_W_TSIZE)) continue;
        if (U8(t, 0x17) && (U8(t, 0x19) & 0x0F) == 1) at = S16(t, 2);
        break;
    }
    if (!colo_move_set_view(dm_cur_ri, at, S16(set, 0x34) >= 0 ? S16(set, 0x34) : S16(set, 0x32), x, y, z)) return 0;
    for (i = 0; i < 3; i++) o->p[i] = colo_move_set_got(i);
    o->unit = colo_move_set_got(3);
    return 1;
}

/* one entry's place at frame f; `till`: the frame on which the script lets the set go again (or f), from then on it stays */
static void dxq_pos(DxRun* run, u8* st, u8* tr, s32 f, s32 till, DxPose* o, const u8* set)
{
    u32 kind = U8(tr, 4), node = U8(tr, 5), who = U8(tr, 6) == 1, point = U8(tr, 7), place = U8(tr, 0x19), k, found;
    u32 giant = SW(st, DX_W_TSIZE) == 62;
    s32 a = S16(tr, 0), b = S16(tr, 2);
    f32 off[3], org[3], h, unit;
    dxq_led = 0;
    dxq_carried(run, st, set, 0);
    if (kind == 9 && (node & 0x80) && SW(st, DX_W_MODE) == 3) {     /* a joint of a move's model: along with it, or once (Clanging Scales' beams) */
        for (k = 0; k < 4; k++) dxq_by[k] = 0.0f;
        dx_state_pos(run, st, tr, (node & 8) || f < a ? till : a, o, set);
        if (dxq_by[0] != 0.0f || dxq_by[1] != 0.0f || dxq_by[2] != 0.0f) dxq_carried(run, st, set, 2);
        dxq_led = dxq_by[3] > 0.0f;
        {   /* Its offset is in the world's axes (a target that faces the user), also when it takes the joint's turn: Moongeist Beam and
             * Steel Roller write opposite ones for the two sides, though their locators turn with the side. 0x10: its own axes too. */
            f32 w[3][3];
            dx_who(st, 1, org, w, &h);
            for (k = 0; k < 9; k++) o->p[k / 3] += o->unit * (w[k / 3][k % 3] - o->ax[k / 3][k % 3]) * F32(tr, 8 + 4 * (k % 3));
            if (node & 0x10) for (k = 0; k < 9; k++) o->ax[k / 3][k % 3] = w[k / 3][k % 3];
        }
        return;
    }
    if ((kind != 5 && kind != 1 && kind != 3 && kind != 4) || SW(st, DX_W_MODE) == 1) { dx_state_pos(run, st, tr, till, o, set); return; }
    if (!dx_is_move(st)) { dxq_pos_max(st, tr, till, o); return; }
    if (kind == 5 && (node & 0x80)) {
        if (S16(tr, 0x14) >= 0) a = S16(tr, 0x14);
        if (!(node & 8)) point |= 0x100;
        else if (till < f) { point |= 0x100; a = till; }            /* (let go: it stays where its point was then) */
        else point |= 0x300;
    }
    for (k = 0; k < 3; k++) off[k] = F32(tr, 8 + 4 * k);
    o->extra = 1.0f; o->cam = 0; o->kind = (u8)kind;
    dx_who(st, who, org, o->ax, &h);
    unit = colo_move_actor_set(dm_cur_ri, who, 3, SF(st, DX_W_UG));
    if (who && giant && (U8(set, 54) == 62 || U8(tr, 0x18) == 62)) unit = colo_move_actor_set(dm_cur_ri, 1, 5, unit);   /* (made for a giant: its centimetres) */
    if (kind != 5) point = dxq_node_point[node < 8 ? node : 1];
    if ((place == 4 || (who && (place == 1 || place == 2))) && colo_move_turned())      /* (the field's own axes, whichever way that one is turned) */
        for (k = 0; k < 3; k++) {
            const f32 way = who ? -1.0f : 1.0f;
            o->ax[k][0] = way * SF(st, DX_W_EX + k); o->ax[k][2] = way * SF(st, DX_W_EZ + k);
        }
    if (place == 1 || place == 2) {
        /* From the middle of the field. The file counts from the target's home there (250 or 700), but from where the
         * script has moved one of the two to in Glacial Lance (from 123) and Dragon Ascent's flight (the user). */
        if (!who || (place == 1 && a >= 123 && dx_prefix(set, "ew824"))) { point &= 0x300; place = 0; }
        else {
            f32 z = off[2] - (place == 1 ? 250.0f : 700.0f);
            if (place == 1 && !giant && a == b && off[0] == 0.0f && off[1] == 0.0f && z == 0.0f) {
                /* The script puts it a share of the way from the middle of its field to the target, at once: 80, 130 and 160 per cent for the
                 * blows of Grass Knot, which go through the body and over it. Its middle is 220 cm before the target's home. From ours, which
                 * is farther off, 130 per cent was twice as far behind the body: so it is counted from 220 of that body's centimetres. */
                u8 *t = tr + dx_trk_stride, *end = (u8*)SW(st, DX_W_PLACE_BASE) + U32(set, 60) + dx_trk_stride * U8(set, 56);
                while (t < end && U8(t, 0x18) && U8(t, 0x18) != SW(st, DX_W_TSIZE)) t += dx_trk_stride;
                if (t < end && U8(t, 0x17) && U8(t, 6) == 1 && S16(t, 0) == a && S16(t, 2) == a && U8(t, 0x1B) && U8(t, 0x1B) != 100) {
                    for (k = 0; k < 3; k++) o->p[k] = org[k] + 220.0f * unit * o->ax[k][2];
                    o->unit = unit;
                    return;
                }
            }
            if (place == 1 && !giant && dxq_view(st, tr, set, off[0], off[1], z, o)) return;
            if (place == 1 && dx_abs(off[0]) < 150.0f && dx_abs(z) > 120.0f && dx_abs(z) < 380.0f && a == b) {
                /* It stands at one of the two (Defog's feathers, the stones round the target): there, in that one's size. */
                u32 at = z < 0.0f;
                f32 sg = at ? 1.0f : -1.0f;
                if (!at) unit = colo_move_actor_set(dm_cur_ri, 0, 3, SF(st, DX_W_UG));
                if (colo_move_set_find(dm_cur_ri, at, 32 | (point & 0x100), a, b, f, sg * off[0], off[1], sg * z + 220.0f, unit)) {   /* (32: the ground at its home) */
                    for (k = 0; k < 3; k++) o->p[k] = colo_move_set_got(k);
                    o->unit = unit;
                    return;
                }
            }
            colo_move_set_find(dm_cur_ri, 2, place == 2 ? 1 : giant && colo_dynamax_field_alone(dm_cur_ri, S16(set, 0x30), S16(set, 0x34) >= 0 ? S16(set, 0x34) : S16(set, 0x32)) ? 0x1000 : 0,
                               a, b, f, off[0], off[1], z, unit);
            unit = colo_move_set_got(3);
            for (k = 0; k < 3; k++) o->p[k] = colo_move_set_got(k);
            o->unit = unit;
            return;
        }
    }
    if (place == 4) {                                           /* the middle of the user's or the target's side (c100): two on it */
        colo_move_set_find(dm_cur_ri, 3 + who, giant, a, b, f, off[0], off[1], off[2], unit);
        o->unit = colo_move_set_got(3);
        for (k = 0; k < 3; k++) o->p[k] = colo_move_set_got(k);
        return;
    }
    if (place == 3 && !giant) off[2] /= 2.8f;                   /* (the file's lane / 1,400; the script's own number) */
    if (who && dxq_blow(set)) point |= 0x400;
    if (who && giant && dxq_falls(st, set)) point |= 0x800;
    if (dxq_room(set)) { const f32 lane = colo_move_actor_set(dm_cur_ri, who, 6, unit); if (lane > unit) unit = lane; }
    if (!who) unit = colo_move_set_unit(dm_cur_ri, point, a, unit, run->shot);
    dxq_way(st, tr, set);
    k = dxq_limb(run, st, tr, set);
    found = colo_move_set_find(dm_cur_ri, who, point, a, b, f, off[0], off[1], off[2], unit);
    dxq_led = colo_move_set_got(5) > 0.0f;
    if (k) dxq_carried(run, st, set, 1);
    if (found && colo_move_set_got(3) > 0.0f && colo_move_set_got(3) < unit) o->extra = colo_move_set_got(3) / unit;   /* (high over a big body: lower, and as much smaller) */
    for (k = 0; k < 3; k++)
        o->p[k] = found ? colo_move_set_got(k)
                        : org[k] + o->ax[k][1] * h * dx_point_h(point & 0xFF) + unit * (o->ax[k][0] * off[0] + o->ax[k][1] * off[1] + o->ax[k][2] * off[2]);
    o->unit = unit;
    if (!who && kind == 5) dxq_on_horn(run, st, tr, set, off, unit, o);
    if (found && colo_move_set_got(6) != 0.0f) {   /* (the sky over the user, leaning towards our lens: colo_move_set_find) */
        const f32 s1 = dx_sin(colo_move_set_got(6)), c1 = dx_cos(colo_move_set_got(6));
        for (k = 0; k < 3; k++) { const f32 y = o->ax[k][1], z = o->ax[k][2]; o->ax[k][2] = c1 * z + s1 * y; o->ax[k][1] = c1 * y - s1 * z; }
    }
    if (!who) {   /* (Population Bomb's shield before the family: see dx_state_pos) */
        extern int colo_dmxfx_family_shield(u32 run);
        if (colo_dmxfx_family_shield(dm_cur_ri)) {
            o->unit *= 1.96f;
            for (k = 0; k < 3; k++) o->p[k] += h * (0.25f * o->ax[k][1] - 0.13f * o->ax[k][0]);
        }
    }
}

/* What hangs still in the sky over one of the two in a Max Move (the storm clouds of Max Lightning, Stun Shock and Max
 * Hailstorm, Starfall's stars). Sword's camera looks up at it; ours keeps the Pokemon in the picture. So it hangs no higher
 * than our picture reaches (DX_W_USKY, from the host), and is as much smaller: from the ground under it it looks the same.
 * What falls or flies from up there still comes from outside the picture, as in the source. */
static void dxq_sky(u8* st, u8* tracks, u32 nt, u32 tsize, DxPose* o)
{
    f32 org[3], ax[3][3], h, high = 0.0f, top, y;
    u32 i, k, n = 0, who = 0;
    if (SW(st, DX_W_MODE) != 3 || !dx_max_script(st)) return;
    for (i = 0; i < nt; i++) {
        u8* tr = tracks + dx_trk_stride * i;
        if (U8(tr, 0x18) && U8(tr, 0x18) != tsize) continue;
        if (U8(tr, 4) != 5 || (U8(tr, 0x19) & 0x0F)) return;
        if (n++ && (F32(tr, 12) != high || (u32)(U8(tr, 6) == 1) != who)) return;
        high = F32(tr, 12); who = U8(tr, 6) == 1;
    }
    if (high < 1500.0f) return;
    dx_who(st, who, org, ax, &h);
    top = SF(st, DX_W_USKY + who); y = o->p[1] - org[1];
    if (!(top > 0.0f) || !(y > top)) return;
    for (k = 0; k < 3; k++) o->p[k] = org[k] + top / y * (o->p[k] - org[k]);
    o->unit *= top / y;
}

/* A sky that closes round the middle of the field, before a giant: how much larger the set is there (host/max_points.inc). It is known by its meshes: at least 9 m
 * to every side, round, and about as high over its widest ring as it is wide. (Not so the hills, floors and waves of such a set: they go along with it.) */
extern f32 colo_dynamax_dome(u32 run, f32 x, f32 y, f32 z, f32 wide, f32 rise, s32 from, s32 till);
static void dxq_shell(u8* blob, DxSet* s, const f32* size)
{
    const u8* pse = dx_pset(blob, s->pset);
    u32 j, i, k;
    s->shell[0] = -1.0f; s->shell[1] = 0.0f;
    for (j = 0; j < U16(pse, 0x32); j++) {
        u8 *r = dx_rec(blob, U16(pse, 0x30) + j), *me = dx_mesh(blob, S16(r, R_MESH));
        f32 em[3][4], own[3][3], turn[3], far = 0.0f, side[2] = { 0.0f, 0.0f }, lo = 1e18f, hi = -1e18f, ring = 0.0f, top;
        u32 pass, n = 0;
        if (!me || !U32(me, 0) || S16(r, R_PARENT) != -1 || U8(r, R_BILLBOARD) != 3) continue;
        for (k = 0; k < 3; k++) turn[k] = U8(r, R_ROT_AXES + k) ? F32(r, R_ROT_INIT + 4 * k) : 0.0f;
        dx_srt((f32*)(r + R_EM_SCALE), (f32*)(r + R_EM_ROT), (f32*)(r + R_EM_TRANS), em);
        dx_euler(turn[0], turn[1], turn[2], own);
        for (pass = 0; pass < 2; pass++) for (i = 0; i < U32(me, 0); i++) {
            const f32* v = (f32*)(blob + U32(me, 8)) + 10 * i;
            f32 a[3], b[3], p[3], w;
            for (k = 0; k < 3; k++) a[k] = F32(r, R_SIZE + 4 * k) * (v[k] + (k < 2 ? 0.5f * F32(r, R_PIVOT + 4 * k) : 0.0f));
            for (k = 0; k < 3; k++) b[k] = own[k][0] * a[0] + own[k][1] * a[1] + own[k][2] * a[2];
            for (k = 0; k < 3; k++) p[k] = size[k] * (em[k][0] * b[0] + em[k][1] * b[1] + em[k][2] * b[2] + em[k][3]);
            w = dx_sqrt(p[0] * p[0] + p[2] * p[2]);
            if (pass) { if (w >= 0.98f * far) { ring += p[1]; n++; } continue; }
            if (w > far) far = w;
            if (dx_abs(p[0]) > side[0]) side[0] = dx_abs(p[0]);
            if (dx_abs(p[2]) > side[1]) side[1] = dx_abs(p[2]);
            if (p[1] < lo) lo = p[1];
            if (p[1] > hi) hi = p[1];
        }
        ring /= (f32)n;
        top = hi - ring > ring - lo ? hi - ring : ring - lo;
        if (far < 900.0f || side[0] < 0.9f * far || side[1] < 0.9f * far || top < 0.66f * far || top > 1.5f * far || far < s->shell[0]) continue;
        s->shell[0] = far; s->shell[1] = ring;
    }
}
static f32 dxq_dome(u8* blob, DxSet* s, const u8* ent, const u8* tracks, const u8* scales, const DxPose* o)
{
    u32 i, k, n = 0;
    for (i = 0; i < U8(ent, 0x38); i++) {
        const u8* tr = tracks + dx_trk_stride * i;
        if (U8(tr, 0x18) && U8(tr, 0x18) != 62) continue;
        if (U8(tr, 4) != 5 || U8(tr, 6) != 1 || (U8(tr, 0x19) & 0x0F) < 1 || (U8(tr, 0x19) & 0x0F) > 2) return 1.0f;
    }
    if (s->shell[0] == 0.0f) {
        f32 size[3] = { 1.0f, 1.0f, 1.0f };
        for (i = 0; i < U8(ent, 0x39); i++) {
            const u8* x = scales + 0x14 * i;
            if (U8(x, 0x10) && U8(x, 0x10) != 62) continue;
            for (k = 0; k < 3; k++) if (!n || F32(x, 4 + 4 * k) > size[k]) size[k] = F32(x, 4 + 4 * k);
            n++;
        }
        dxq_shell(blob, s, size);
    }
    if (s->shell[0] < 0.0f) return 1.0f;
    return colo_dynamax_dome(dm_cur_ri, o->p[0], o->p[1], o->p[2], s->shell[0] * o->unit, s->shell[1] * o->unit, S16(ent, 0x30), S16(ent, 0x32));
}

/* the lists of a set: { u16 turns, arcs, aims, 0 }, turns 0x14, arcs 0x18, aims 0x0C bytes each; 0: it has none */
static u8* dxq_lists(u8* st, u8* pbase, u32 entry)
{
    u8* place = (u8*)SW(st, DX_W_PLACE);
    u32 at = place ? U32(place, 0x2C) : 0, off;
    if (!at) return 0;
    off = U32(pbase, at + 4 * entry);
    return off ? pbase + off : 0;
}
/* turned over time: degrees, absolute, in the axes the place gives the set then */
static void dxq_turns(u8* q, u32 tsize, s32 f, f32* rot)
{
    u32 n = U16(q, 0), i, k, have = 0;
    u8* t = q + 8;
    f32 v[3];
    for (k = 0; k < 3; k++) v[k] = rot[k] / 0.017453293f;
    for (i = 0; i < n; i++, t += 0x14) {
        s32 a = S16(t, 0), b = S16(t, 2);
        if (U8(t, 0x10) && U8(t, 0x10) != tsize) continue;
        if (a > f && have) break;
        {
            f32 s = have ? dxq_share(a, b, f, U8(t, 0x11)) : 1.0f;
            for (k = 0; k < 3; k++) v[k] += (F32(t, 4 + 4 * k) - v[k]) * s;
        }
        have = 1;
    }
    for (k = 0; k < 3; k++) rot[k] = v[k] * 0.017453293f;
}
/* swings beside its way (the flight of a thrown ball): of each axis the one that began last counts */
static void dxq_arcs(u8* q, u32 tsize, s32 f, DxPose* cur, f32 R[3][3])
{
    u32 n = U16(q, 2), i, k;
    u8* t = q + 8 + 0x14 * U16(q, 0);
    f32 v[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (i = 0; i < n; i++, t += 0x18) {
        s32 a = S16(t, 0), b = S16(t, 2);
        u32 ax = U8(t, 0x15) & 3;
        f32 s;
        if ((U8(t, 0x14) && U8(t, 0x14) != tsize) || a > f) continue;
        s = dxq_share(a, b, f, 0);
        v[ax] = (F32(t, 4) + (F32(t, 8) - F32(t, 4)) * s) * dx_sin(DX_TAU * (F32(t, 12) + (F32(t, 16) - F32(t, 12)) * s));
    }
    for (k = 0; k < 3; k++) {
        f32 side = cur->ax[k][0] * R[0][0] + cur->ax[k][1] * R[1][0] + cur->ax[k][2] * R[2][0];
        cur->p[k] += cur->unit * (v[0] * cur->ax[k][0] + v[1] * cur->ax[k][1] + v[2] * cur->ax[k][2] + v[3] * side);
    }
}
/* A turn that comes from places (entries of 0x0C bytes: from, to, who, point, size condition, 0x07, and a word of bits). It is
 * worked out on the command's own ticks, from where the set is then, and stays however the set flies on.
 * who 0 or 1: its z looks at that point of the user or the target, bit 2 of the word up and down too, without it only about the
 * vertical (Sword's c106, Scarlet's SetRotationtoTarget), bit 1: and the word's upper half, tenths of a degree, further about
 * the vertical. who 2: no longer, a place has turned the set anew. who 3: its y points along its own way (c114: the meteors of
 * Meteor Assault leave their tails at their -y). 0x07 = 1: the set's own turn counts too, in the axes it now has. */
static void dxq_aims(u8* st, u8* q, u32 tsize, s32 f, DxSet* s, DxPose* cur, f32* rot)
{
    u32 n = U16(q, 4), i, k, at = 0, way;
    u8 *t = q + 8 + 0x14 * U16(q, 0) + 0x18 * U16(q, 2), *hit = 0;
    f32 x[3], y[3], z[3], up[3] = { 0.0f, 1.0f, 0.0f };
    for (i = 0; i < n; i++, t += 0x0C) if ((!U8(t, 6) || U8(t, 6) == tsize) && S16(t, 0) <= f) { hit = t; at = i + 1; }
    if (!hit || U8(hit, 4) == 2) return;
    way = U8(hit, 4) == 3;
    if (s->aimed != at || f <= S16(hit, 2) || (dxq_led && !way)) {
        if (way) {
            for (k = 0; k < 3; k++) { z[k] = s->seen ? cur->p[k] - s->was[k] : 0.0f; s->was[k] = cur->p[k]; }
            s->seen = 1;
        } else if (!dx_is_move(st)) {
            const f32 on[3] = { 0.0f, 0.0f, 0.0f };
            dxq_point(st, SW(st, DX_W_MODE) == 3 && U8(hit, 4) == 1, U8(hit, 5), S16(hit, 0), S16(hit, 2), f, on, cur->unit, z);
            for (k = 0; k < 3; k++) z[k] -= cur->p[k];
        } else {
            if (!colo_move_set_find(dm_cur_ri, U8(hit, 4) == 1, U8(hit, 5) | 0x100, S16(hit, 0), S16(hit, 2), f, 0.0f, 0.0f, 0.0f, cur->unit)) return;
            for (k = 0; k < 3; k++) z[k] = colo_move_set_got(k) - cur->p[k];
        }
        if (!way && !(U16(hit, 10) & 2)) z[1] = 0.0f;
        if (dx_len(z) >= (way ? 0.0005f : 0.05f)) {
            dx_unit(z);
            for (k = 0; k < 3; k++) s->aim[k] = z[k];
            s->aimed = (u16)at;
        }
    }
    if (s->aimed != at) return;                             /* (nothing to look at yet) */
    for (k = 0; k < 3; k++) z[k] = s->aim[k];
    if (way) {
        const f32 flat = dx_sqrt(z[0] * z[0] + z[2] * z[2]);
        for (k = 0; k < 3; k++) y[k] = z[k];
        x[0] = flat > 0.001f ? y[2] / flat : 1.0f; x[1] = 0.0f; x[2] = flat > 0.001f ? -y[0] / flat : 0.0f;
        dx_cross(x, y, z);
    } else {
        if (dx_abs(z[1]) > 0.999f) { up[0] = 1.0f; up[1] = 0.0f; }
        dx_cross(up, z, x); dx_unit(x);
        dx_cross(z, x, y);
    }
    if (!way && (U16(hit, 10) & 1)) {                       /* and some degrees on from there */
        const f32 turn = 0.1f * 0.017453293f * (f32)S16(hit, 8), c = dx_cos(turn), s1 = dx_sin(turn);
        f32* v[3];
        v[0] = x; v[1] = y; v[2] = z;
        for (k = 0; k < 3; k++) { const f32 to = c * v[k][0] + s1 * v[k][2]; v[k][2] = c * v[k][2] - s1 * v[k][0]; v[k][0] = to; }
    }
    for (k = 0; k < 3; k++) { cur->ax[k][0] = x[k]; cur->ax[k][1] = y[k]; cur->ax[k][2] = z[k]; }
    if (!U8(hit, 7)) rot[0] = rot[1] = rot[2] = 0.0f;
}
/* What lies on the user's horn is turned as that is. Megahorn's light: the locator looks along the horn (dmxmodel.inc, dm_horned), so what hangs on it does not look level at the target, and the light's own
 * swing, which comes down as the source's head does, is left out: this horn has its own (dmxfields.inc, dxf_step). When it flies (74) it comes round to the target within eight ticks. Horn Leech's antlers
 * (139 cm high, their middle at 0) stand with their root on the horns' foot and are as large as those; from 50 on they come to the script's own pose, in which they fly over. */
static void dxq_horned(u8* st, const u8* set, u8* tr, s32 f, DxSet* s, DxPose* cur, f32* rot, f32* sc)
{
    const u32 at = (u32)(set - ((u8*)SW(st, DX_W_PLACE_BASE) + U32((u8*)SW(st, DX_W_PLACE), 0x24))) / 0x50;
    f32 x[3], y[3], z[3], R[3][3], by, on, big;
    DxPose o;
    const DxqHorn* q;
    u32 i, k;
    s->horn = 0;
    if (U8(tr, 4) == 9 && dx_prefix(set, "ew224_")) {
        if (!dxq_horn(DX_SETS, 5, 74) || !dm_group_pose(dm_cur_ri, (u32)(s32)S16(tr, 0x14), f, &o)) return;
        by = dx_smooth((f32)(f - 74) / 8.0f);
        for (k = 0; k < 3; k++) { z[k] = o.ax[k][2] + (cur->ax[k][2] - o.ax[k][2]) * by; y[k] = o.ax[k][1]; }
        dx_unit(z); dx_cross(y, z, x); dx_unit(x); dx_cross(z, x, y);
        s->horn = 1;
    } else if (dx_prefix(set, "ew532_horn")) {
        if (f >= 67 || at >= DX_SETS || !(q = dxq_horn(at, 5, 55))) return;
        by = dx_smooth((f32)(f - 50) / 6.0f); on = 1.0f - dx_clamp01((f32)(f - 55) / 12.0f);
        big = 1.35f * q->len / (139.0f * 0.8f * cur->unit);
        if (big > 1.0f) big = 1.0f; else if (big < 0.5f) big = 0.5f;
        big = 1.0f + (big - 1.0f) * on;
        dx_turned(rot, R);
        for (k = 0; k < 3; k++) {
            y[k] = z[k] = 0.0f;
            for (i = 0; i < 3; i++) y[k] += cur->ax[k][i] * R[i][1];
            y[k] = q->way[k] + (y[k] - q->way[k]) * by; x[k] = cur->ax[k][0];
        }
        dx_unit(y); dx_cross(x, y, z); dx_unit(z); dx_cross(y, z, x);
        for (k = 0; k < 3; k++) sc[k] *= big;
        for (k = 0; k < 3; k++) cur->p[k] += 69.4f * sc[1] * cur->unit * on * y[k];
    } else return;
    for (k = 0; k < 3; k++) { cur->ax[k][0] = x[k]; cur->ax[k][1] = y[k]; cur->ax[k][2] = z[k]; rot[k] = 0.0f; }
}
