/* The two-battler attack camera. This is used only by the 52 mode-3 keys.
 * The camera track in the pack supplies heading, zoom, vertical movement
 * and c57 shake. Keep the dramatic timing when a shot crosses the limits
 * of an XD room, even when that means using a shorter focal length.
 *
 * Each entry follows the matching eg*.bseq in Sword. Switch subjects on
 * the same simulation tick as the cut. The flash / projectile shots that
 * hide both actors in Sword need a foreground subject on an XD stage.
 * Views with an unsupported key or COLO_GMAXMOVES_DIRECTOR=0 fall back to
 * the existing camera and poke_visible tracks without touching other FX. */
typedef struct {
    const char* key;
    int cut, hit, release;     /* 60 Hz, attack preparation -> target, primary impact, end */
    int opening;               /* opening angle from the attacker's forward axis */
    int attack, pitch;         /* first target shot, azimuth & downward pitch, degrees */
    int approach, burst;       /* screen height on target plane, in XD field units */
    int headroom;              /* extra vertical composition for tall attacks, % */
} GmmShot;

/* G-Max direction, separate from the damage and pose scripts. The 60 Hz
 * contacts are moments in the effect tracks, including secondary splashes
 * and echoes. Both the lens and the particle pass use this one clock.
 * sweep = extra horizontal arc, tilt = approach elevation, close = how
 * far to push back in on a small target after the largest effect clears. */
typedef struct {
    const char *key;
    int style, sweep, tilt, close;
    u32 core, edge;
    int beat[4];
} GmmAccent;

static const GmmAccent gmm_accents[] = {
    { "gmax-wildfire",   GM_EMBER,  17, -7, 43, 0xffeb8c,0xff4713,{168} },
    { "gmax-centiferno", GM_EMBER,  26,  4, 34, 0xffc246,0xff2a28,{168} },
    { "gmax-fireball",   GM_EMBER,  10, -4, 40, 0xffea82,0xff6820,{231} },
    { "gmax-befuddle",   GM_STAR,   23, -7, 48, 0xfff0b4,0xf589ff,{118,143,164,181} },
    { "gmax-voltcrash",  GM_BOLT,   13,-12, 46, 0xfff8be,0xffb008,{179} },
    { "gmax-stunshock",  GM_BOLT,   22,-10, 40, 0xf4ff66,0x9e48ff,{314} },
    { "gmax-goldrush",   GM_CHIP,   19,  5, 42, 0xfffac1,0xffb32a,{200} },
    { "gmax-cuddle",     GM_STAR,   12, -6, 48, 0xffe6ea,0xff9f63,{200} },
    { "gmax-replenish",  GM_LEAF,    8,  5, 43, 0xffe992,0x91de46,{200} },
    { "gmax-chistrike",  GM_SPLIT,  -8, -7, 47, 0xffe9a3,0xff6329,{189} },
    { "gmax-terror",     GM_VOID,   27, -6, 44, 0xf7a1ff,0x7622ea,{200} },
    { "gmax-resonance",  GM_WAVE,   21,-10, 39, 0xcafffd,0x61b2ff,{222} },
    { "gmax-malodor",    GM_VOID,    7,  4, 35, 0xe0ff78,0xb650dc,{177} },
    { "gmax-stonesurge", GM_CHIP,   14,  1, 39, 0xb8ffff,0x469dff,{197} },
    { "gmax-foamburst",  GM_JET,     9, -7, 36, 0xd2ffff,0x69a2ff,{202} },
    { "gmax-cannonade",  GM_JET,    15, -8, 38, 0xb3f9ff,0x399aff,{302,334} },
    { "gmax-hydrosnipe", GM_JET,    -5, -9, 48, 0xecffff,0x27dfff,{248} },
    { "gmax-rapidflow",  GM_SPLIT,  26, -8, 42, 0xdbffff,0x24baff,{210,250,290} },
    { "gmax-windrage",   GM_WAVE,   32, -5, 48, 0xd2eeff,0x73bcf4,{153} },
    { "gmax-finale",     GM_STAR,   12, -8, 40, 0xffefbf,0xff99d5,{179} },
    { "gmax-smite",      GM_STAR,   19,-10, 42, 0xffd9ff,0xc285ff,{179} },
    { "gmax-depletion",  GM_BOLT,   10, -9, 36, 0xe0f4ff,0xff427d,{137} },
    { "gmax-gravitas",   GM_VOID,   33, 10, 41, 0xffade2,0xb643ed,{144,225} },
    { "gmax-volcalith",  GM_CHIP,    9,  6, 42, 0xffdf75,0xff5926,{208,229} },
    { "gmax-sandblast",  GM_CHIP,   30,  5, 49, 0xffebbc,0xe59546,{215} },
    { "gmax-snooze",     GM_VOID,   17, -6, 46, 0xf7b8ff,0x774af7,{120,150} },
    { "gmax-oneblow",    GM_SPLIT,  16, -7, 30, 0xffc88a,0xff3646,{174,188,323} },
    { "gmax-tartness",   GM_LEAF,   16,  5, 36, 0xffe58b,0xc6ea47,{234} },
    { "gmax-sweetness",  GM_LEAF,   23,  3, 38, 0xffefa4,0xff8671,{234} },
    { "gmax-drumsolo",   GM_LEAF,    9,  6, 44, 0xd9ff72,0x47ec98,{195,245} },
    { "gmax-vinelash",   GM_LEAF,   21, -3, 41, 0xc5ff95,0x67df44,{163,180} },
    { "gmax-meltdown",   GM_CHIP,   15,  3, 42, 0xe1f2ff,0xffc552,{165,200} },
    { "gmax-steelsurge", GM_CHIP,   12, -6, 45, 0xe1f9ff,0x5aa4eb,{165,200} },
};
static const GmmAccent *gmm_accent(const char *key)
{
    if (strncmp(key, "gmax-", 5)) return NULL;
    for (u32 i=0; i<sizeof gmm_accents / sizeof *gmm_accents; ++i)
        if (!strncmp(key,gmm_accents[i].key,32)) return &gmm_accents[i];
    return NULL;
}

typedef struct {
    const GmmAccent *accent;
    s32 stamp;
    int eevee, high_perch, machamp;
    f32 lateral, pitch, lens, zoom, aim_x, aim_y, final_fov;
} GmmTravel;

static const GmmShot gmm_shots[] = {
    /* eg743, then eg757 through eg774 and their species variants */
    { "max-guard",       157,  95, 156, -28,   0,  0,   0,   0,  0 },
    { "max-fire",         90, 168, 289,  28,  32,  8,  80, 161, 14 },
    { "gmax-wildfire",    90, 168, 289,  41,  35, 11,  93, 176, 13 },
    { "gmax-centiferno",  90, 168, 289, -18, -41, 18, 100, 182, 12 },
    { "gmax-fireball",   150, 231, 350,  31,  58, 21, 148, 192, 17 },
    { "max-bug",          97, 181, 289, -19, -33, 23, 140, 203, 12 },
    { "gmax-befuddle",    97, 181, 289,  20,  29, 21, 143, 209, 13 },
    { "max-electric",     70, 179, 285,  21, -33, 15,  87, 186, 18 },
    { "gmax-voltcrash",   70, 179, 285,  22,  36, 15,  92, 190, 19 },
    { "gmax-stunshock",  205, 314, 420, -31, -39, 16,  98, 194, 17 },
    { "max-normal",      117, 200, 289,  19,  38, 32,  90, 157, 10 },
    { "gmax-goldrush",   117, 200, 289,  14,  36, 23,  92, 173, 16 },
    { "gmax-cuddle",     117, 200, 289, -20, -30, 19,  88, 147, 14 },
    { "gmax-replenish",  117, 200, 289,  24,  39, 24, 104, 170, 15 },
    { "max-fighting",    158, 189, 289,  15,  68, 38, 166, 214, 15 },
    { "gmax-chistrike",  158, 189, 289,  21,  74, 36, 173, 228, 15 },
    { "max-ghost",        70, 201, 282, -19, -31, 13, 116, 207, 18 },
    { "gmax-terror",      70, 200, 282,  11,  29, 11, 118, 207, 19 },
    { "max-ice",         100, 222, 310, -22,  42, 17,  98, 164, 13 },
    { "gmax-resonance",  100, 222, 310,  23, -43, 14, 112, 187, 17 },
    { "max-poison",       97, 177, 289, -22,  43, 15,  91, 153, 13 },
    { "gmax-malodor",     97, 177, 289,  34, -32, 15, 119, 185, 13 },
    { "max-water",       160, 197, 337,  23,  42, 17, 107, 184, 15 },
    { "gmax-stonesurge", 160, 197, 337,  29,  45, 17, 121, 201, 16 },
    { "gmax-foamburst",  160, 197, 337, -32, -41, 19, 115, 186, 16 },
    { "gmax-cannonade",  302, 334, 421,  34,  38, 16, 117, 182, 11 },
    { "gmax-hydrosnipe", 208, 248, 326, -37, -58, 12,  82, 149, 10 },
    { "gmax-rapidflow",  190, 210, 350,  24,  53, 16,  91, 124, 10 },
    { "max-flying",      117, 153, 289,  23, -44, 12, 106, 160, 16 },
    { "gmax-windrage",   117, 153, 289, -24,  42, 14, 111, 172, 18 },
    { "max-fairy",        91, 179, 277, -18,  28, 12,  93, 146, 18 },
    { "gmax-finale",      91, 179, 277,  17, -29, 12, 103, 153, 17 },
    { "gmax-smite",       91, 179, 277, -20,  34, 14, 104, 155, 18 },
    { "max-dragon",       97, 137, 289,  15,  32, 12, 107, 124, 11 },
    { "gmax-depletion",   97, 137, 289, -14, -36, 14, 110, 132, 11 },
    { "max-psychic",     112, 144, 289,  14,  33, 25, 103, 153, 12 },
    { "gmax-gravitas",   112, 144, 289, -19, -29, 26, 106, 163, 13 },
    { "max-rock",        169, 229, 317,  52, -43, 36,  97, 198, 15 },
    { "gmax-volcalith",  169, 229, 317, -55,  46, 35, 112, 212, 16 },
    { "max-ground",      151, 215, 324, -29,  42, 25, 107, 172, 10 },
    { "gmax-sandblast",  151, 215, 324,  26, -48, 34, 119, 185, 14 },
    { "max-dark",         87, 150, 289, -20, -37, 24, 121, 185, 10 },
    { "gmax-snooze",      87, 150, 289,  23,  33, 21, 116, 155,  8 },
    { "gmax-oneblow",    174, 188, 371, -18, -42, 18, 118, 165, 11 },
    { "max-grass",        89, 234, 310,  18,  37, 22,  97, 169, 12 },
    { "gmax-tartness",    89, 234, 310, -19, -32, 26,  95, 167, 14 },
    { "gmax-sweetness",   89, 234, 310,  22,  39, 26, 102, 167, 14 },
    { "gmax-drumsolo",   180, 245, 335,  16, -51, 23, 111, 156, 11 },
    { "gmax-vinelash",   163, 180, 302, -25,  47, 12, 115, 164, 13 },
    { "max-steel",        87, 200, 289,  23,  53, 18, 124, 158, 16 },
    { "gmax-meltdown",    87, 200, 289, -27, -42, 15, 132, 174, 17 },
    { "gmax-steelsurge",  87, 200, 289,  31,  40, 14, 131, 172, 17 },
};
static const GmmShot* gmm_plan(const char* key)
{
    for (u32 i = 0; i < sizeof gmm_shots / sizeof gmm_shots[0]; i++)
        if (!strncmp(key, gmm_shots[i].key, 32)) return gmm_shots + i;
    return NULL;
}
static f32 gmm_bound(f32 x, f32 lo, f32 hi) { return fminf(hi, fmaxf(lo, x)); }
static f32 gmm_small_unit;   /* the height the effects at the target are sized by (0: its own) */
static int dc_small_shots(void) { return !dmh_off("COLO_DYNAMAX_CAMERA"); }   /* (host/gen8_dmxcam.inc) */
/* Golem carries a detached helper over six body heights behind it.
 * For very wide skeletons compare the farthest joint to the body's
 * outer joints first. Preserve wide swimmers and wings with joints
 * reaching the edge of the inner band. A detached point beyond an
 * empty band more than one height wide must not control the lens. */
static f32 gmm_body_radius(f32 h, f32 raw, f32 body, u32 actor_id)
{
    if (raw <= 2.1f * h) return raw;
    /* Some of the detached helpers occur in groups, including one at
     * 1.67H on Golem. For rigs where the helpers reach over 1.55 times
     * the farthest skinned vertex, use the measured envelope with motion
     * allowance. These are XD pack model rows, including form rows. */
    switch (actor_id) {
        case 76: case 521: return 1.02f * h; /* Golem and Snivy */
        case 29: case 42: case 46: case 78:
        case 326: case 343: case 499: return 1.05f * h;
        case 1155: return 1.15f * h; /* Enamorus Therian */
        case 332: return 1.25f * h;
        case 34: return 1.45f * h;
        case 321: return 1.60f * h;
        case 1005: return 1.75f * h;
        case 111: return 1.85f * h;
        case 1163: return fminf(raw, 2.30f * h); /* Maushold family of four */
    }
    if (body >= 1.60f * h || raw - body <= h) return raw;
    return fmaxf(1.02f * h, 1.20f * body);
}
static f32 gmm_progress(s32 f, int start, int end)
{
    if (end <= start) return f >= end;
    const f32 t = gmm_bound((f32)(f - start) / (f32)(end - start), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* Constrain the lens to a cylinder known to be clear throughout this shot,
 * so the camera cannot jump as it crosses a 5-degree or a height-bin seam.
 * The floor under a battler is clear in every room. When the room is narrow
 * aim the dolly through the middle, shortening the lens to keep the composition.
 * The lower bands are free of lights and roof detail even in the Scarlet rooms. */
static void gmm_fit_room(const u16* table, f32* radius, f32* ceiling)
{
    static const u16* last;
    static f32 rad = 132.0f, top = 34.0f;
    if (table != last) {
        last = table;
        rad = 132.0f; top = 34.0f;
        if (table) {
            for (int b = 0; b < GMM_NB; b++) {
                f32 v = 1000;
                for (int i = 0; i < GMM_NS; i++)
                    v = fminf(v, (f32)table[i * GMM_NB + b]);
                if (b && v < rad * 0.85f) break;
                rad = b ? fminf(rad, v) : v;
                top = (f32)gmm_room_bands[b + 1] - 5;
            }
            rad -= gmm_bound(0.105f * rad, 8, 28);
        }
    }
    *radius = rad; *ceiling = top;
}
/* Three arenas are far more open than the circle that keeps clear of everything in them, and there two against two stand at 50 to 90 from the middle: the lens
 * of an attack hung in its user's spikes, or had both of them behind it and showed the floor. The Bandstand Square (battlefield row 100, a circle of 52) has
 * trees from sixty on, on one side; the Mesagoza Festival Plaza (99, 69) six banners that come down to the floor from either side; the Treasure Eatery
 * (95, 78) is a hall 250 long and 170 wide, free up to 43 (the lens goes to 25). They have a wider
 * circle and straight edges, with nothing higher than the paving inside them at any height the lens has (counted in the arenas' own triangles); what
 * lies outside goes to the nearest place inside, and so never leaps. `four`: with two against two only. COLO_CAMERA_17=0: as before */
typedef struct { u8 row, four, n; f32 wide, round, side[4][3]; } MvcYard;    /* wide: the circle that goes with the edges; round: one for what knows a circle alone; side: x, z, how far inside the middle is */
static const MvcYard* mvc_yard(void)
{
    extern int colo_camera_17(void);                     /* (host/xd/battleview.inc) */
    static const MvcYard rows[] = {
        { 100, 0, 4, 100, 84, { { -.0985f, .9951f, 53.4f }, { -.9849f, -.1733f, 70.3f }, { 0, -1, 100 }, { .9701f, -.2425f, 87.3f } } },
        { 99, 1, 2, 125, 90, { { 0, 1, 56 }, { 0, -1, 56 } } },
        { 95, 1, 4, 140, 84, { { 0, 1, 79 }, { 0, -1, 79 }, { 1, 0, 121 }, { -1, 0, 121 } } },
    };
    const u32 row = fightFloor_GetFightFloorDataId(0);
    for (u32 i = 0; i < sizeof rows / sizeof *rows; i++)
        if (rows[i].row == row) return (!rows[i].four || g6_is_doubles()) && colo_camera_17() ? rows + i : NULL;
    return NULL;
}
static void mvc_fit_room(int wide, f32* room, f32* top)
{
    const MvcYard* const o = mvc_yard();
    gmm_fit_room(gmm_room(), room, top);
    if (o) *room = wide ? o->wide : o->round;
}
static int mvc_within(f32 x, f32 z, f32 room)
{
    const MvcYard* const o = mvc_yard();
    int in = x * x + z * z <= room * room;
    for (int i = 0; in && o && i < o->n; i++) in = o->side[i][0] * x + o->side[i][1] * z + o->side[i][2] >= 0.0f;
    return in;
}
static void mvc_bring_in(f32* eye)
{
    const MvcYard* const o = mvc_yard();
    for (int n = 0; o && n < 3 * o->n; n++) {
        const f32* e = o->side[n % o->n];
        const f32 out = fminf(0.0f, e[0] * eye[0] + e[1] * eye[2] + e[2]);
        eye[0] -= out * e[0]; eye[2] -= out * e[1];
    }
}
/* The table's last band goes from 120 units to 200 and is closed as soon as anything stands or hangs in it: in halls whose roof
 * is at 180 the lens ended at 115, and a shot from above came out level with what it was to look down on (Phantasm's rings:
 * black and magenta bars right across the picture). Measured from the rooms' own triangles in slabs of 10 units: battlefield
 * row; how high the lens may go; how far from the field's middle the nearest thing is up to there. (26, 27, 48, 93, 95 and 99
 * do hang full lower down, 35 from 90 units on.) */
static const struct { u8 row; u16 top, clear; } gmm_halls[] = {
    { 8, 175, 343 }, { 9, 185, 363 }, { 11, 175, 293 }, { 12, 145, 189 }, { 15, 165, 327 }, { 18, 175, 310 },
    { 20, 175, 332 }, { 34, 165, 376 }, { 61, 195, 271 }, { 69, 165, 131 }, { 94, 145, 181 },
};
static f32 gmm_hall(f32* top)
{
    const u32 row = fightFloor_GetFightFloorDataId(0);
    for (u32 i = 0; i < sizeof gmm_halls / sizeof *gmm_halls; i++)
        if (gmm_halls[i].row == row) { *top = gmm_halls[i].top; return gmm_halls[i].clear; }
    return 0.0f;
}

/* Work in the attacker's and defender's respective local coordinate frames.
 * eye, at, vfov in are Sword's c50/c47 sample including the small c57
 * displacements. The authored distance and look offsets can be thousands of
 * Sword units. Project their motion onto the local framing envelope instead
 * of simply clamping the raw eye against walls. */
static void gmm_direct(const GmmShot* plan, GmmTravel* track, int f, const f32* feet, const f32* facing,
                       f32 h, f32 reach, f32 scale, f32 floor, const u16* room,
                       f32* eye, f32* at, f32* vfov)
{
    const f32 rad = 0.01745329252f;
    const GmmAccent *accent = track->accent;
    const int guard = plan->burst == 0;
    const int target = !guard && f >= plan->cut;
    const f32 turn = target ? -1.0f : 1.0f;
    const f32 fx = turn * facing[0], fz = turn * facing[2];
    const f32 rise = gmm_progress(f, 0, plan->cut);
    /* Tilt from the base of Inteleon's tower to its upper perch. */
    const f32 perch = !target && (!strcmp(plan->key, "gmax-hydrosnipe") || track->high_perch)
                    ? gmm_progress(f, 16, track->high_perch ? 60 : 66) : 0;
    const f32 wind = gmm_progress(f, plan->cut, plan->hit);
    const f32 bloom = gmm_progress(f, plan->hit - 7, plan->hit + 32);
    const f32 settle = gmm_progress(f, plan->hit + 32, plan->release);
    const f32 travel = target ? gmm_progress(f, plan->cut, plan->release) : rise;
    const f32 ax = eye[0] - feet[0], az = eye[2] - feet[2];
    const f32 ay = eye[1] - (feet[1] + 0.5f * h);
    const f32 dist = fmaxf(sqrtf(ax*ax + ay*ay + az*az), 1.0f);
    /* There are extra c50 hard cuts made for the Sword field. While we
     * hold the same subject in XD keep their dolly and lens changes, but
     * spread discontinuities over a few ticks. Leave c57 shake on the aim.
     * Never blend through the cut from one battler to the other. */
    const int prev = track->stamp - 1;
    const int slew = prev >= 0 && prev <= f && (prev >= plan->cut || f < plan->cut);
    const f32 dt = (f32)(f - prev);
    f32 source_lat = (ax * fz - az * fx) / dist;
    f32 source_pitch = ay / dist;
    f32 source_lens = gmm_bound(*vfov, 31, 73);
    if (slew) {
        source_lat = gmm_bound(source_lat, track->lateral - 0.12f * dt, track->lateral + 0.12f * dt);
        source_pitch = gmm_bound(source_pitch, track->pitch - 0.12f * dt, track->pitch + 0.12f * dt);
        source_lens = gmm_bound(source_lens, track->lens - 2 * dt, track->lens + 2 * dt);
    }
    if (accent && slew) {
        /* The source may cut within a held shot. Low-pass only that
         * residual, so the planned strike still lands on its exact tick. */
        const f32 follow = dt / (dt + 3.0f);
        source_lat = track->lateral + follow*(source_lat-track->lateral);
        source_pitch = track->pitch + follow*(source_pitch-track->pitch);
        source_lens = track->lens + follow*(source_lens-track->lens);
    }
    track->stamp = f + 1;
    track->lateral = source_lat; track->pitch = source_pitch; track->lens = source_lens;
    const f32 source_span = 2 * dist * tanf(0.5f * source_lens * rad);
    const f32 minspan = fmaxf(h * 1.48f, reach * 1.52f);
    f32 span, lift, lens, yaw, pitch;
    if (guard) {
        /* eg743: a 65 degree opening, pulling out for the shield's 95-123
         * expansion. A sphere's perspective silhouette is larger than a disc. */
        const f32 flare = gmm_progress(f, 30, 74);
        const f32 expand = gmm_progress(f, 92, 123);
        yaw = -29 + 21 * rise;
        pitch = -6 + 9 * rise;
        if (gmm_front) { yaw = -3 + 17 * dmh_ease(15, gmm_bound((f32)(f - 1) / 91.0f, 0.0f, 1.0f)); pitch = 0; }     /* (eg743's own) */
        lens = 65 - 10 * gmm_progress(f, 93, 115);
        span = fmaxf(h * (1.88f + 0.43f * flare + 0.10f * expand), minspan);
        lift = h * (0.50f + 0.02f * flare);
    } else if (!target) {
        const f32 side = plan->opening < 0 ? -1 : 1;
        yaw = plan->opening + (0.42f - rise) * 16 * side + 10 * source_lat;
        pitch = -7 + 8 * rise + 10 * source_pitch;
        lens = 41 + (source_lens - 41) * 0.46f;
        /* Thick shells and wings extend above and in front of the joints. */
        const f32 broad = gmm_bound((reach / h - 0.66f) / 0.34f, 0, 1);
        span = fmaxf(minspan, fminf(2.20f * reach, 2.36f * h)) * (1.15f - 0.12f * rise);
        lift = h * (0.53f + 0.045f * rise + 0.095f * broad);
        if (track->eevee) {
            /* Eevee comes forward in the second half of its pounce.
             * Make space for both ears as the head nears the camera. */
            const f32 pounce = gmm_progress(f, 53, 105);
            span += h * (0.24f + 0.45f * pounce);
            lift += h * (0.055f + 0.028f * pounce);
            yaw += side * 12 * pounce;
        }
        if (!strcmp(plan->key, "gmax-smite")) {
            /* Hatterene raises all three feelers above its resting cap. */
            const f32 spread = gmm_progress(f, 8, 41);
            span += 0.23f * h * spread;
            lift += 0.075f * h * spread;
        } else if (!strcmp(plan->key, "gmax-voltcrash")) {
            span *= 1.05f;
            lift -= h * 0.04f;
        } else if (!strcmp(plan->key, "gmax-stunshock")) {
            /* See the guitar from the front, then the smash in profile. */
            const f32 strum = gmm_progress(f, 40, 83) - gmm_progress(f, 151, 177);
            yaw += 21 * strum;
        } else if (!strcmp(plan->key, "gmax-malodor")) {
            pitch += 15;
            span *= 1.10f;
        } else if (!strcmp(plan->key, "max-poison")) {
            /* Cross the path of the mouth cloud at an oblique angle. */
            yaw = -49 - 11 * rise + 5 * source_lat;
            pitch += 18;
            span *= 1.08f;
        } else if (!strcmp(plan->key, "gmax-centiferno")) {
            /* The undulating body extends from -reach to +reach before
             * the native pose folds it almost flat around tick 69. Show
             * both flames broadside, then follow it into the curl. */
            const f32 fold = gmm_progress(f, 61, 84);
            yaw = -74 + 24 * rise;
            pitch = 10 + 7 * rise;
            span = fmaxf(2.32f * h, reach * (1.92f - 1.13f * fold));
            lift = 0.58f * h;
        } else if (perch > 0) {
            const f32 aim = gmm_progress(f, 82, 175);
            lift += (h * (0.93f + 0.01f * aim) - lift) * perch;
            span += (h * (0.50f - 0.10f * aim) - span) * perch;
            lens += (32 - lens) * perch;
            yaw -= 16 * aim;
        } else if (!strcmp(plan->key, "gmax-cannonade")) {
            /* Keep the back-mounted launchers and their volleys in view. */
            const f32 salvo = gmm_progress(f, 25, 86);
            const f32 recoil = gmm_progress(f, 205, 262);
            yaw += 13 * salvo + 9 * recoil;
            pitch += 11 * salvo;
            span += h * (0.36f * salvo + 0.23f * recoil);
            lift += h * (0.08f * salvo + 0.04f * recoil);
        } else if (!strcmp(plan->key, "gmax-drumsolo")) {
            /* Move up and off the axis of the roots before the slam. */
            const f32 slam = gmm_progress(f, 44, 96);
            yaw += 37 * slam;
            pitch += 22 * slam;
            span += h * 0.36f * slam;
        } else if (!strcmp(plan->key, "gmax-vinelash")) {
            /* Venusaur crouches under the two whips. */
            lift = h * (0.49f + 0.05f * gmm_progress(f, 31, 86));
            pitch -= 6;
        } else if (!strcmp(plan->key, "max-rock") || !strcmp(plan->key, "gmax-volcalith")) {
            /* eg770's rock rises in front of the user. Watch from the side
             * of the sand column rather than from inside it. */
            const f32 ramp = gmm_progress(f, 19, 91);
            if (gmm_rock[1] > 0) {
                /* It stands before the whole body (host/max_points.inc): square from the side, the two share the picture. */
                const f32 both = gmm_progress(f, 8, 58);
                yaw += (side * 92 - yaw) * both;
                pitch += (-8 - pitch) * both;
                lift += (0.42f * gmm_rock[1] - lift) * both;
                span += (gmm_rock[1] - span) * both;
            } else if (track->machamp) {
                /* In doubles the outside wall forces the view back in
                 * front of the boulder. Shoot across the longer diagonal. */
                const f32 inside = feet[2] * fx - feet[0] * fz;
                yaw = copysignf(58 + 24 * ramp, inside);
                pitch += 8;
            } else yaw += side * 28 * ramp;
            if (!(gmm_rock[1] > 0)) {
                lift += 0.11f * h * ramp;
                span += 0.49f * h * ramp;
            }
        }
    } else {
        const f32 side = plan->attack < 0 ? -1 : 1;
        yaw = plan->attack + side * (travel - 0.5f) * 25 + 13 * source_lat;
        pitch = plan->pitch + 10 * source_pitch + 9 * bloom - 4 * settle;
        lens = 44 + (source_lens - 44) * 0.34f;
        const f32 pull = 1 - 0.16f * wind + 0.16f * bloom;
        /* Keep a small defender readable. Its effects also scale down, so
         * the same broad impact shot would leave a sliver at its centre.
         * At a tiny one (Joltik, Flabebe) they are tiny too: as near. */
        const f32 unit = gmm_small_unit > 0 ? gmm_small_unit : h;
        if (dc_small_shots() && unit < 7.0f)
            scale = fmaxf(scale, 1.0f) * fmaxf(0.654f * powf(fmaxf(unit, 0.1f) / 7.0f, 0.87f), 0.11f);
        else if (h < 13.0f) scale *= gmm_bound(0.25f + 0.75f * h / 13.0f, 0.50f, 1.0f);
        span = scale * (plan->approach * (1 - bloom) + plan->burst * bloom) * pull;
        if (!strcmp(plan->key, "gmax-tartness") || !strcmp(plan->key, "gmax-sweetness")) {
            /* Make room for the airborne fruit while the roots open. */
            span *= 1 + 0.43f * gmm_progress(f, 121, 175) * (1 - bloom);
        }
        if (!strcmp(plan->key, "gmax-oneblow")) {
            /* The fist pulls back into a second strike at 323. */
            const f32 close = gmm_progress(f, 242, 312);
            span *= 1.0f - 0.32f * close;
            pitch -= 8 * close;
        }
        span = fmaxf(span, minspan * (1.09f + 0.30f * bloom));
        lift = 0.52f * h + fminf(1, 1.0f - h / span) * span * plan->headroom * 0.01f;
        if (!strcmp(plan->key, "max-fighting") || !strcmp(plan->key, "gmax-chistrike")) {
            /* eg761: along the diagonal descent, then level with the crater. */
            lift += 0.09f * span * (1 - wind);
            pitch -= 14 * (1 - wind);
        }
        if (!strcmp(plan->key, "gmax-fireball")) {
            lift += 0.09f * span * (1 - wind);
            pitch -= 16 * (1 - wind);
        }
        if (!accent && !strcmp(plan->key, "gmax-rapidflow")) {
            /* The c50s alternate sides on the three blows. */
            if ((f >= 249 && f < 278) || f >= 302) yaw = -yaw;
        }
    }
    /* Retain bounded authored lens travel, and shake as a fraction of frame. */
    const int kicker = !target && !strcmp(plan->key, "gmax-fireball");
    if (accent && !target && !kicker && !perch) {
        /* A lower, wider start gives the launch scale. Drift in as the
         * pose opens, then let the projectile take the lead. Keep authored
         * perch and broadside routes, especially during the coil. */
        const f32 side = plan->opening < 0 ? -1.f : 1.f;
        const f32 draw = gmm_progress(f, 0, plan->cut * 3/4);
        const f32 cast = gmm_progress(f, plan->cut * 2/3, plan->cut);
        const int rig = !strcmp(plan->key,"gmax-centiferno") || !strcmp(plan->key,"gmax-volcalith")
                     || !strcmp(plan->key,"gmax-hydrosnipe") || track->eevee;
        const f32 strength = rig ? 0.0f : (plan->cut > 140 ? .72f : 1.f);
        yaw += strength * side * (9 - 14 * draw - 4 * cast);
        pitch += strength * (-8 + 5 * draw + 4 * cast);
        span *= 1 + strength * (.033f - .132f * draw + .051f * cast);
        lens += strength * (5 - 7 * draw + 2 * cast);
        if (!strcmp(plan->key, "gmax-cannonade")) {
            /* Follow the elevated main barrel after the small salvos. */
            const f32 charge = gmm_progress(f,134,231);
            const f32 shot = gmm_progress(f,252,269);
            span *= 1 - .14f * charge + .12f * shot;
            yaw += 12 * charge;
            pitch -= 9 * charge;
        }
    }
    if (accent && target) {
        /* Legible on both a 4-unit partner and a second 100-unit giant.
         * Track the incoming effect with space above it. Ease back to
         * the target only once the last impact is clear of the body. */
        const f32 side = plan->attack < 0 ? -1.f : 1.f;
        const f32 small = gmm_bound((48.f-h)/30.f,0,1);
        int last = plan->hit;
        f32 impulse = 0;
        for (int i = 0; i < 4 && accent->beat[i]; ++i) {
            const int t = accent->beat[i];
            if (t > last) last = t;
            const f32 kick = gmm_progress(f,t-2,t+5) - gmm_progress(f,t+5,t+26);
            impulse = fmaxf(impulse, kick * (t == plan->hit ? 1.f : .76f));
        }
        const int tail = plan->release - last;
        const f32 return_in = gmm_progress(f,last + (tail > 80 ? 30 : tail/4),plan->release-3);
        const f32 approach = gmm_progress(f,plan->cut,plan->hit);
        const f32 arc = gmm_progress(f,plan->cut,plan->release-4);
        const f32 lead = 1 - approach;
        const f32 close = .01f * accent->close * return_in;
        yaw += side * accent->sweep * (arc - .42f);
        pitch += accent->tilt * lead - 8 * return_in - 4 * small + 1.35f * impulse;
        lens += 3.f * lead - 3.5f * return_in + 1.3f * impulse;
        /* Preserve a tight visual size at the approach. Let the contact
         * breathe in depth, without a second zoom as the smoke clears. */
        span *= 1 - small * (.16f + .075f * approach - .055f * bloom);
        span *= 1 - close * (.22f + .78f * small) + .052f * impulse;
        if (!strcmp(plan->key,"gmax-rapidflow")) {
            /* Three swipes cross the same screen axis. A single camera
             * arc keeps left/right continuity between the splashes. */
            yaw = 24 + 54 * arc + 4 * source_lat;
            pitch = 4 + 13 * arc - 7 * return_in + 2.1f * impulse;
            span *= .86f + .07f * impulse;
        }
        span = fmaxf(span, minspan * (1.02f + .14f*bloom - .09f*return_in));
        const f32 head = plan->headroom * .01f * (1.f - .73f*return_in);
        lift = .52f * h + (span-h)*head + .011f*span*impulse;
        if (accent->style == GM_BOLT || !strcmp(plan->key,"gmax-fireball") ||
            !strcmp(plan->key,"gmax-chistrike")) lift += .075f * span * lead;
    }
    if (target && gmm_wide[0] > 0.0f) {
        /* A struck giant: as far back as Sword films what goes on around it, where that has Sword's size against the body
         * (host/gen8_dmxfx.inc dxh_pictures). Its feet keep their place in the picture. */
        const f32 wide = gmm_wide[0] + (gmm_wide[1] - gmm_wide[0]) * bloom;
        span *= wide; lift *= wide;
    }
    if (target && gmm_side != 0.0f) yaw += gmm_side - (f32)plan->attack;     /* (dxh_side: along with its own sweep) */
    if (kicker) {
        /* Cinderace's native flip peaks at 18-57. Swing toward the side,
         * following the contact point at the kicking foot on tick 119. */
        const f32 orbit = gmm_progress(f, 32, 109);
        const f32 kick = gmm_progress(f, 65, 115);
        yaw = 42 + 31 * orbit;
        pitch = -5 + 8 * orbit;
        lens = 41;
        span = fmaxf(h * (1.63f - 0.28f * kick), reach * 1.28f);
        lift = h * (0.54f - 0.24f * kick);
        at[0] = feet[0] + 0.38f * h * fx * kick;
        at[2] = feet[2] + 0.38f * h * fz * kick;
    } else if (!guard) {
        f32 zoom = gmm_bound((source_span - span) / span, -1, 1);
        if (slew) zoom = gmm_bound(zoom, track->zoom - 0.11f * dt, track->zoom + 0.11f * dt);
        if (accent && slew) zoom = track->zoom + dt/(dt+3.0f)*(zoom-track->zoom);
        track->zoom = zoom;
        span *= 1.0f + 0.105f * zoom;
        const f32 lateral = (at[0] - feet[0]) * fz - (at[2] - feet[2]) * fx;
        f32 ox = gmm_bound(0.18f * lateral / span, -0.043f, 0.043f);
        f32 oy = gmm_bound(0.16f * (at[1] - feet[1] - lift) / span, -0.042f, 0.058f);
        if (slew) {
            /* Let authored shakes through. A change of aim larger than
             * a percent of the picture per tick belongs to a source cut. */
            ox = gmm_bound(ox, track->aim_x - 0.013f * dt, track->aim_x + 0.013f * dt);
            oy = gmm_bound(oy, track->aim_y - 0.010f * dt, track->aim_y + 0.010f * dt);
        }
        if (accent && slew) {
            ox = track->aim_x + dt/(dt+1.5f)*(ox-track->aim_x);
            oy = track->aim_y + dt/(dt+1.5f)*(oy-track->aim_y);
        }
        track->aim_x = ox; track->aim_y = oy;
        at[0] = feet[0] + span * ox * fz;
        at[2] = feet[2] - span * ox * fx;
        lift += span * oy;
        if (!target && (!strcmp(plan->key, "max-rock") || !strcmp(plan->key, "gmax-volcalith"))) {
            const f32 lead = gmm_rock[1] > 0 ? gmm_rock[0] * gmm_progress(f, 8, 58) : (track->machamp ? 0.49f : 0.28f) * h * gmm_progress(f, 19, 91);
            at[0] += lead * fx; at[2] += lead * fz;
        }
    } else {
        /* Lead the guard toward the shield, which is in front of the body. */
        const f32 lead = 0.17f * h * gmm_progress(f, 20, 80);
        at[0] = feet[0] + lead * fx; at[2] = feet[2] + lead * fz;
    }
    at[1] = feet[1] + lift;

    f32 radius, top;
    gmm_fit_room(room, &radius, &top);
    f32 range = fmaxf(reach * 1.42f + 4, span / (2 * tanf(0.5f * rad * lens)));
    const f32 over = lift + range * sinf(rad * pitch) - top;
    f32 hall = 0;
    const f32 clear = over > 0.0f && target && h < 60.0f && room && !dmh_off("COLO_DYNAMAX_CAMERA") ? gmm_hall(&hall) : 0.0f;
    if (clear > 0.0f && hall > top) {        /* (a hall: higher up as wide as it is there. Not at a giant: from up there its whirl is a line) */
        radius -= gmm_bound(over / 20.0f, 0, 1) * fmaxf(0.0f, radius - clear + gmm_bound(0.105f * clear, 8, 28));
        top = hall;
    }
    const f32 hf = gmm_bound(lift + range * sinf(rad * pitch), 4.0f, top);
    const f32 distance = sqrtf(fmaxf(range*range - (hf-lift)*(hf-lift), 1));
    const f32 angle = rad * yaw;
    f32 dx = fx * cosf(angle) + fz * sinf(angle);
    f32 dz = fz * cosf(angle) - fx * sinf(angle);
    /* Keep the desired heading if the room allows it. Otherwise solve for
     * the angular limit about the vector to field centre at a useful camera
     * distance. The feet can be OUTSIDE this cylinder on large doubles
     * grids, so check the near as well as the far intersection. */
    const f32 centre = sqrtf(feet[0]*feet[0] + feet[2]*feet[2]);
    if (centre > 1) {
        const f32 cx = -feet[0] / centre, cz = -feet[2] / centre;
        const f32 d = gmm_bound(fmaxf(reach + 6, distance * 0.82f),
                                fmaxf(1, centre - 0.88f * radius), centre + 0.88f * radius);
        const f32 limit = gmm_bound((centre*centre + d*d - radius*radius) / (2 * centre * d), -1, 1);
        if (dx * cx + dz * cz < limit) {
            const f32 sine = copysignf(sqrtf(fmaxf(0, 1 - limit*limit)), dx * cz - dz * cx);
            dx = cx * limit + cz * sine;
            dz = cz * limit - cx * sine;
        }
    }
    const f32 along = dx * feet[0] + dz * feet[2];
    const f32 half = sqrtf(fmaxf(along*along + radius*radius - centre*centre, 0));
    const f32 travel_d = gmm_bound(fmaxf(distance, reach + 5), fmaxf(1, -along - half), half - along);
    eye[0] = feet[0] + travel_d * dx; eye[1] = floor + hf; eye[2] = feet[2] + travel_d * dz;
    if (!target && f < 65 && !strcmp(plan->key, "gmax-centiferno")) {
        /* The near flame extends beyond the last joint. Bias the aim
         * toward the tail and open the lens without moving the room-safe
         * eye. Ease both out as the body coils around the charge. */
        const f32 open = 1.0f - gmm_progress(f, 38, 65);
        const f32 back = 0.135f * reach * open;
        at[0] -= back * fx;
        at[2] -= back * fz;
        span *= 1.0f + 0.185f * open;
    }
    /* In a narrow room the operator can be pushed close enough to a
     * very tall battler that the desired aim needs a lens wider than
     * the engine limit. Reduce the lead and rebalance the tilt first. */
    if (accent && kicker && f > 82) {
        /* Solve the projection with the final boot lead. Adding it after
         * the lens fit dropped the feet below frame in constricted rooms. */
        const f32 follow = h * gmm_progress(f, 82, 118);
        at[0] -= 0.21f * follow * fx;
        at[1] += 0.30f * follow;
        at[2] -= 0.21f * follow * fz;
    }
    const f32 low = feet[1] + 0.74f * perch * h;
    const f32 high = feet[1] + (1.12f - 0.07f * perch) * h;
    const f32 sx = at[0] - feet[0], sz = at[2] - feet[2];
    const f32 offset = sqrtf(sx*sx + sz*sz);
    if (offset > 0.38f * travel_d) {
        at[0] = feet[0] + sx * (0.38f * travel_d / offset);
        at[2] = feet[2] + sz * (0.38f * travel_d / offset);
    }
    const f32 vx = eye[0] - at[0], vz = eye[2] - at[2];
    const f32 horizontal = sqrtf(vx*vx + vz*vz);
    const f32 to_feet = (eye[0] - feet[0])*vx + (eye[2] - feet[2])*vz;
    const f32 d = to_feet / fmaxf(horizontal, 0.1f);
    const f32 p = atan2f(at[1] - eye[1], horizontal);
    const f32 pt = gmm_bound(p, atan2f(high - eye[1], d) - 44 * rad, atan2f(low - eye[1], d) + 44 * rad);
    if (pt != p) at[1] = eye[1] + horizontal * tanf(pt);
    const f32 vy = eye[1] - at[1];
    const f32 optical = sqrtf(vx*vx + vy*vy + vz*vz);
    /* At a low angle the feet project farther from the centre than the
     * flat subject plane predicts. Size the final lens to the projected
     * endpoints with room for mesh beyond the top joint. */
    f32 tangent = span / (2 * optical), required = 0;
    for (int end = 0; end < 2; end++) {
        const f32 dy = (end ? high : low) - eye[1];
        const f32 depth = to_feet - dy * vy;
        const f32 vertical = dy * horizontal + to_feet * vy / fmaxf(horizontal, 0.1f);
        if (depth > 0) required = fmaxf(required, fabsf(vertical) / (0.89f * depth));
    }
    tangent = fmaxf(tangent, required);
    /* The long ear tips pass above the standing height on the flip. */
    if (kicker) tangent *= 1.0f + 0.22f * gmm_progress(f, 10, 39) - 0.10f * gmm_progress(f, 53, 72);
    if (!target && !strcmp(plan->key, "gmax-vinelash"))
        tangent *= 1.0f + 0.06f * gmm_progress(f, 35, 59);
    *vfov = gmm_bound(2 * atanf(tangent) / rad, 25, 98);
    if (accent && slew) {
        /* In compact rooms the safe cylinder can truncate a dolly by
         * several units in one tick. Limit the final lens, not the eye.
         * The projected silhouette always has priority over the rate cap. */
        const f32 change = 1.6f * dt;
        const f32 limited = gmm_bound(*vfov, track->final_fov-change, track->final_fov+change);
        if (limited != *vfov)
            *vfov = fminf(98.f, fmaxf(limited, 2.f*atanf(required)/rad));
    }
    track->final_fov = *vfov;
    if (!accent && kicker && f > 82) {
        /* The long ears sweep toward the lens at the strike. Keep the
         * boot and ball at lower left by lifting the aim and easing off
         * the forward lead. Preserve the orbit and the existing lens. */
        const f32 follow = h * gmm_progress(f, 82, 118);
        at[0] -= 0.21f * follow * fx;
        at[1] += 0.30f * follow;
        at[2] -= 0.21f * follow * fz;
    }
}
