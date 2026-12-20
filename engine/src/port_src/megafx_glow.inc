/* The Mega scene's missing core light and bands. Coordinates are in units
 * of the script's ball, with +z facing the camera. Use the active camera's
 * projection, including its shake. No screen-sized sprite or extra texture. */
static void mfx_glow_vertex(f32 x, f32 y, f32 z, u32 rgb, f32 a)
{
    GXPosition3f32(x, y, z);
    GXColor4u8((u8)(rgb >> 16), (u8)(rgb >> 8), (u8)rgb, mfx_u8(a));
    GXTexCoord2f32(0.0f, 0.0f);
}

static void mfx_glow_band(f32 inner, f32 outer, u32 colour, f32 start, f32 end)
{
    u32 i;
    GXBegin(0x98, 7, 162);
    for (i = 0; i <= 80; i++) {
        f32 s, c;
        mfx_sincos(6.2831853f * (f32)i / 80.0f, &s, &c);
        mfx_glow_vertex(inner*c, inner*s, 0.0f, colour, start);
        mfx_glow_vertex(outer*c, outer*s, 0.0f, colour, end);
    }
    GXEnd();
    mfx_pass_bytes += 162 * 24;
}

static void mfx_glow_core(s32 frame)
{
    const f32 t = (f32)(frame - 56);
    const f32 a = mfx_ramp(frame, 56, 72) * (1.0f - mfx_ramp(frame, 77, 94));
    const f32 r = 0.5f + a * 0.5f;
    u32 i;
    GXSetBlendMode(1, 4, 1, 0);
    mfx_glow_band(0.0f, r*0.62f, 0x5443f6, a, 0.0f);
    mfx_glow_band(0.0f, r*0.36f, 0x8cbeff, a, 0.0f);
    mfx_glow_band(0.0f, r*0.17f, 0xffffff, a, a);
    mfx_glow_band(r*0.17f, r*0.26f, 0xffffff, a, 0.0f);
    GXBegin(0x90, 7, 48);
    for (i = 0; i < 8; i++) {
        f32 s, c;
        const f32 len = r * (i & 1 ? 0.55f : 0.96f);
        const f32 w = r * (i & 1 ? 0.043f : 0.076f);
        mfx_sincos(0.78539816f * (f32)i + 0.016f*t, &s, &c);
        mfx_glow_vertex(0, 0, 0, 0xffffff, a);
        mfx_glow_vertex(-s*w, c*w, 0, 0x99bdff, 0.0f);
        mfx_glow_vertex(c*len, s*len, 0, 0xb4edff, 0.0f);
        mfx_glow_vertex(0, 0, 0, 0xffffff, a);
        mfx_glow_vertex(s*w, -c*w, 0, 0x99bdff, 0.0f);
        mfx_glow_vertex(c*len, s*len, 0, 0xb4edff, 0.0f);
    }
    GXEnd();
    mfx_pass_bytes += 48 * 24;
}

/* Split a great-circle arc at its bright spine. Taper its cross section
 * along the surface normal to the arc, and fade away behind the sphere.
 * The inclination, angular velocity, phase and thickness are independent. */
static void mfx_orbit(f32 angle, f32 tilt, f32 radius, f32 width, f32 a, u32 colour)
{
    f32 sa, ca, st, ct;
    s32 half, i;
    mfx_sincos(angle, &sa, &ca);
    mfx_sincos(tilt, &st, &ct);
    for (half = -1; half <= 1; half += 2) {
        GXBegin(0x98, 7, 82);
        for (i = 0; i <= 40; i++) {
            f32 s, c, x, y, z, w;
            mfx_sincos(3.14159265f * (f32)i / 40.0f, &s, &c);
            x = radius * (c*ca - s*ct*sa);
            y = radius * (c*sa + s*ct*ca);
            z = radius * (s*st);
            w = (f32)half * width * s;
            mfx_glow_vertex(x, y, z, colour, a * (s > 0.4f ? 1.0f : s * 2.5f));
            mfx_glow_vertex(x - w*sa*st, y + w*ca*st, z - w*ct, colour, 0.0f);
        }
        GXEnd();
        mfx_pass_bytes += 82 * 24;
    }
}

static void mfx_glow(MfxRun* r, f32 view[3][4])
{
    const s32 f = r->frame;
    const f32 unit = r->scale*MFX_BALL;
    f32 m[3][4] = { { unit, 0, 0, 0 }, { 0, unit, 0, 0 }, { 0, 0, unit, 0 } };
    u32 i;
    if (f < 56 || f >= 160) return;
    for (i = 0; i < 3; i++)
        m[i][3] = view[i][0]*r->middle[0] + view[i][1]*r->middle[1] + view[i][2]*r->middle[2] + view[i][3];
    if (!mfx_drawing) mfx_begin(view);
    mfx_vdesc(1);
    GXLoadPosMtxImm(m, 0);
    GXSetNumTexGens(0);
    GXSetNumTevStages(1);
    GXSetTevOrder(0, 0xff, 0xff, 4);
    GXSetTevDirect(0);
    GXSetTevSwapMode(0, 0, 0);
    GXSetTevColorIn(0, 15, 15, 15, 10);
    GXSetTevAlphaIn(0, 7, 7, 7, 5);
    GXSetTevColorOp(0, 0, 0, 0, 1, 0);
    GXSetTevAlphaOp(0, 0, 0, 0, 1, 0);
    GXSetZMode(0, 7, 0);
    GXSetZCompLoc(1);
    GXSetAlphaCompare(7, 0, 0, 7, 0);
    if (f < 94) mfx_glow_core(f);
    if (f > 90) {
        const f32 t = (f32)(f - 90);
        const f32 a = mfx_ramp(f, 90, 108) * (1.0f - mfx_ramp(f, 125, 150));
        const f32 b = mfx_ramp(f, 93, 118) * (1.0f - mfx_ramp(f, 142, 160));
        const f32 radius = 0.48f + 0.56f * mfx_ramp(f, 90, 116);
        f32 s, c;
        GXSetBlendMode(1, 4, 5, 0);
        /* Reconstruct the luminous rim across the coarse facets of the
         * source sphere. Let it disappear into the first shell cracks. */
        mfx_glow_band(radius*0.58f, radius*0.80f, 0xfffaff, 0.0f, 0.98f*b);
        mfx_glow_band(radius*0.80f, radius*0.96f, 0xfffaff, 0.98f*b, 0.98f*b);
        mfx_glow_band(radius*0.96f, radius*1.05f, 0xfffaff, 0.98f*b, 0.0f);
        /* The oblique edge darkens ahead of the break. Keep the core luminous. */
        mfx_glow_band(radius*0.55f, radius*0.88f, 0x713790, 0.0f, 0.19f*b);
        mfx_glow_band(radius*0.88f, radius*0.985f, 0x713790, 0.19f*b, 0.52f*b);
        mfx_glow_band(radius*0.985f, radius*1.07f, 0x713790, 0.52f*b, 0.0f);
        mfx_sincos(0.076f*t, &s, &c);
        if (a > 0.001f) {
            mfx_orbit(t*0.096f, 0.76f+0.38f*s, radius*0.91f, 0.104f, a*0.87f, 0x642094);
            mfx_orbit(t*0.096f+0.12f, 0.67f+0.38f*s, radius*0.94f, 0.035f, a*0.58f, 0xce57fc);
            mfx_orbit(2.49f-t*0.077f, 0.97f+0.37f*c, radius*0.96f, 0.074f, a*0.78f, 0x9131e6);
            mfx_orbit(4.26f+t*0.12f, 0.59f-0.25f*c, radius, 0.059f, a*0.59f, 0xd631f4);
        }
    }
    mfx_done();
}
