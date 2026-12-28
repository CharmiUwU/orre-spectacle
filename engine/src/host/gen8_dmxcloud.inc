/* The red clouds over a giant: Sword shows them over every Dynamax Pokemon, a Gigantamax one or not (bin/archive/g_effect/g_effect.gfpak: a model of
 * 33 puffs in three trails and its motion). Kept as it is in a file of its own, drawn by port_src/xd/dmxcloud.c with the giant's own model.
 * Where: Sword's own table hangs them on a bone of each Pokemon (gpokemon/<model>.gfpak: the bone, how far from it, how wide the ring); the `body` rows
 * have that in each look's own units. They stay level and turn with the giant's facing.
 * When: Sword's scripts turn them on as the entrance ends (command 38: eg_ball01 1036, eg_ball02 760), off as the return or the switch-out begins
 * (eg_down_timeout 0, eg_down_switch 0) and as the faint shrinks it (eg_down_ball 118).
 * The Gigantamax looks came with a still copy baked into their models: hidden while this one is there (their rows say so: a joint of 1000 and up, and
 * the ring's middle in that joint's own frame).
 * COLO_DYNAMAX_CLOUD: the file; none or 0: no clouds but the still ones. */
#if COLO_XD
extern int colo_model_joint(gptr model, int number, f32* m);   /* host/xd/pokemonscale.c */
extern int colo_model_hide_puffs(gptr model);
extern gptr colo_low_alloc(u32 size), colo_xd_texture_alloc(u32 size);
extern void GXPC_StaticMemory(const void* p, unsigned int size), GXPC_MemoryWritten(const void* p, unsigned int size);
static struct { gptr low; u32 frames; u8 tried, shown; } dmcl;
static gptr dmcl_open(void)
{
    if (dmcl.tried) return dmcl.low;
    dmcl.tried = 1;
    const char* path = getenv("COLO_DYNAMAX_CLOUD");
    if (!path || !*path || !strcmp(path, "0")) return 0;
    FILE* f = fopen(path, "rb");
    u8 h[0x40];
    u32 at[11], size = 0;
    if (f && fread(h, 1, sizeof h, f) == sizeof h && !memcmp(h, "DMCL", 4)) {
        for (int i = 0; i < 11; i++) at[i] = (u32)h[4 + 4 * i] << 24 | (u32)h[5 + 4 * i] << 16 | (u32)h[6 + 4 * i] << 8 | h[7 + 4 * i];
        size = (u32)h[0x38] << 24 | (u32)h[0x39] << 16 | (u32)h[0x3A] << 8 | h[0x3B];
        /* (1 its version, then meshes, puffs, frames, frames a second, the places of its parts) */
        const int good = at[0] == 1 && at[1] && at[1] < 64 && at[2] && at[2] < 256 && at[3] && at[3] < 4096 && size <= 8u << 20 &&
                         at[5] + 24 * at[6] <= size && at[7] + 16 * at[1] <= size && at[8] + at[2] <= size && at[9] + 52 * at[2] * at[3] <= size;
        if (good && (dmcl.low = colo_low_alloc(size))) {
            if (fseek(f, 0, SEEK_SET) || fread(G(dmcl.low), 1, size, f) != size) dmcl.low = 0;
            else {   /* (its picture where the texture registers reach: host/xd/menutex.c) */
                const u32 bytes = 4u * (u32)(h[0x30] << 8 | h[0x31]) * (u32)(h[0x32] << 8 | h[0x33]);
                const gptr pic = bytes && at[10] + bytes <= size ? colo_xd_texture_alloc(bytes) : 0;
                if (!pic) dmcl.low = 0;
                else {
                    memcpy(G(pic), G(dmcl.low + at[10]), bytes);
                    GXPC_MemoryWritten(G(pic), bytes);
                    wr32(dmcl.low + 0x2C, pic);
                    dmcl.frames = at[3];
                    GXPC_StaticMemory(G(dmcl.low), size);
                }
            }
        }
    }
    if (f) fclose(f);
    colo_log(dmcl.low ? "gen8: dynamax: the red clouds from %s (%u bytes)\n" : "gen8: dynamax: no red clouds: %s is unreadable (%u)\n", path, size);
    return dmcl.low;
}
/* the clouds' frame over a model, -1: none now */
static int dmcl_frame(gptr model)
{
    for (int i = 0; i < SLOTS; i++) {
        const G8DMon* m = &g8.b[i];
        const s32 grown = (s32)(g8d_now() - m->grow_t0);
        if (m->down) {
            if (m->down_model != model) continue;
            if (m->down == 2 && (m->down_switch || (s32)(g8d_now() - m->down_t0) >= 118)) return -1;
        } else {
            if (!m->on || g8d_model_of(m->out) != model) continue;
            if (m->ret_on || m->cut_on || grown < G8D_GROW) return -1;
        }
        return grown < 0 ? 0 : (int)((u32)grown % dmcl.frames);
    }
    return -1;
}
#include "gen8_dmxroof.inc"
/* where the clouds lie over a model now: the ring's middle, its radius, the sine and cosine of the giant's facing; 0: it has no ring. The storm and
 * the lightning stand in the same frame (host/gen8_dmxaura.inc). */
static int dmcl_ring(gptr model, f32* out)
{
    const f32* b = colo_model_body(model);
    if (!b || b[BODY_CLOUD_R] <= 0.0f) return 0;
    const int own = b[BODY_CLOUD_JOINT] >= 1000.0f;
    const f32 s = g8d_drawn(model, -1.0f, 0.0f), yaw = rdf32(model + 0x28), sn = sinf(yaw), cs = cosf(yaw);
    const f32 *c = b + BODY_CLOUD_X;
    f32 m[12], *p = out;
    const int has = colo_model_joint(model, (int)b[BODY_CLOUD_JOINT] - (own ? 1000 : 0), m);
    if (own && has) for (int k = 0; k < 3; k++) p[k] = m[4 * k] * c[0] + m[4 * k + 1] * c[1] + m[4 * k + 2] * c[2] + m[4 * k + 3];
    else if (own) return 0;
    else {
        for (int k = 0; k < 3; k++) p[k] = has ? m[4 * k + 3] : rdf32(model + 0x18 + 4 * k) - (k == 1 ? colo_dynamax_lower(model) : 0.0f);
        p[0] += s * (cs * c[0] + sn * c[2]); p[1] += s * c[1]; p[2] += s * (cs * c[2] - sn * c[0]);
    }
    out[3] = s * b[BODY_CLOUD_R]; out[4] = sn; out[5] = cs;
    g8d_under_roof(out, rdf32(model + 0x1C) - colo_dynamax_lower(model) + s * b[BODY_TOP]);
    for (int k = 0; k < 6; k++) if (!isfinite(out[k])) return 0;
    return 1;
}
static f32 dxa_shown(gptr model, int part);
/* The storm is a sheet that is seen from beneath only. Sword's lens is never above it: in Max Mindstorm it stands 900 cm up beside a giant of 1,500, and the clouds, which its script
 * leaves there when it takes storm and lightning away, are over the head. Ours looks down on a giant in some Max Moves, because of what lies on the floor round it: from there
 * three red lumps hung in the black air before it, and nothing told what they were. In such a picture they go as the lens climbs over their ring (dmxcloud.c; the
 * lightning too: colo_dynamax_storm_view). In the battle's own views they stay. COLO_DYNAMAX_CLOUDS_ABOVE=1: they stay everywhere, as before */
static int dmcl_from_above(void);      /* (host/gen8_dmxaura.inc) */
/* (game code's, as the model is drawn) the baked file, 0: no clouds over this model now; at: the ring's middle, its radius, the sine and cosine of
 * the giant's facing, the frame, how much of them is there (1; less as a script takes them away: command 38), 1: they go in a view from above */
void* colo_dynamax_cloud(gptr model, gptr at)
{
    if (!g8_giants || !model || !at || !colo_dynamax_model_is(model)) return 0;
    const f32* b = colo_model_body(model);
    if (!b || b[BODY_CLOUD_R] <= 0.0f || !dmcl_open()) return 0;
    const int own = b[BODY_CLOUD_JOINT] >= 1000.0f, f = dmcl_frame(model);
    if (own) colo_model_hide_puffs(model);
    f32 p[9];
    const f32 left = dxa_shown(model, 0);
    if (f < 0 || left < 0.05f || !dmcl_ring(model, p)) return 0;
    p[6] = (f32)f; p[7] = left; p[8] = (f32)dmcl_from_above();
    for (int k = 0; k < 9; k++) wrf32(at + 4 * k, p[k]);
    if (!(dmcl.shown & 1u << (model >> 4 & 7))) {
        dmcl.shown |= 1u << (model >> 4 & 7);
        G8D_LOG("gen8: dynamax: red clouds over %08x at (%.1f %.1f %.1f), ring %.1f\n", model, (double)p[0], (double)p[1], (double)p[2], (double)p[3]);
    }
    return G(dmcl.low);
}
#endif
