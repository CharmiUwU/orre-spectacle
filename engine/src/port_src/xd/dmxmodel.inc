/* Sword's move models in a Max / G-Max Move (mode 3): the DMMD section of the particle file (tools/gmm.py in the
 * gmaxmoves run), included by dmxfx.c. The host (host/gen8_dmxfx.inc, dmh_*) keeps the section's CPU part (positions,
 * normals, skin, each frame's bone matrices, materials, the keys' objects and their script commands) in the port's low
 * memory and puts what GX reads (texture coordinates, display lists, textures, and two vertex buffers per object) in a
 * block of the game's heap for the run; it writes one stage per run (DM_*).
 *
 * Each object is a c120 model of the key's script (cmn_locator: a place with nothing drawn). Its place each frame comes
 * from its c125 / c141 (a point on the user or the target), c124 (position), c128 (scale), c129 / c132 (turns),
 * c155 (a shake), c134 (shown / hidden), c150 / c151 (its motion and speed), c144 / c145 (material colours). Drawn
 * solid (never see-through), lit on the CPU with the material's ramp, shadow colour and fresnel rim; textures at their
 * own size. Particle sets placed on a model (DMPL kind 9) follow its object (its 'locator' joint when it has one).
 *
 * What the commands mean is read off the scripts, not from Sword's code: see the gmaxmoves run's FINDINGS.md. */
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

/* an object's state at frame f */
typedef struct {
    f32 base[3];          /* its anchor in XD's world */
    f32 unit;             /* XD units a Sword unit about its anchor */
    f32 pos[3], scale[3], rot[3], rot2[3], shake[3];
    f32 mat[8][10];       /* per material: base rgb, fresnel rgb, strength, power, (used) */
    u8 vis, alive, nmat, pad;
    f32 frame;            /* its motion's frame */
} DmState;
/* XD units a Sword unit about a who, as Sword's shots of the move are placed (host gen8_dmxfx.inc dxh_camera_at): the
 * user (a giant) its height / 1,500, the target its height / 120 (a giant: / 1,500); DM_UNIT 1: the particles' unit */
static f32 dm_unit(u8* st, u32 ri, u32 who)
{
    u8* stg = dm_stage(ri);
    if (stg && SW(stg, DM_UNITMODE) == 1) return SF(st, DX_W_UG);
    if (!who) return SF(st, DX_W_HNOW) / 1500.0f;
    return SF(st, DX_W_THEIGHT) / (SW(st, DX_W_TSIZE) == 62 ? 1500.0f : 120.0f);
}
/* a point given by who (0 the user, 1 its target), a point id and an offset in that who's frame, Sword units */
static void dm_who_point(u8* st, u32 ri, u32 who, u32 point, const f32* off, f32* out)
{
    f32 org[3], ax[3][3], h, u = dm_unit(st, ri, who);
    u32 k;
    dx_who(st, who ? 1 : 0, org, ax, &h);
    if(point>0 && point<15) {
        extern f32 colo_move_point_offset(u32,u32,u32,u32);
        for(k=0;k<3;k++)org[k]+=colo_move_point_offset(ri,who?1:0,point,k);
    }
    for (k = 0; k < 3; k++)
        out[k] = org[k] + ax[k][1] * h * dx_point_h(point) + u * (ax[k][0] * off[0] + ax[k][1] * off[1] + ax[k][2] * off[2]);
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
static void dm_state(u32 ri, u8* ob, s32 f, DmState* S)
{
    u8* st = dx_stage(ri);
    u8* stg = dm_stage(ri);
    u8* base = (u8*)SW(stg, DM_BASE);
    s32 a = S16(ob, 4), b = S16(ob, 6), mi = S16(ob, 2);
    u32 n = U16(ob, 0x0A), i, k, tsize = SW(st, DX_W_TSIZE);
    u8* evs = base + U32(ob, 0x0C);
    f32 zero[3] = { 0.0f, 0.0f, 0.0f };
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
        t = dm_t(ev, f);
        if (!mask) mask = 7;
        switch (cmd) {
        case 125: {   /* its anchor: a point of the user or the target, glided to over the span */
            f32 to[3], u = dm_unit(st, ri, U8(ev, 0x0A));
            dm_who_point(st, ri, U8(ev, 0x0A), U8(ev, 0x0B), v, to);
            /* Quash's two downward anchors resolve to the floor in XD.
             * Put the palm over the crown, then follow the receiver from
             * full height to its 60% pose. Keep the authored windup,
             * shake, lift and separate rebound on their original ticks. */
            if (U8(ev, 0x0A) == 1 && SW(stg, DM_UNITMODE) == 1) {
                u8* key = dm_key(ri);
                if (key && dx_prefix(key, "move-511") && !key[8]) {
                    f32 h = SF(st, DX_W_THEIGHT);
                    if (U8(ev, 0x0B) == 15) to[1] += h * (ea < 56 ? 0.96f : 0.63f);
                    else if (ea == 22) to[1] += h * 0.31f;
                } else if (key && dx_prefix(key, "move-561") && !key[8] &&
                           tsize == 63 && U8(ev, 0x0B) == 31) {
                    /* Mat Block's baked flip starts on the floor, then
                     * stands 180 units along local +Z. Face the caster's
                     * forward smoke (+200) instead of rising behind it. */
                    dm_who_point(st, ri, 0, 0, zero, to);
                    S->rot[1] = 180.0f;
                }
            }
            dm_lerp3(S->base, to, eb > ea ? t : 1.0f, 7);
            S->unit += (u - S->unit) * (eb > ea ? t : 1.0f);
            break;
        }
        case 141: {   /* round the user: radius, height, angle (GUESS) */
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
                if (key && dx_prefix(key, "move-")) {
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
            break;
        }
        case 129: case 132: {
            f32* r = cmd == 129 ? S->rot : S->rot2;
            f32 to[3];
            for (k = 0; k < 3; k++) to[k] = mode == 1 ? r[k] + v[k] : v[k];
            dm_lerp3(r, to, t, 7);
            break;
        }
        case 155: {   /* a shake over its span (GUESS): type 1 amplitudes x y z; type 0 the first value on every axis */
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
}
/* the object's matrix (its model's units to XD's world): its anchor, Sword's world turned to the user's frame
 * (x -x, z -z: Sword's side 1 faces -z), its turns, its scale, the giant's unit */
static void dm_matrix(u32 ri, DmState* S, f32 m[3][4])
{
    u8* st = dx_stage(ri);
    f32 ug = S->unit, ex[3], ey[3], ez[3], R1[3][3], R2[3][3], R[3][3], W[3][3];
    u32 a, b, k;
    for (k = 0; k < 3; k++) { ex[k] = SF(st, DX_W_EX + k); ey[k] = SF(st, DX_W_EY + k); ez[k] = SF(st, DX_W_EZ + k); }
    dx_euler(S->rot[0] * 0.017453293f, S->rot[1] * 0.017453293f, S->rot[2] * 0.017453293f, R1);
    dx_euler(S->rot2[0] * 0.017453293f, S->rot2[1] * 0.017453293f, S->rot2[2] * 0.017453293f, R2);
    for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) R[a][b] = R1[a][0] * R2[0][b] + R1[a][1] * R2[1][b] + R1[a][2] * R2[2][b];
    /* Sword's world axes in XD's: x = -ex, y = ey, z = -ez */
    for (k = 0; k < 3; k++) { W[k][0] = -ex[k]; W[k][1] = ey[k]; W[k][2] = -ez[k]; }
    for (a = 0; a < 3; a++) {
        for (b = 0; b < 3; b++) m[a][b] = (W[a][0] * R[0][b] + W[a][1] * R[1][b] + W[a][2] * R[2][b]) * S->scale[b] * ug;
        m[a][3] = S->base[a] + ug * (W[a][0] * (S->pos[0] + S->shake[0]) + W[a][1] * (S->pos[1] + S->shake[1]) +
                                    W[a][2] * (S->pos[2] + S->shake[2]));
    }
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
    if (dx_prefix(k, "move-")) return 1;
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
        o->unit = SF(dx_stage(ri), DX_W_UG);
        return 1;
    }
    return 0;
}

/* ---- drawing ---- */
static u8 dm_srgb(f32 x) { return dx_u8(dx_sqrt(dx_clamp01(x))); }   /* (linear to display: gamma 2) */
static void dm_draw_object(u32 ri, u32 oi, u8* ob, s32 f, f32 view[3][4], DxRun* run)
{
    u8* stg = dm_stage(ri);
    u8* base = (u8*)SW(stg, DM_BASE);
    s32 mi = S16(ob, 2);
    u8 *md, *low, *gx, *dyn, *pos, *nrm, *skin, *subs, *mats, *texs;
    u32 nv, nb, nf, nsub, v, k, s, flags;
    DmState S;
    f32 m[3][4], mv[3][4], R[3][3], L[3], V[3], bones_cache[1];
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
    for (i = 0; i < n && i < DM_MAXOBJ; i++) dm_draw_object(ri, i, dm_obj(ri, i), f, view, run);
}

/* ---- the key's screen commands (DMMD key's screen events; a Max / G-Max Move's, and a return's: eg_down_ball,
 * eg_down_switch, eg_down_timeout): c197 a fade to a colour, c196 the fade back, c333 the
 * background's colour and strength (c332 0 / c341: back to none), c337 a flash (GUESS: the whole frame, added) ---- */
typedef struct { f32 fade[4], dim[4], flash[4]; } DmScreen;
static void dm_screen(u32 ri, s32 f, DmScreen* o)
{
    u8* k = dm_key(ri);
    u8* stg = dm_stage(ri);
    u32 n, i, j, tsize = SW(dx_stage(ri), DX_W_TSIZE);
    u8* evs;
    for (j = 0; j < 4; j++) { o->fade[j] = 0.0f; o->dim[j] = 0.0f; o->flash[j] = 0.0f; }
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
            o->fade[3] += (v[3] - o->fade[3]) * t;
            break;
        case 196: o->fade[3] *= 1.0f - t; break;
        case 333:
            if (o->dim[3] <= 0.0f) { o->dim[0] = v[0]; o->dim[1] = v[1]; o->dim[2] = v[2]; }
            else for (j = 0; j < 3; j++) o->dim[j] += (v[j] - o->dim[j]) * t;
            o->dim[3] += (v[3] - o->dim[3]) * t;
            break;
        case 332: if (!U8(ev, 0x0A)) o->dim[3] = 0.0f; break;
        case 341: o->dim[3] = 0.0f; break;
        case 337:
            o->flash[0] = v[1]; o->flash[1] = v[2]; o->flash[2] = v[3];
            o->flash[3] += (v[0] - o->flash[3]) * t;
            break;
        default: break;
        }
    }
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
    u32 ordinary = dm_key(ri) && dx_prefix(dm_key(ri), "move-");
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
static void dm_draw_back(u32 ri, DxRun* run, f32 view[3][4])
{
    DmScreen S;
    if (!dm_key(ri)) return;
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
    if (!dm_key(ri)) return;
    dm_screen(ri, run->frame - 1, &S);
    if (SW(dx_stage(ri), DX_W_MODE) == 2 && (SW(dm_stage(ri), DM_SCENE_FX) & 2))
        dm_timeout_light(dx_stage(ri), run->frame - 1, view);
    z = dm_back_depth(ri, view) * 0.5f;
    if (S.flash[3] > 0.004f) {
        f32 c[4];
        c[0] = S.flash[0]; c[1] = S.flash[1]; c[2] = S.flash[2]; c[3] = dx_clamp01(S.flash[3] * 0.4f);
        dm_quad(z, c, 1, 0, 0.f);
    }
    if (SW(dx_stage(ri),DX_W_MODE)==3 && dx_prefix(dm_key(ri),"gmax-fireball")
        && S.fade[0]+S.fade[1]+S.fade[2]<.42f && S.fade[3]<.95f)
        S.fade[3]*=.29f;
    if (S.fade[3] > 0.004f) { S.fade[3] = dx_clamp01(S.fade[3]); dm_quad(z, S.fade, 0, 0, 0.f); }
}
