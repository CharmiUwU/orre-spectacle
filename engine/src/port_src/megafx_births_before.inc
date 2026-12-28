/* A simpler rule for the births: only for comparing, COLO_MFX_BIRTHS=0.
 * megafx_particles.inc has the 3DS's own. */
static f32 mfx_cbrt(f32 x)
{
    f32 y = x > 1.0f ? x : 1.0f;
    u32 k;
    if (x <= 0.0f) return 0.0f;
    for (k = 0; k < 20; k++) y = y - (y * y * y - x) / (3.0f * y * y);
    return y;
}
static void mfx_birth_before(u8* e, MfxEm* m, f32* p, f32* n)
{
    u32 vt = MU8(e, 0x23), k;
    f32 start = MF32(e, 0x98), sweep = MF32(e, 0x9C), cal = MF32(e, 0xA0), s, c, a, y, r, kk = 1.0f;
    s32 haven = 1;
    if (MU8(e, 0x29) & 4) start = mfx_rand(m) * 6.2831853f;
    p[0] = p[1] = p[2] = 0.0f;
    if (vt == 0) haven = 0;
    else if (vt >= 1 && vt <= 3) {
        if (vt == 2) {
            s32 cnt = (s32)(MF32(e, 0x40) + 0.5f);
            if (cnt < 1) cnt = 1;
            a = start + sweep * (f32)(m->dirn % (u32)cnt) / (f32)cnt;
            m->dirn++;
        } else a = start + mfx_rand(m) * sweep;
        if (vt == 3) kk = mfx_sqrt(cal * cal + mfx_rand(m) * (1.0f - cal * cal));
        mfx_sincos(a, &s, &c);
        n[0] = s; n[1] = 0.0f; n[2] = c;
        p[0] = s * MF32(e, 0x8C) * kk; p[2] = c * MF32(e, 0x94) * kk;
    } else if (vt >= 4 && vt <= 7) {
        if (vt == 5 || vt == 6) {
            u32 cnt = vt == 5 ? 8 : 64, j = m->dirn % cnt;
            m->dirn++;
            y = 1.0f - 2.0f * ((f32)j + 0.5f) / (f32)cnt;
            r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
            mfx_sincos((f32)j * 2.399963229728653f, &s, &c);
            n[0] = r * s; n[1] = y; n[2] = r * c;
        } else {
            f32 cl, sl, d[3];
            mfx_sincos(MF32(e, 0xA4), &sl, &cl);
            y = cl + mfx_rand(m) * (1.0f - cl);
            r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
            mfx_sincos(start + mfx_rand(m) * sweep, &s, &c);
            n[0] = r * s; n[1] = y; n[2] = r * c;
            d[0] = MF32(e, 0xA8); d[1] = MF32(e, 0xAC); d[2] = MF32(e, 0xB0);
            mfx_y_to(n, d);
        }
        if (vt == 7 && cal < 1.0f) kk = mfx_cbrt(cal + mfx_rand(m) * (1.0f - cal));
        for (k = 0; k < 3; k++) p[k] = n[k] * MF32(e, 0x8C + 4 * k) * kk;
    } else if (vt == 8 || vt == 9) {
        mfx_sincos(start + mfx_rand(m) * sweep, &s, &c);
        n[0] = s; n[1] = 0.0f; n[2] = c;
        kk = vt == 8 ? 1.0f : mfx_sqrt(mfx_rand(m));
        p[0] = s * MF32(e, 0x8C) * kk; p[1] = mfx_rand2(m) * MF32(e, 0x90); p[2] = c * MF32(e, 0x94) * kk;
    } else if (vt == 10 || vt == 11) {
        for (k = 0; k < 3; k++) p[k] = mfx_rand2(m) * MF32(e, 0x8C + 4 * k);
        haven = 0;
    } else if (vt == 12 || vt == 13) {
        p[0] = mfx_rand2(m) * MF32(e, 0x8C);
        haven = 0;
    } else {
        p[0] = mfx_rand2(m) * MF32(e, 0x8C); p[2] = mfx_rand2(m) * MF32(e, 0x94);
        haven = 0;
    }
    for (k = 0; k < 3; k++) p[k] *= MF32(e, 0xB4 + 4 * k);
    if (!haven) {
        if (mfx_len(p) > 1e-6f) { n[0] = p[0]; n[1] = p[1]; n[2] = p[2]; mfx_norm(n); }
        else {
            y = mfx_rand2(m);
            r = mfx_sqrt(1.0f - y * y);
            mfx_sincos(mfx_rand(m) * 6.2831853f, &s, &c);
            n[0] = r * c; n[1] = y; n[2] = r * s;
        }
    }
}

static void mfx_emit_before(u8* ptc, u8* e, MfxEm* m, MfxPWork* w, u32 run, u32 prun, u32 em, const MfxPlace* place)
{
    MfxP* const p = mfx_slot(w);
    MfxP* const pool = w->pool;
    f32 pos[3], n[3], vel[3], dv, s, c;
    u32 i, k, t;
    static const u8 mask[5][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 1 } };
    u32 rt = MU8(e, 0x21);
    if (!p) return;
    mfx_birth_before(e, m, pos, n);
    dv = mfx_pkey(ptc, e, m, 15, 1.0f) * MF32(e, 0xC0);
    for (k = 0; k < 3; k++) vel[k] = n[k] * dv;
    dv = mfx_pkey(ptc, e, m, 16, MF32(e, 0xC4));
    if (dv != 0.0f) {
        f32 d[3];
        d[0] = MF32(e, 0xC8); d[1] = MF32(e, 0xCC); d[2] = MF32(e, 0xD0);
        if (mfx_len(d) > 1e-6f) mfx_norm(d); else { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }
        if (MF32(e, 0xD4) > 0.0f) {   /* a cone round it (degrees) */
            f32 ca, sa, y, r, cn[3];
            mfx_sincos(MF32(e, 0xD4) * 0.017453293f, &sa, &ca);
            y = ca + mfx_rand(m) * (1.0f - ca);
            r = mfx_sqrt(1.0f - y * y > 0.0f ? 1.0f - y * y : 0.0f);
            mfx_sincos(mfx_rand(m) * 6.2831853f, &s, &c);
            cn[0] = r * s; cn[1] = y; cn[2] = r * c;
            mfx_y_to(cn, d);
            d[0] = cn[0]; d[1] = cn[1]; d[2] = cn[2];
        }
        for (k = 0; k < 3; k++) vel[k] += d[k] * dv;
    }
    if (MF32(e, 0xD8) != 0.0f) { f32 q = 1.0f - mfx_rand(m) * MF32(e, 0xD8); for (k = 0; k < 3; k++) vel[k] *= q; }
    for (k = 0; k < 3; k++) vel[k] += mfx_rand2(m) * MF32(e, 0xDC + 4 * k);
    if (MF32(e, 0xE8) != 0.0f) {
        f32 xz[3];
        xz[0] = pos[0]; xz[1] = 0.0f; xz[2] = pos[2];
        mfx_norm(xz);
        for (k = 0; k < 3; k++) vel[k] += xz[k] * MF32(e, 0xE8);
    }
    if (MF32(e, 0x1E4) != 0.0f) { f32 q = 1.0f + mfx_rand2(m) * MF32(e, 0x1E4); for (k = 0; k < 3; k++) vel[k] *= q; }
    if (MF32(e, 0xEC) != 0.0f) {
        f32 y = mfx_rand2(m), r = mfx_sqrt(1.0f - y * y), q;
        mfx_sincos(mfx_rand(m) * 6.2831853f, &s, &c);
        q = MF32(e, 0xEC) * mfx_rand(m);
        pos[0] += r * c * q; pos[1] += y * q; pos[2] += r * s * q;
    }
    for (k = 0; k < 3; k++) { p->pos[k] = pos[k]; p->vel[k] = p->way[k] = vel[k]; }
    p->age = 0;
    {
        s32 life = (s32)mfx_pkey(ptc, e, m, 1, (f32)(s32)MU32(e, 0x44));
        life -= (s32)MU32(e, 0x48) > 0 ? mfx_randn(m, (s32)MU32(e, 0x48)) : 0;
        p->life = (s16)(life < 1 ? 1 : life > 30000 ? 30000 : life);
    }
    if (rt > 4) rt = 0;
    for (k = 0; k < 3; k++) {
        p->rot[k] = mask[rt][k] ? MF32(e, 0x200 + 4 * k) + mfx_rand(m) * MF32(e, 0x20C + 4 * k) : 0.0f;
        p->rotv[k] = mask[rt][k] ? MF32(e, 0x218 + 4 * k) + mfx_rand(m) * MF32(e, 0x224 + 4 * k) : 0.0f;
    }
    p->size_r = 1.0f - mfx_rand(m) * MF32(e, 0x108);
    p->pick[0] = (u8)mfx_randn(m, 3); p->pick[1] = (u8)mfx_randn(m, 3);
    for (t = 0; t < 2; t++) {
        u8* sl = e + 0x240 + 0x40 * t;
        u32 cells = (u32)MU8(sl, 0) * MU8(sl, 1);
        p->cell[t] = (u8)mfx_randn(m, (s32)(cells ? cells : 1));
    }
    for (t = 0; t < 2; t++) {
        u8* u = e + 0x348 + 0x30 * t;
        p->uv[t][0] = MF32(u, 0) + mfx_rand2(m) * MF32(u, 8);
        p->uv[t][1] = MF32(u, 4) + mfx_rand2(m) * MF32(u, 12);
        p->uv[t][2] = MF32(u, 16) + mfx_rand2(m) * MF32(u, 24);
        p->uv[t][3] = MF32(u, 20) + mfx_rand2(m) * MF32(u, 28);
        p->uv[t][4] = MF32(u, 32) + mfx_rand2(m) * MF32(u, 36);
    }
    p->phase = (MU32(e, 0x3DC) & 1) ? mfx_rand(m) : 0.0f;
    p->run = (u8)run; p->prun = (u8)prun; p->em = (u8)em;
    if (MU8(e, 0x22)) p->born = *place;
    for (k = 0; k < 3; k++) p->er[k] = p->et[k] = 0.0f;
    p->alive = 1;
    p->nth = mfx_births++;
    p->ribbon = 0;
    if (MU8(e, 0x20) == 5)
        for (i = 0; i < MFX_RIBBONS; i++) {
            MfxRibbon* rb = &w->ribbon[i];
            if (rb->owner < MFX_POOL && pool[rb->owner].alive && pool[rb->owner].ribbon == i + 1) continue;
            rb->owner = (u16)(p - pool); rb->n = 0; rb->head = 0;
            p->ribbon = (u8)(i + 1);
            break;
        }
}
