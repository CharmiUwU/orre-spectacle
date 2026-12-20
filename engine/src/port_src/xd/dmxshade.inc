/* GX renditions of the Max effects' custom material families. MPTC keeps the
 * three samplers, the authored ramps, vertex colours and the parameter curve.
 * TEV handles the texture math. The view term and diffuse light are evaluated
 * at vertices. Screen refraction is approximated with a second colour. */
enum {
    DX_SIMPLE = 0, DX_RAMP, DX_BURST, DX_VEIL, DX_DOME, DX_WALL, DX_WING,
    DX_RIM, DX_FLASH, DX_FEATHER, DX_COVER, DX_GLOW, DX_SPARK, DX_DEBRIS, DX_CRATER
};
static u8* dx_page;
static u32 dx_style, dx_masks_ready;
static f32 dx_near_z, dx_near_scale, dx_swarm_span, dx_bolt_span;
static f32 dx_smooth(f32 t)
{
    t = dx_clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
static u32 dx_erosion(u32 style) { return style >= DX_BURST && style <= DX_WING; }
static u32 dx_soft_style(void)
{
    return dx_erosion(dx_style) || dx_style == DX_FLASH || dx_style == DX_FEATHER ||
           dx_style == DX_SPARK || dx_style == DX_GLOW || dx_style == DX_CRATER;
}
static u32 dx_lit_style(void) { return dx_erosion(dx_style) || dx_style == DX_RAMP || dx_style == DX_DEBRIS || dx_style == DX_FLASH || dx_style == DX_CRATER; }

static u32 dx_material_style(u8* r, u8* tex[3])
{
    if (!dx_page) return DX_SIMPLE;
    if (S16(r, R_MESH) < 0) {
        if ((dx_prefix(r, "blk") || dx_prefix(r, "fade_end")) && U8(r, R_BILLBOARD) == 3 &&
            F32(r, R_SIZE) == 50.0f && F32(r, R_SIZE + 4) == 50.0f) return DX_COVER;
        if (!tex[2] && tex[0] && ((dx_prefix(r, "hit") && !r[3] && U8(r, R_ALPHA_PROC) == 4) ||
            (dx_bolt_span > 0.0f && dx_prefix(r, "hitmark") && U16(tex[0], 0) == 512 && U16(tex[0], 2) == 512)))
            return DX_SPARK;
        if (!tex[2] && (dx_prefix(r, "line_spark") || dx_prefix(r, "ground_flash") ||
            dx_prefix(r, "hitmark") || dx_prefix(r, "bomb_thunder") || dx_prefix(r, "thunder") ||
            (dx_prefix(r, "center") && !r[6] && !tex[0] && tex[1]))) return DX_FEATHER;
        if (U8(r, 0x9C) && (dx_prefix(r, "left") || dx_prefix(r, "right"))) return DX_GLOW;
        return DX_SIMPLE;
    }
    if (!tex[0] && !tex[1] && !tex[2] && dx_prefix(r, "bom_center")) return DX_FLASH;
    if (dx_prefix(r, "beam_core") || dx_prefix(r, "bom_shock")) return DX_GLOW;
    if (!U8(r, 0x9C)) return DX_SIMPLE;
    if (dx_prefix(r, "fresnel_dorm")) return DX_RIM;
    if (dx_prefix(r, "ground") && !r[6] && tex[0] && tex[2] && U16(tex[0], 0) == 512 &&
        U8(r, R_COLOR_PROC) == 2 && !U8(r, R_ALPHA_PROC)) return DX_CRATER;
    if (!tex[0] || !tex[1] || !tex[2] || U8(r, R_ALPHA_PROC)) return DX_SIMPLE;
    if (U16(tex[1], 2) == 8 && U16(tex[2], 2) == 8 && (dx_prefix(r, "stone") || dx_prefix(r, "pri_rock"))) return DX_DEBRIS;
    /* Smack Down uses a 16x16 specular lookup on the launch rock.
     * Its 8x8 copy already uses the lit path. Multiplying this lookup
     * into surface alpha discards the stone at full resolution. */
    if (dx_prefix(r, "rock_l_mod") && !r[10] && U16(tex[1], 2) == 8 &&
        U16(tex[2], 0) == 16 && U16(tex[2], 2) == 16) return DX_RAMP;
    if (U16(tex[1], 2) == 8 && U16(tex[2], 2) == 8) return DX_RAMP;
    if (dx_prefix(r, "LightParam") || (dx_prefix(r, "core") && !r[4]) || dx_prefix(r, "dorm_diso")) return DX_DOME;
    if (dx_prefix(r, "wall")) return DX_WALL;
    if (dx_prefix(r, "butterfly")) return DX_WING;
    if (dx_prefix(r, "Bom_many") || (dx_prefix(r, "bom") && !r[3])) return DX_BURST;
    if (dx_prefix(r, "smoke") || dx_prefix(r, "worm") || dx_prefix(r, "head") || dx_prefix(r, "ring_smoke") ||
        dx_prefix(r, "ring_aura") || dx_prefix(r, "core_many") || dx_prefix(r, "dorm_out")) return DX_VEIL;
    return DX_SIMPLE;
}

/* The shared Flutterby/Befuddle swarm has a separate butterfly, impact,
 * shock and crater. The target-space scale for the impact can be many times
 * the field scale. Limit only its secondary shells and debris, relative to
 * the actual field separation, with a smooth knee so growth never stalls. */
static void dx_swarm_size(u8* r, f32 size[3], f32 unit)
{
    f32 extent = dx_abs(size[0]), bound = 0.0f, ratio, f;
    u32 i;
    if (dx_swarm_span <= 0.0f) return;
    if (dx_abs(size[2]) > extent) extent = dx_abs(size[2]);
    if (dx_style == DX_BURST) bound = dx_prefix(r, "Bom_many") ? 0.245f : 0.52f;
    else if (dx_style == DX_CRATER) bound = 0.28f; /* authored radius 3 */
    else if (dx_style == DX_DEBRIS) bound = dx_prefix(r, "pri_rock") ? 0.007f : 0.026f; /* radius ~4 */
    else if (dx_style == DX_SPARK) bound = 0.55f;
    else if (dx_style == DX_GLOW && dx_prefix(r, "bom_shock")) bound = 0.68f;
    if (bound <= 0.0f) return;
    ratio = extent * unit / (bound * dx_swarm_span);
    f = 1.0f / dx_sqrt(1.0f + ratio * ratio);
    for (i = 0; i < 3; ++i) size[i] *= f;
}

/* Keep the length of the authored bolt and narrow only the horizontal
 * spread. The separate hit slashes are short-lived sparks, not columns. */
static void dx_bolt_size(u8* r, f32 size[3], f32 unit)
{
    f32 bound, ratio;
    if (dx_style == DX_FEATHER && dx_prefix(r, "line_spark")) bound = 0.42f;
    else if (dx_style == DX_FEATHER && dx_prefix(r, "center")) bound = 0.28f;
    else if (dx_style == DX_SPARK) bound = 0.27f;
    else return;
    ratio = dx_abs(size[0]) * unit / (bound * dx_bolt_span);
    size[0] /= dx_sqrt(1.0f + ratio * ratio);
    if (dx_style == DX_SPARK) {
        ratio = dx_abs(size[1]) * unit / (0.85f * dx_bolt_span);
        size[1] /= dx_sqrt(1.0f + ratio * ratio);
    }
}

/* A tiled GX I8 falloff for the few billboards whose source picture reaches
 * its UV boundary. UV2 is spare on these emitters, so texture scrolling and
 * sprite sheets on UV0/UV1 still animate independently. */
extern void DCFlushRange(void* addr, u32 n);
static void dx_prepare_mask(void)
{
    u8* dst = dx_page + DX_VERTEX_BYTES * DX_VERTEX_COUNT;
    u32 x, y;
    if (dx_masks_ready) return;
    dx_masks_ready = 1;
    for (y = 0; y < 64; ++y) for (x = 0; x < 64; ++x) {
        f32 a = (f32)(x < 32 ? x : 63 - x) * (1.0f / 13.0f);
        f32 b = (f32)(y < 32 ? y : 63 - y) * (1.0f / 12.0f);
        u32 at = ((y >> 2) * 8 + (x >> 3)) * 32 + (y & 3) * 8 + (x & 7);
        f32 sx = ((f32)x - 31.5f) / 31.5f, sy = ((f32)y - 31.5f) / 31.5f;
        f32 radius = dx_clamp01(1.0f - sx * sx - sy * sy);
        dst[at] = dx_u8(dx_smooth(a) * dx_smooth(b));
        dst[at + DX_MASK_SIZE] = dx_u8(radius * radius * radius * radius);
    }
    DCFlushRange(dst, 2 * DX_MASK_SIZE);
}

static void dx_combiner(u32 st, u32 slot, u32 chan, u32 swap)
{
    GXSetTevOrder(st, slot, slot, chan);
    GXSetTevDirect(st);
    GXSetTevSwapMode(st, 0, swap);
    GXSetTevColorOp(st, 0, 0, 0, 1, TEV_PREV);
    GXSetTevAlphaOp(st, 0, 0, 0, 1, TEV_PREV);
}

/* Red in sampler 1 is the diffuse ramp, sampler 2 is specular. The two
 * lookups are addressed by the world-space normal, not by mesh UVs. */
static u32 dx_ramp_tev(void)
{
    dx_combiner(0, 0xFF, 5, 0);
    GXSetTevColorIn(0, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
    GXSetTevAlphaIn(0, CA_ZERO, CA_ZERO, CA_ZERO, CA_RASA);
    dx_combiner(1, 1, 4, 2);
    GXSetTevColorIn(1, CC_CPREV, CC_RASC, CC_TEXC, CC_ZERO);
    GXSetTevAlphaIn(1, CA_ZERO, CA_ZERO, CA_ZERO, CA_RASA);
    dx_combiner(2, 0, 0xFF, 0);
    GXSetTevColorIn(2, CC_ZERO, CC_CPREV, CC_TEXC, CC_ZERO);
    GXSetTevAlphaIn(2, CA_ZERO, CA_APREV, CA_TEXA, CA_ZERO);
    dx_combiner(3, 2, 5, 0);
    GXSetTevColorIn(3, CC_ZERO, CC_TEXC, CC_RASA, CC_CPREV);
    GXSetTevAlphaIn(3, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
    return 4;
}

/* Dissolve where a0 * (1 + 2 * noise2.r) crosses one. Keep the intermediate
 * alpha signed and unclamped until both half biases have been applied. A soft
 * shoulder replaces the source floor operation at the lower output resolution.
 * Sampler 1 mixes the two colours, and the base mask stays independent. */
static u32 dx_erosion_tev(void)
{
    u32 st = 4;
    dx_combiner(0, 2, 4, 1);
    GXSetTevColorIn(0, CC_ZERO, CC_ZERO, CC_ZERO, CC_RASC);
    GXSetTevAlphaIn(0, CA_ZERO, CA_TEXA, CA_RASA, CA_ZERO);
    GXSetTevAlphaOp(0, 0, 0, 1, 0, TEV_PREV);
    dx_combiner(1, 0xFF, 4, 0);
    GXSetTevColorIn(1, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
    GXSetTevAlphaIn(1, CA_RASA, CA_ZERO, CA_ZERO, CA_APREV);
    GXSetTevAlphaOp(1, 0, 2, 0, 0, TEV_PREV);
    dx_combiner(2, 1, 5, 1);
    GXSetTevColorIn(2, CC_CPREV, CC_RASC, CC_TEXA, CC_ZERO);
    GXSetTevAlphaIn(2, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
    GXSetTevAlphaOp(2, 0, 2, 2, 1, TEV_PREV);
    dx_combiner(3, 0, 0xFF, 0);
    if (dx_style == DX_DOME) {
        GXSetTevColorIn(3, CC_ZERO, CC_CPREV, CC_TEXC, CC_CPREV);
        GXSetTevAlphaIn(3, CA_ZERO, CA_ZERO, CA_ZERO, CA_APREV);
    } else {
        GXSetTevColorIn(3, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
        GXSetTevAlphaIn(3, CA_ZERO, CA_APREV, CA_TEXA, CA_ZERO);
    }
    if (dx_style == DX_BURST || dx_style == DX_WALL) {
        dx_combiner(st, 1, 0xFF, 1);
        GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
        GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, CA_TEXA, CA_ZERO);
        ++st;
    }
    dx_combiner(st, 0xFF, 5, 0);
    GXSetTevColorIn(st, CC_ZERO, CC_ZERO, CC_ZERO, CC_CPREV);
    GXSetTevAlphaIn(st, CA_ZERO, CA_APREV, CA_RASA, CA_ZERO);
    return st + 1;
}

static void dx_light_vertex(const f32* nw, f32 view, const f32* param, u8* a, u8* b, f32 uv[3][2])
{
    f32 light = dx_clamp01(0.5f + nw[1] * 0.42f + nw[0] * 0.22f - nw[2] * 0.15f);
    f32 rim = 1.0f - view;
    u32 i;
    if (dx_style == DX_CRATER) {
        /* These authored terrain discs include a dark vertex gradient.
         * Preserve it while tapering the near horizontal skirt into the floor. */
        for (i = 0; i < 3; ++i) {
            f32 base = (f32)a[i], tint = (f32)b[i];
            a[i] = dx_u8((base * (0.25f + 0.5f * light) + 12.0f * light) / 255.0f);
            b[i] = dx_u8((tint * (0.38f + 0.30f * light) + 18.0f * light) / 255.0f);
        }
        a[3] = (u8)(a[3] * (0.27f + 0.65f * dx_smooth(view * 2.6f)));
    } else if (dx_style == DX_RAMP || dx_style == DX_DEBRIS) {
        uv[1][0] = dx_clamp01(light + (param[0] - 0.5f) * 0.24f);
        uv[2][0] = light;
        uv[1][1] = uv[2][1] = 0.5f;
        for (i = 0; i < 3; ++i) {
            f32 l = (f32)a[i], d = (f32)b[i];
            if (dx_style == DX_DEBRIS) {
                f32 fill = 14.0f + 26.0f * light + 13.0f * rim;
                a[i] = dx_u8((fill + l * 0.62f + d * 0.10f) / 255.0f);
                b[i] = dx_u8((fill * 0.64f + d * 0.42f + l * 0.15f) / 255.0f);
            } else {
                a[i] = dx_u8((l * 0.94f + d * 0.23f + 5.0f) / 255.0f);
                b[i] = dx_u8((d * 0.65f + l * 0.24f + 4.0f) / 255.0f);
            }
        }
        b[3] = dx_u8(param[1]);
    } else if (dx_style == DX_FLASH) {
        f32 falloff = dx_smooth(view * 1.9f) * (0.28f + 0.66f * light);
        a[3] = (u8)(a[3] * falloff);
        for (i = 0; i < 3; ++i) a[i] = dx_u8(((f32)a[i] * (0.55f + 0.45f * light) + 56.0f * view * view) / 255.0f);
    } else {
        f32 alpha = dx_smooth(view * 2.8f);
        f32 rim2 = rim * rim;
        if (dx_style == DX_WING) alpha = 1.0f;
        if (dx_style == DX_WALL) alpha *= 0.42f;
        if (dx_style == DX_DOME) {
            f32 edge = rim2 * rim2;
            uv[1][0] = light;
            uv[1][1] = 0.5f;
            for (i = 0; i < 3; ++i) {
                f32 c = (f32)a[i], d = (f32)b[i];
                a[i] = dx_u8((c * (0.055f + light * light * 0.27f + 0.54f * edge) + d * (0.28f + edge)) / 255.0f);
                b[i] = dx_u8((c * (0.24f + light * 0.34f) + d * 0.6f) / 255.0f);
            }
            alpha = 0.88f * dx_smooth(view * 3.5f);
        } else {
            f32 shade = dx_style == DX_WING ? 1.04f + 0.68f * light : 0.66f + 0.5f * light;
            f32 tint = dx_style == DX_WING ? 0.2f : dx_style == DX_VEIL ? 0.95f : 0.42f + 0.46f * rim2;
            for (i = 0; i < 3; ++i) {
                f32 c = (f32)a[i], d = (f32)b[i];
                f32 spec = dx_style == DX_WING ? 30.0f * rim2 : dx_style == DX_BURST ? 34.0f * light * light : 0.0f;
                a[i] = dx_u8((c * shade + d * 0.38f * rim2 + spec) / 255.0f);
                b[i] = dx_u8((c * (1.0f - tint) + d * tint + 22.0f * rim2 + spec) / 255.0f);
            }
            /* The third authored parameter scrolls erosion independently. */
            uv[2][0] += param[2] * 0.08f;
            uv[2][1] += param[2] * 0.045f;
        }
        b[3] = dx_u8(alpha);
    }
}
