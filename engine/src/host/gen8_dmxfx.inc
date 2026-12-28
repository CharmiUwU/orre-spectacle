/* ---- Dynamax's particle effects and Sword's camera shots (XD): the host's half ----
 * Included by host/gen8_dynamax.inc. The file COLO_DYNAMAX_PTCL ('DMXK' version 1) holds Sword's
 * effects for every key (entrance, the returns, Max Guard, each Max and G-Max Move): a key's emitters and meshes, its
 * pictures stored once for all keys (each also at half size), the placements of its sets (DMPL v2) and Sword's camera
 * animations of the entrance. The player is port_src/xd/dmxfx.c (game code); here:
 *
 * - memory: a key's pictures are borrowed from the game's heap (GSmemAllocAlign: XD's GX names a texture by its
 *   physical address, which the port's own memory has none of) as the key starts, given back as it ends; refused, its
 *   pictures at half size; refused again, it plays without particles (its sound and camera still). Its emitters and
 *   meshes go to one of DX_RUNS buffers of the port's own memory made once; the particles' and emitters' pools are the
 *   port's own (colo_dmxfx_work). Each load logs its path, its bytes, its time and the heap's least free.
 * - the stage: where Sword's own stage is in XD's battle (host/gen8_dmxfx_share.h), worked out each step: the
 *   trainer (moved in front of the giant, toward the field's middle, out of its body, as Sword has them), the giant's
 *   feet and its height now, the units (Sword's centimetres in XD's units: the trainer's joint height over 150, the
 *   giant's over 1275 (1500 x 0.85 joints)), the axes (z toward the field's middle).
 * - the entrance's camera: Sword's eg_ball01 pc_start / pc_loop / pc_end (in the trainer's frame) and eg_land01 (the
 *   giant's), by the key's schedule; XD's battle camera held to it (port_src/xd/dmxfx.c colo_dmxfx_camera). Sword's
 *   camera roll is not played (XD's camera has none).
 *
 * Tunables: COLO_DYNAMAX_FX_TRAINER_CM (150), COLO_DYNAMAX_FX_GIANT_CM (1275), COLO_DYNAMAX_FX_TRAINER_GAP (1.15: the
 * trainer's distance from the giant's middle, times its body's reach), COLO_DYNAMAX_FX_HDR (250: colours over 1 drawn
 * up to 2.5 times), COLO_DYNAMAX_FX=0 (none), COLO_DYNAMAX_FX_HALF=1 (the half-size pictures, a test of the fallback),
 * COLO_DYNAMAX_FX_TRAINER_SECTION (the trainer's motion sections played in the entrance, "recall,throw"). */
#if COLO_XD
#include "gen8_dmxfx_share.h"
#include <time.h>
#include <math.h>
extern gptr GSmemAllocAlign(u32 size, u16 align);
extern void GSmemFree(gptr p);
extern void colo_gx_invalidate(gptr addr, u32 len);
extern u32 GSmemGetLargestFree(void);
extern void colo_dmxfx_step(u32 steps);          /* port_src/xd/dmxfx.c */
extern void colo_dmxfx_camera(void);
extern u32 colo_fx_layer_on(void);               /* host/xd/gxfifo.c */
extern f32 colo_model_joint_radius(void* model);
extern f32 colo_model_radius_within(void* model, f32 limit);
extern f32 colo_model_joint_span(void* model, u32 what);
extern void Sequence_GetPosition(gptr seq, gptr vec);
extern void Sequence_SetPosition(gptr seq, gptr vec);
extern void Sequence_DoAnimation(gptr seq, int index);

enum { DXH_KEY = 0x40, DXH_PIC = 0x20, DXH_CAM = 0x20, DXH_MAX_CAM = 16384, DMH_MAX_MODELS = 4096 };
/* The two low bits retain the original schedule kind. Six upper bits
 * extend its camera index, so all v1 records below 256 stay identical. */
static u32 dxh_cam_index(const u8* s) { return (u32)s[2] | ((u32)(s[3] >> 2) << 8); }
static u32 dxh_cam_kind(const u8* s) { return s[3] & 3u; }
static struct {
    FILE* f;
    int tried;
    u32 nkeys, ntex, ncam;
    u8* keys;                  /* the key table (host copy) */
    u8* pics;                  /* the picture table */
    u8* cams;                  /* the camera table */
    f32* camdata[DXH_MAX_CAM];         /* each camera's frames: eye, target, fov, roll */
    gptr place;                /* DMPL, in the port's low memory (the player reads it) */
    u32 place_size;
    gptr stage;                /* DX_RUNS stages */
    gptr blob[DX_RUNS + 1];    /* each run's emitters and meshes; the last: the giants' own effects' (host/gen8_dmxaura.inc) */
    u32 blob_cap;
    gptr scratch;              /* a GSvec for the game's calls */
    u32 least_free, loads, fallbacks, refused;
} dxh;
static u32 dxh_be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 dxh_be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static f32 dxh_bef(const u8* p) { u32 v = dxh_be32(p); f32 f; memcpy(&f, &v, 4); return f; }
static f32 dxh_env(const char* name, f32 def)
{
    const char* e = getenv(name);
    return e && *e && atof(e) > 0.0 ? (f32)atof(e) : def;
}
static int dxh_enabled(void)
{
    const char* e = getenv("COLO_DYNAMAX_FX");
    return !(e && *e == '0');
}
/* ---- Sword's move models (Max / G-Max Moves): the file's DMMD section, header words 0x2C /
 * 0x30. Its CPU part stays in the port's low memory from the first key; each move's GX part (texture coordinates,
 * display lists, textures) and two vertex buffers per object are borrowed from the game's heap while the move plays.
 * The player is port_src/xd/dmxmodel.inc. COLO_GMAXMOVES=0, or a file without the section, leaves all of it off: the
 * moves play as before (the HP windows closed during Sword's shots, the model-placed sets at their guessed places). */
enum { DMH_ON = 0, DMH_KEY, DMH_BASE, DMH_NOBJ, DMH_UNITMODE, DMH_TAB = 8, DMH_MAXOBJ = 16,
       DMH_SCENE_FX = DMH_TAB + 2 * DMH_MAXOBJ, DMH_WORDS = DMH_SCENE_FX + 1 };
static struct {
    int on;
    u32 sec_off, sec_size, low_size, nmodel, nkey, key_off, model_off;
    gptr low;                  /* the section's first low_size bytes (tables, CPU data), in the port's low memory */
    gptr stage;                /* DX_RUNS x DMH_WORDS */
    gptr block[DX_RUNS];       /* each run's GX part in the game's heap */
    u32 block_size[DX_RUNS];
    u32 least_free;
} dmh;
/* a switch set to 0 (dxh_env takes a 0 for "not set") */
static int dmh_off(const char* name) { const char* e = getenv(name); return e && *e == '0'; }
/* room in the game's own memory for the corners' colours of a Max Move's rings (port_src/xd/dmxlayer.inc dxl_rim); 0: none, all of a ring is there */
u32 colo_dynamax_rims(u32 size) { extern gptr colo_low_alloc(u32 size); return dmh_off("COLO_DYNAMAX_RIMS") ? 0 : colo_low_alloc(size); }
/* whether the sheets of a whirl go where they come to our lens, as those rings do; 0: all of them is there */
u32 colo_dynamax_sheets(void) { return !dmh_off("COLO_DYNAMAX_SHEETS"); }
/* whether what stands behind a dome of light is hidden by it (port_src/xd/dmxlayer.inc dxl_dome); 0: it is seen through it */
u32 colo_dynamax_behind(void) { return !dmh_off("COLO_DYNAMAX_BEHIND"); }
static int dmh_enabled(void)
{
    const char* e = getenv("COLO_GMAXMOVES");
    return !(e && *e == '0');
}
/* the number an effect's picture program gets keeps its last value when its curve has no more keys (port_src/xd/dmxlayer.inc dxl_look); COLO_MOVES_FX_HOLD=0: it is 0 from there on */
u32 colo_move_params_hold(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_MOVES_FX_HOLD"); return (u32)on; }
/* Reserve one scene key and the longer of the optional tracks per run. */
enum { DMH_ROCK_BYTES = 0x40 + 0x18 + 26 * 0x20, DMH_TRACK_BYTES = 0x40 + 31 * 0x20 };
static void dmh_open(FILE* f, const u8* head)
{
    const u32 off = dxh_be32(head + 0x2C), size = dxh_be32(head + 0x30);
    u8 h[0x20];
    if (!off || !size || !dmh_enabled()) return;
    if (fseek(f, (long)off, SEEK_SET) || fread(h, 1, sizeof h, f) != sizeof h || memcmp(h, "DMMD", 4) || dxh_be32(h + 4) != 1) {
        colo_log("gen8: dynamax fx: the move models' section is unreadable: none drawn\n");
        return;
    }
    dmh.sec_off = off; dmh.sec_size = size;
    dmh.nmodel = dxh_be32(h + 8); dmh.model_off = dxh_be32(h + 12); dmh.nkey = dxh_be32(h + 16); dmh.key_off = dxh_be32(h + 20);
    dmh.low_size = dxh_be32(h + 24);
    if (dmh.nmodel > DMH_MAX_MODELS || dmh.nkey > 8192 || dmh.low_size > size ||
        dmh.low_size > (192u << 20) || dmh.key_off > dmh.low_size || dmh.model_off > dmh.low_size ||
        dmh.nmodel > (dmh.low_size-dmh.model_off)/0x50 || dmh.nkey > (dmh.low_size-dmh.key_off)/0x40) return;
    dmh.low = colo_low_alloc(((dmh.low_size + 31) & ~31u) + DX_RUNS * DMH_TRACK_BYTES);
    dmh.stage = colo_low_alloc(4 * DMH_WORDS * DX_RUNS);
    if (!dmh.low || !dmh.stage || fseek(f, (long)off, SEEK_SET) || fread(G(dmh.low), 1, dmh.low_size, f) != dmh.low_size) {
        colo_log("gen8: dynamax fx: the move models' %u bytes could not be read: none drawn\n", dmh.low_size);
        return;
    }
    memset(G(dmh.stage), 0, 4 * DMH_WORDS * DX_RUNS);
    dmh.on = 1;
    dmh.least_free = 0xFFFFFFFFu;
    colo_log("gen8: dynamax fx: move models: %u models, %u keys, %u bytes kept (COLO_GMAXMOVES=0: none)\n", dmh.nmodel, dmh.nkey, dmh.low_size);
}
/* (game code's) */
void* colo_dmxmodel_stage(void) { return dmh.on ? G(dmh.stage) : 0; }
static void dmh_w(int r, u32 w, u32 v) { wr32(dmh.stage + 4 * (DMH_WORDS * r + w), v); }
static gptr dmh_key(const char* name)
{
    for (u32 k = 0; dmh.on && k < dmh.nkey; k++) {
        const gptr e = dmh.low + dmh.key_off + 0x40 * k;
        if (!strncmp((const char*)G(e), name, 32)) return e;
    }
    return 0;
}
static u32 dmh_heap_free(void);
static u64 dxh_us(void);
/* (a test's view, with the move models on: each move's drawn frames a second, its worst half second) */
static struct { u64 last, win[30], start; u32 n, frames; f32 worst; } dmh_fps[DX_RUNS];
static void dmh_fps_tick(int r)
{
    const u64 now = dxh_us();
    if (dmh_fps[r].last) {
        const u64 dt = now - dmh_fps[r].last;
        dmh_fps[r].win[dmh_fps[r].n % 30] = dt;
        dmh_fps[r].n++;
        if (dmh_fps[r].n >= 30) {
            u64 sum = 0;
            for (int i = 0; i < 30; i++) sum += dmh_fps[r].win[i];
            const f32 f = sum ? 30.0f * 1e6f / (f32)sum : 0.0f;
            if (dmh_fps[r].worst <= 0.0f || f < dmh_fps[r].worst) dmh_fps[r].worst = f;
        }
    } else dmh_fps[r].start = now;
    dmh_fps[r].frames++;
    dmh_fps[r].last = now;
}
extern void Sequence_SetVisibility(gptr seq, u32 visible);
static u32 dxh_rw(int r, u32 w);
/* Whom a text's view has put out of its picture (host/gen8_dmxcam.inc: dc_tips) stands there again before an attack hides anybody or keeps who
 * is in sight. That view let go of him with the attack's own first picture only, a step after the attack had hidden him: giant Drednaw's claw
 * and shell stood before the lens in giant Centiskorch's Max Darkness. An attack that keeps who is in sight would have left him away for good. */
static void dc_aside_back(void);
/* Sword's poke_visible (c14) in a move: the user or its target hidden for some shots; shown again at the run's end */
static struct { gptr out[2], seq[2]; u8 hidden[2], armed, hp_armed, hp_done; } dmh_vis[DX_RUNS];
static void dmh_show_all(int r)
{
    for (int w = 0; w < 2; w++) {
        if (dmh_vis[r].hidden[w] && dmh_vis[r].out[w] && fightOutPokemon_GetSequencePtr(dmh_vis[r].out[w]) == dmh_vis[r].seq[w])
            Sequence_SetVisibility(dmh_vis[r].seq[w], 1);
        dmh_vis[r].hidden[w] = 0;
    }
    dmh_vis[r].armed = 0; dmh_vis[r].hp_armed = 0; dmh_vis[r].hp_done = 0;
}
static void dmh_visibility(int r, gptr user_out, gptr tgt_out, s32 f, int subject)
{
    const gptr ke = rd32(dmh.stage + 4 * (DMH_WORDS * r + DMH_KEY));
    if (!dmh.on || !rd32(dmh.stage + 4 * (DMH_WORDS * r + DMH_ON)) || !ke || dmh_off("COLO_GMAXMOVES_VISIBLE")) return;
    /* (the run's frame word holds the last run's count until this run's first step: armed at its first frames) */
    if (!dmh_vis[r].armed) { if (subject < 0 && f > 2) return; dmh_vis[r].armed = 1; }
    const u32 n = rd32(ke + 0x28), off = rd32(ke + 0x2C), tsize = dxh_rw(r, DX_W_TSIZE);
    int vis[2] = { 1, 1 };
    for (u32 i = 0; i < n; i++) {
        const gptr ev = dmh.low + off + 0x20 * i;
        if ((s16)rd16(ev) > f) break;
        if (rd16(ev + 4) != 14 || (rd8(ev + 6) && rd8(ev + 6) != tsize)) continue;
        vis[rd8(ev + 10) ? 1 : 0] = rd8(ev + 11) ? 1 : 0;
    }
    /* Max Guard targets itself. */
    if (subject >= 0 && user_out != tgt_out) {
        vis[0] = subject == 0;
        vis[1] = subject == 1;
    }
    for (int w = 0; w < 2; w++) {
        const gptr out = w ? tgt_out : user_out, seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
        if (!seq) continue;
        if (!vis[w] && !dmh_vis[r].hidden[w]) {
            dc_aside_back();
            dmh_vis[r].out[w] = out; dmh_vis[r].seq[w] = seq; dmh_vis[r].hidden[w] = 1;
            Sequence_SetVisibility(seq, 0);
            G8D_LOG("gen8: dynamax fx: move frame %d: the %s hidden (%s)\n", f, w ? "target" : "user", subject >= 0 ? "shot" : "poke_visible");
        } else if (vis[w] && dmh_vis[r].hidden[w]) {
            if (fightOutPokemon_GetSequencePtr(dmh_vis[r].out[w]) == dmh_vis[r].seq[w]) Sequence_SetVisibility(dmh_vis[r].seq[w], 1);
            dmh_vis[r].hidden[w] = 0;
            G8D_LOG("gen8: dynamax fx: move frame %d: the %s shown again\n", f, w ? "target" : "user");
        } else if (!vis[w] && dmh_vis[r].seq[w] == seq && rd8(seq + 6)) Sequence_SetVisibility(seq, 0);      /* (the battle showed it again) */
    }
}
/* The original, undirected camera can retain the HP windows. The directed
 * camera slides them out before the shot and restores them on release. */
extern void fightMenuAllFightOutPokemonCloseStatusMenu(u8 wait);
extern void fightMenuAllFightOutPokemonOpenStatusMenu(u8 flag);
static int dxh_hud_closed;
static void dmh_hp_windows(int r, s32 f)
{
    if (!dmh_vis[r].hp_armed) { if (f > 2) return; dmh_vis[r].hp_armed = 1; }
    if (dmh_vis[r].hp_done || f < 60 || dmh_off("COLO_GMAXMOVES_HP")) return;
    dmh_vis[r].hp_done = 1;
    if (dxh_hud_closed) return;   /* (closed by the shots' own rule: left to it) */
    fightMenuAllFightOutPokemonOpenStatusMenu(1);
    G8D_LOG("gen8: dynamax fx: move frame %d: HP windows opened for the move (Sword's way)\n", f);
}
/* Sword's poke_color (c28) on the run's Pokemon (a return: the giant; a move: who 0 the user, 1 its target): its colour
 * times Sword's multiplier, by XD's own model modulation (GSmodel colour extension 1, as XD's filter effect tints a model:
 * 0x80 its own colour, 0xFF twice it). Sword's keys go to 60 (an HDR glow): each channel is taken to display space
 * (x^(1/2.2), as the particles') and drawn up to twice the model's colour, its hue kept (the brightest channel at x2). XD's own modulation (a
 * shiny's) is kept and multiplied, and put back when the keys come back to 1 and at the run's end. COLO_GMAXMOVES_COLOR=0: none.
 * The keys' fourth value: how far the body shows its bare colours, without the light on it (1, and some moves say 10: not at all lit). Not how far
 * the colour counts: Bulk Up, Acid Armor and Tri Attack go through a row of colours with a 0 all the way. An ordinary move starts and ends its
 * fades at "1 1 1, 0" or, as often in the older ones, at "1.55 1.55 1.55, 1" (Mud-Slap, Swagger, Synthesis): the body as it stands either
 * way. So a body without light is that much darker there; ours stays lit and is taken down by it (dmh_bare). */
static f32 dmh_bare(f32 share) { share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share; return 1.0f - share + share / 1.55f; }
extern u32 GSmodelIsModulationEnabled(gptr model);
extern void GSmodelGetModulationColor(gptr model, gptr color);
extern void GSmodelSetModulationColor(gptr model, gptr color);
extern void GSmodelEnableModulation(gptr model, gptr color);
extern void GSmodelDisableModulation(gptr model);
static gptr dxh_model_of_seq(gptr seq);
static struct { gptr out[2], model[2]; u8 had[2], saved[2][4], on[2], armed, past[2]; f32 times[2][3]; } dmh_col[DX_RUNS];
static void dmh_color_put_back(int r, int w)
{
    if (!dmh_col[r].on[w]) return;
    const gptr out = dmh_col[r].out[w], seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (seq && dxh_model_of_seq(seq) == dmh_col[r].model[w] && dxh.scratch) {
        if (dmh_col[r].had[w]) {
            for (int k = 0; k < 4; k++) wr8(dxh.scratch + 48 + k, dmh_col[r].saved[w][k]);
            GSmodelSetModulationColor(dmh_col[r].model[w], dxh.scratch + 48);
        } else GSmodelDisableModulation(dmh_col[r].model[w]);
    }
    dmh_col[r].on[w] = 0;
}
int xdmax_polish(void);
static void dmh_tint(int r, int w, gptr out, gptr model, const f32* rgb, s32 f, int mode)
{
    if (dmh_col[r].on[w] && dmh_col[r].model[w] != model) dmh_col[r].on[w] = 0;   /* (another model now: not ours to put back) */
    const int first = !dmh_col[r].on[w];
    if (first) {
        dmh_col[r].on[w] = 1; dmh_col[r].out[w] = out; dmh_col[r].model[w] = model;
        dmh_col[r].had[w] = (u8)(GSmodelIsModulationEnabled(model) & 0xFF);
        if (dmh_col[r].had[w]) { GSmodelGetModulationColor(model, dxh.scratch + 48); for (int k = 0; k < 4; k++) dmh_col[r].saved[w][k] = rd8(dxh.scratch + 48 + k); }
        else { dmh_col[r].saved[w][0] = dmh_col[r].saved[w][1] = dmh_col[r].saved[w][2] = 0x80; dmh_col[r].saved[w][3] = 0xFF; }
        G8D_LOG("gen8: dynamax fx: frame %d: Sword's poke_color on the %s (%s modulation %02x%02x%02x)\n", f, mode == 2 ? "Pokemon" : w ? "target" : "user",
                dmh_col[r].had[w] ? "its own" : "no", dmh_col[r].saved[w][0], dmh_col[r].saved[w][1], dmh_col[r].saved[w][2]);
    }
    f32 m[3], top = 0.0f;
    for (int k = 0; k < 3; k++) { m[k] = rgb[k] > 0.0f ? (f32)pow((double)rgb[k], 1.0 / 2.2) : 0.0f; if (m[k] > top) top = m[k]; }
    /* Sword multiplies the picture in linear light and lets each channel run full on its own, so (8, 10, 30) on a return is
       a white blaze with blue left only in its darks. Keeping the ratios below a ceiling (1.35 in a return) made that a blue
       Pokemon, and (30, 50, 5) a green one. The modulation ends at twice its own brightness; what is past that comes with
       the drawing (mxp_tone_begin, host/max_points.inc). The entrance and the ordinary moves keep theirs. */
    const int real = !dmh_off("COLO_DYNAMAX_FX_SIZES") && (mode == 2 || (mode == 3 && dxh_rw(r, DX_W_MODE) == 3));
    const float ceiling = real ? top : mode == 2 && xdmax_polish() ? 1.35f : 2.f;
    dmh_col[r].past[w] = real && top > 1.99f;
    memcpy(dmh_col[r].times[w], m, sizeof m);
    for (int k = 0; k < 3; k++) {
        const f32 v = (f32)dmh_col[r].saved[w][k] * (top > ceiling ? m[k] * ceiling / top : m[k]);
        wr8(dxh.scratch + 48 + k, (u8)(v >= 255.0f ? 255 : v <= 0.0f ? 0 : (u32)(v + 0.5f)));
    }
    wr8(dxh.scratch + 51, dmh_col[r].saved[w][3]);
    if (first && !dmh_col[r].had[w]) GSmodelEnableModulation(model, dxh.scratch + 48);
    else GSmodelSetModulationColor(model, dxh.scratch + 48);
}
static f32 gmm_progress(s32 f, int start, int end);
/* A short fill on the subject side of the shell. Leave the script's
 * environmental dimmer and, in particular, the Snooze exit wipe intact.
 * These are linear light multipliers before dmh_tint's gamma conversion. */
static void gmm_fill(const char* key, s32 f, f32 cur[2][3], int any[2])
{
    int w = 1, start, up, down, end;
    float amount;
    if (!strncmp(key, "gmax-snooze", 32)) {
        start=115; up=141; down=266; end=276; amount=.35f;
    } else if (!strncmp(key, "gmax-rapidflow", 32)) {
        start=194; up=210; down=318; end=333; amount=.50f;
    } else if (!strncmp(key, "gmax-oneblow", 32)) {
        start=226; up=248; down=338; end=356; amount=1.35f;
    } else if (!strncmp(key, "gmax-drumsolo", 32)) {
        start=213; up=245; down=283; end=315; amount=.40f;
    } else if (!strncmp(key, "gmax-windrage", 32) || !strncmp(key, "max-bug", 32)
               || !strncmp(key, "gmax-befuddle", 32)) {
        w=0; start=0; up=28; down=84; end=98; amount=1.9f;
    } else return;
    const f32 light = 1.f + amount * (gmm_progress(f,start,up) - gmm_progress(f,down,end));
    for (int k=0; k<3; ++k) cur[w][k] *= light;
    any[w]=1;
}
static void dmh_poke_color(int r, gptr user_out, gptr tgt_out, s32 f, int mode)
{
    const gptr ke = rd32(dmh.stage + 4 * (DMH_WORDS * r + DMH_KEY));
    if (!dmh.on || !rd32(dmh.stage + 4 * (DMH_WORDS * r + DMH_ON)) || !ke || !dxh.scratch || dmh_off("COLO_GMAXMOVES_COLOR")) return;
    if (!dmh_col[r].armed) { if (f > 2) return; dmh_col[r].armed = 1; }   /* (the frame word: last run's until this one's first step) */
    const u32 n = rd32(ke + 0x28), off = rd32(ke + 0x2C), tsize = mode == 3 ? dxh_rw(r, DX_W_TSIZE) : 0;
    f32 cur[2][3] = { { 1, 1, 1 }, { 1, 1, 1 } }, from[2][3] = { { 1, 1, 1 }, { 1, 1, 1 } }, bare[2] = { 0, 0 }, began[2] = { 0, 0 };
    const int own = !strncmp((const char*)G(ke), "move-", 5);       /* (a Max Move's end at "1 1 1, 1": as they were) */
    int any[2] = { 0, 0 };
    /* A return's last light goes from tick 162 to 209 in the script, whose shot stays until 279. Ours gives the battle's own
       view back at 185 (G8C_REND_F and 4), and a second giant's return, where both sides had one, begins with that same picture: the
       first stood there still blue. The colour does not change from 141 to 162, so its way back begins at 146: gone at 176. */
    if (mode == 2 && f > 146 && !strncmp((const char*)G(ke), "return", 32) && !dmh_off("COLO_DYNAMAX_FX_SIZES")) f = 162 + (f - 146) * 47 / 30;
    for (u32 i = 0; i < n; i++) {
        const gptr ev = dmh.low + off + 0x20 * i;
        const s32 a = (s16)rd16(ev), b = (s16)rd16(ev + 2);
        const u32 c = rd16(ev + 4);
        if (a > f) break;
        if ((c != 28 && c != 29) || (tsize && rd8(ev + 6) && rd8(ev + 6) != tsize)) continue;
        const int w = mode == 3 && rd8(ev + 10) ? 1 : 0;
        if (c == 29) { for (int k = 0; k < 3; k++) from[w][k] = rdf32(ev + 12 + 4 * k); began[w] = rdf32(ev + 24); continue; }
        f32 t = b > a ? (f32)(f - a) / (f32)(b - a) : 1.0f;
        if (t > 1.0f) t = 1.0f;
        for (int k = 0; k < 3; k++) cur[w][k] = from[w][k] + (rdf32(ev + 12 + 4 * k) - from[w][k]) * t;
        bare[w] = began[w] + (rdf32(ev + 24) - began[w]) * t;
        any[w] = 1;
    }
    for (int w = 0; own && w < 2; w++) for (int k = 0; k < 3; k++) cur[w][k] *= dmh_bare(bare[w]);
    /* (That fill was for a dimmer that took the Pokemon down with the stage. Their light stays now, and with it a pale giant, Sandaconda in Max
       Flutterby, was plain white: only with the older sizes.) */
    if (mode == 3 && dxh_rw(r, DX_W_MODE) == 3 && !dmh_off("COLO_GMAXMOVES_DIRECTOR") && dmh_off("COLO_DYNAMAX_FX_SIZES"))
        gmm_fill((const char*)G(ke), f, cur, any);
    for (int w = 0; w < 2; w++) {
        const gptr out = w ? tgt_out : user_out, seq = out ? fightOutPokemon_GetSequencePtr(out) : 0, model = dxh_model_of_seq(seq);
        if (!any[w]) continue;
        if (fabsf(cur[w][0] - 1.0f) < 1e-3f && fabsf(cur[w][1] - 1.0f) < 1e-3f && fabsf(cur[w][2] - 1.0f) < 1e-3f) { dmh_color_put_back(r, w); continue; }
        if (!model) continue;
        dmh_tint(r, w, out, model, cur[w], f, mode);
    }
}
/* Sword's easings (0 linear, then Sine Quad Cubic Quart Quint Expo Circ Back, each In Out InOut; others smooth) */
static f32 dmh_ease_in(int fam, f32 t)
{
    switch (fam) {
    case 0: return 1.0f - (f32)cos(t * 1.5707963);
    case 1: return t * t;
    case 2: return t * t * t;
    case 3: return t * t * t * t;
    case 4: return t * t * t * t * t;
    case 5: return t <= 0.0f ? 0.0f : (f32)pow(2.0, 10.0 * (t - 1.0));
    case 6: return 1.0f - (f32)sqrt(1.0 - t * t);
    case 7: return t * t * (2.70158f * t - 1.70158f);
    default: return t * t * (3.0f - 2.0f * t);
    }
}
static f32 dmh_ease(u32 e, f32 t)
{
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    if (!e || e > 33) return t;
    const int fam = (int)(e - 1) / 3, kind = (int)(e - 1) % 3;
    if (kind == 0) return dmh_ease_in(fam, t);
    if (kind == 1) return 1.0f - dmh_ease_in(fam, 1.0f - t);
    return t < 0.5f ? 0.5f * dmh_ease_in(fam, 2.0f * t) : 1.0f - 0.5f * dmh_ease_in(fam, 2.0f - 2.0f * t);
}
/* Sword's world-space camera keys (c47) of the move, over the Pokemon-frame shots (c50) the schedule plays: the move's
 * world has its origin at the target's feet, z toward the user, Sword units the target's (its height / 120; a giant /
 * 1,500). Each key eases from the camera of the frame before it to its own. 1: eye, at, fov changed. */
/* The field unit: Sword's move world puts the user 1,400 of its units from the target (its stage's own
 * places, and the Chi Strike hand / One Blow fist paths that Sword's own camera follows); XD's field puts them 112
 * apart. The target's unit (its height / 120) is ~0.125 for a Blissey, so Sword's places and shots landed 1.6 times
 * too far out (behind the user, up in the stands). Places in that world (these camera keys, the sets' ground offsets)
 * take the smaller of the two units; effect sizes keep theirs. COLO_GMAXMOVES_FIELDUNIT=0 turns it off. */
static f32 gmm_uf;
static f32 gmm_tcm;     /* the target's centimetre in a file with the scripts' own numbers, else 0 */
static f32 gmm_wide[2]; /* how much wider the director's shots of the target are, before the strike and after it (0: as planned) */
static f32 gmm_side;    /* from which side it films the target instead: degrees from its front (0: as planned) */
static int gmm_front;   /* 1: a guard whose shield stands where Sword puts it, well before the body: filmed as Sword does, nearly from the front */
static f32 gmm_rock[2]; /* a rock that comes out of the floor before the user: the middle of the two, how high a picture holds them (0: none) */
f32 colo_dynamax_rock(u32 run, f32 unit, u32 what);      /* (host/max_points.inc) */
/* A Sword shot key with fov 0 means 'fov unchanged', but the pack bakes the shots per frame and so ramps
 * linearly into and out of 0 (Befuddle and Max Flutterby 60 -> 0 -> 60 over frames 0-90, Snooze 60 -> 0 -> 68 over
 * 0-86, Vine Lash and Hydrosnipe 0 from their start): read as a fov, the shots zoom onto a few pixels (the flat pink
 * screen, the stands' railings close up). For a row inside such a ramp the fov is the key's before it, held through
 * the zeros and then eased to the key after it (with no key before, the key after it). COLO_GMAXMOVES_FOVKEEP=0 off. */
static f32 gmm_shot_fov(const f32* ra0, s32 rows, s32 k)
{
#define GMM_FV(i) ra0[24 * (i) + 6]
    const f32 f = GMM_FV(k);
    if (!dmh.on || dmh_off("COLO_GMAXMOVES_FOVKEEP")) return f;
    for (s32 a = 0; a < rows; a++) {
        if (GMM_FV(a) > 0.05f) continue;
        s32 b = a;
        while (b + 1 < rows && GMM_FV(b + 1) <= 0.05f) b++;
        s32 L = a, R = b;   /* (the straight ramp into the zeros, and the one out of them) */
        if (a > 0) {
            const f32 sl = GMM_FV(a - 1) - GMM_FV(a);
            L = a - 1;
            while (L > 0 && fabsf((GMM_FV(L - 1) - GMM_FV(L)) - sl) < 0.05f) L--;
        }
        if (b + 1 < rows) {
            const f32 sr = GMM_FV(b + 1) - GMM_FV(b);
            R = b + 1;
            while (R + 1 < rows && fabsf((GMM_FV(R + 1) - GMM_FV(R)) - sr) < 0.05f) R++;
        }
        if (k >= L && k <= R) {
            const f32 vn = GMM_FV(R) > 0.05f ? GMM_FV(R) : 45.0f;
            const f32 vp = a > 0 ? GMM_FV(L) : vn;
            if (k <= b || R <= b) return vp;
            return vp + (vn - vp) * (f32)(k - b) / (f32)(R - b);
        }
        a = b;
    }
    return f;
#undef GMM_FV
}
static int dmh_camera(int r, s32 f, const f32* tf, const f32* tez, f32 th, f32* eye, f32* at, f32* fov)
{
    if (!dmh.on || dmh_off("COLO_GMAXMOVES_CAM47")) return 0;
    const gptr ke = rd32(dmh.stage + 4 * (DMH_WORDS * r + DMH_KEY));
    if (!ke || !rd32(dmh.stage + 4 * (DMH_WORDS * r + DMH_ON))) return 0;
    const u32 n = rd32(ke + 0x30), off = rd32(ke + 0x34), tsize = dxh_rw(r, DX_W_TSIZE);
    int last = -1, first = -1;
    for (u32 i = 0; i < n; i++) {
        const gptr ev = dmh.low + off + 0x28 * i;
        if ((s16)rd16(ev) > f) break;
        if (rd8(ev + 6) && rd8(ev + 6) != tsize) continue;
        if (rd16(ev + 4) == 50) first = -1; else if (first < 0) first = (int)i;
        last = (int)i;
    }
    if (last < 0 || first < 0 || rd16(dmh.low + off + 0x28 * (u32)last + 4) != 47) return 0;
    f32 u = th / (tsize == 62 ? 1500.0f : 120.0f);
    if (gmm_uf > 0.0f && gmm_uf < u && !dmh_off("COLO_GMAXMOVES_FIELDUNIT")) u = gmm_uf;
    if (gmm_tcm > 0.0f) u = gmm_tcm;
    const f32 fx[3] = { tez[2], 0.0f, -tez[0] };   /* (up x forward) */
    for (int i = first; i <= last; i++) {
        const gptr ev = dmh.low + off + 0x28 * (u32)i;
        if (rd16(ev + 4) != 47 || (rd8(ev + 6) && rd8(ev + 6) != tsize)) continue;
        const s32 a = (s16)rd16(ev), b = (s16)rd16(ev + 2);
        const f32 t = b > a ? dmh_ease(rd8(ev + 7), (f32)(f - a) / (f32)(b - a)) : 1.0f;
        f32 v[7];
        for (int k = 0; k < 7; k++) v[k] = rdf32(ev + 8 + 4 * k);
        if (rd8(ev + 0x24)) {   /* offsets in the camera's own axes (right, up, back), from the camera of the moment */
            f32 cz[3] = { eye[0] - at[0], eye[1] - at[1], eye[2] - at[2] }, cx[3], cy[3], n;
            n = (f32)sqrt((double)(cz[0] * cz[0] + cz[1] * cz[1] + cz[2] * cz[2]));
            if (n < 1e-4f) continue;
            for (int k = 0; k < 3; k++) cz[k] /= n;
            cx[0] = cz[2]; cx[1] = 0.0f; cx[2] = -cz[0];   /* (world up x back) */
            n = (f32)sqrt((double)(cx[0] * cx[0] + cx[2] * cx[2]));
            if (n < 1e-4f) { cx[0] = 1.0f; cx[2] = 0.0f; n = 1.0f; }
            cx[0] /= n; cx[2] /= n;
            cy[0] = cz[1] * cx[2] - cz[2] * cx[1]; cy[1] = cz[2] * cx[0] - cz[0] * cx[2]; cy[2] = cz[0] * cx[1] - cz[1] * cx[0];
            for (int k = 0; k < 3; k++) {
                eye[k] += t * u * (cx[k] * v[0] + cy[k] * v[1] + cz[k] * v[2]);
                at[k] += t * u * (cx[k] * v[3] + cy[k] * v[4] + cz[k] * v[5]);
            }
            if (v[6] > 1.0f) *fov += (v[6] - *fov) * t;
            continue;
        }
        for (int k = 0; k < 3; k++) {
            const f32 up = k == 1 ? 1.0f : 0.0f;
            const f32 e2 = tf[k] + u * (fx[k] * v[0] + up * v[1] + tez[k] * v[2]);
            const f32 a2 = tf[k] + u * (fx[k] * v[3] + up * v[4] + tez[k] * v[5]);
            eye[k] += (e2 - eye[k]) * t; at[k] += (a2 - at[k]) * t;
        }
        if (v[6] > 1.0f) *fov += (v[6] - *fov) * t;
    }
    return 1;
}
/* ---- the camera rule every move and return shot goes through (not the entrance's) ----
 * Sword's shots are made round Sword's Pokemon in a huge flat stadium; their offsets, kept in the Pokemon's drawn
 * size for the framing, put the eye 300-450 units out, where XD's rooms have their stands (XD's own battle camera
 * never leaves radius ~113, height 27.5; the battle grid is the same in every room). Each room's clear space is
 * measured from its own geometry (gmm_rooms.inc, per 5 degrees and height band). Each step:
 *   1. the subject: of the Pokemon the shot frames (the user and its target, or the returning Pokemon), the one
 *      nearest the look;
 *   2. when the subject would be out of the picture, the look is turned toward it, the least that brings it in;
 *   3. when the eye is not inside the room's clear space (or under the floor), it is pulled in along its ray (from the eye inward) toward
 *      the look-at point (toward the subject when that point itself is not clear) until it is, and out of the shown
 *      Pokemon's bodies (a move's shots): Sword's direction
 *      and field of view are kept.
 * COLO_GMAXMOVES_CAMRULE=0: Sword's eye as it is. COLO_GMAXMOVES_CAM_MARGIN: units kept from the room's
 * geometry (28). Only with this section loaded (dmh.on). */
#include "gmm_rooms.inc"
extern u16 fightFloor_GetFightFloorDataId(gptr floor);
static int gmm_room_k = -1;
static u32 gmm_room_was = 0xFFFFFFFFu;
static struct { u32 frames, pulled, turned; f32 most; } gmm_rule[DX_RUNS];
static const u16* gmm_room(void)
{
    const u32 row = fightFloor_GetFightFloorDataId(0);
    if (row != gmm_room_was) {
        gmm_room_was = row; gmm_room_k = -1;
        for (int k = 0; k < (int)sizeof gmm_room_row; k++) if (gmm_room_row[k] == row) gmm_room_k = k;
        G8D_LOG("gen8: dynamax fx: camera rule: battlefield row %u, %s\n", row, gmm_room_k >= 0 ? "its clear space measured" : "not measured (XD's battle camera's reach)");
    }
    return gmm_room_k >= 0 ? gmm_room_clear[gmm_room_k] : NULL;
}
/* the room's clear radius round the field's middle at this point's direction and height over the floor */
static f32 gmm_room_radius(const u16* t, const f32* p, f32 y)
{
    if (!t) return y < 40.0f ? 160.0f : 0.0f;   /* (a room not measured: the smallest measured room's floor reach) */
    if (y >= (f32)gmm_room_bands[GMM_NB]) return 0.0f;
    const f32 a = (f32)atan2((double)p[2], (double)p[0]) * (180.0f / 3.14159265f);
    int s = (int)floorf((a < 0.0f ? a + 360.0f : a) / (360.0f / GMM_NS));
    f32 best = 1e9f;
    for (int b = 0; b < GMM_NB; b++) {   /* (the bands the eye's 4 units up or down reach) */
        if (y + 4.0f < (f32)gmm_room_bands[b] || y - 4.0f >= (f32)gmm_room_bands[b + 1]) continue;
        for (int ds = -1; ds <= 1; ds++) {
            const int ss = ((s + ds) % GMM_NS + GMM_NS) % GMM_NS;
            const f32 v = (f32)t[ss * GMM_NB + b];
            if (v < best) best = v;
        }
    }
    return best;
}
static int gmm_clear(const u16* t, const f32* p, f32 floor, f32 margin)
{
    const f32 y = p[1] - floor;
    if (y < 2.0f) return 0;
    return sqrtf(p[0] * p[0] + p[2] * p[2]) <= gmm_room_radius(t, p, y) - margin;
}
/* 1 when q is inside 85% of the picture of a camera at eye looking along d (unit), field of view fov (4:3) */
static int gmm_in_frame(const f32* eye, const f32* d, const f32* q, f32 tv)
{
    f32 v[3] = { q[0] - eye[0], q[1] - eye[1], q[2] - eye[2] };
    const f32 z = v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
    if (z <= 0.01f) return 0;
    f32 rx[3] = { -d[2], 0.0f, d[0] };
    const f32 rn = sqrtf(rx[0] * rx[0] + rx[2] * rx[2]);
    if (rn < 1e-4f) return 1;
    rx[0] /= rn; rx[2] /= rn;
    const f32 up[3] = { rx[1] * d[2] - rx[2] * d[1], rx[2] * d[0] - rx[0] * d[2], rx[0] * d[1] - rx[1] * d[0] };
    const f32 x = v[0] * rx[0] + v[2] * rx[2], y = v[0] * up[0] + v[1] * up[1] + v[2] * up[2];
    return fabsf(y) <= tv * 0.85f * z && fabsf(x) <= tv * (4.0f / 3.0f) * 0.85f * z;
}
/* the shown Pokemon's bodies (feet xyz, radius, height) the pulled-in eye must stay out of (the call sites fill them) */
static f32 gmm_body[2][5];
static int gmm_nbody;
static int gmm_in_body(const f32* p)
{
    for (int b = 0; b < gmm_nbody; b++) {
        const f32 dx = p[0] - gmm_body[b][0], dz = p[2] - gmm_body[b][2];
        if (dx * dx + dz * dz < gmm_body[b][3] * gmm_body[b][3] && p[1] < gmm_body[b][1] + gmm_body[b][4]) return 1;
    }
    return 0;
}
/* (XD's bound test (GSboundIsInViewFast) keeps a model's bound of its normal size, so a giant whose feet
 *  are off the picture - Sword's shots looking up at it from close by, e.g. Vine Lash 1-150 - was not drawn at all and the
 *  shot showed the dome. While a move's or a return's shots run, the user's and the target's models count as in view,
 *  as the entrance's do (xdmax_visible); host/xd/coop.c asks gmm_visible. COLO_GMAXMOVES_BOUNDS=0: XD's test alone) */
extern gptr GSmodelGetBound(gptr);
extern u32 colo_retrace_count(void);
static gptr gmm_bounds[4];
static u32 gmm_bounds_at;
int gmm_visible(gptr b)
{
    if (!b || colo_retrace_count() - gmm_bounds_at > 2) return 0;
    for (int i = 0; i < 4; i++) if (b == gmm_bounds[i]) return 1;
    return 0;
}
static void gmm_keep_drawn(int r, gptr user_out, gptr tgt_out)
{
    if (dmh_off("COLO_GMAXMOVES_BOUNDS")) return;
    const u32 now = colo_retrace_count();
    if (now != gmm_bounds_at) { for (int i = 0; i < 4; i++) gmm_bounds[i] = 0; gmm_bounds_at = now; }
    (void)r;
    for (int w = 0; w < 2; w++) {
        const gptr out = w ? tgt_out : user_out, seq = out ? fightOutPokemon_GetSequencePtr(out) : 0, model = seq ? dxh_model_of_seq(seq) : 0;
        if (!model) continue;
        const gptr b = GSmodelGetBound(model);
        for (int i = 0; i < 4; i++) if (!gmm_bounds[i] || gmm_bounds[i] == b) { gmm_bounds[i] = b; break; }
    }
}
static void gmm_cam_rule(int r, s32 f, f32* eye, f32* at, f32 fov, const f32 (*sub)[3], int nsub, f32 floor)
{
    if (!dmh.on || dmh_off("COLO_GMAXMOVES_CAMRULE") || nsub == 0) return;
    /* (nsub -1: both hidden; sub[0] the field's middle on the floor. The look is turned onto it too, held
     *  inside the frame's inner half, so that a shot waiting while Sword hides both Pokemon shows the field, not the
     *  stands or the roof; COLO_GMAXMOVES_EMPTYLOOK=0: only the eye's pull, as before) */
    const int empty = nsub < 0;
    const int look = nsub > 0 || !dmh_off("COLO_GMAXMOVES_EMPTYLOOK");
    if (nsub < 0) nsub = 1;
    const u16* t = gmm_room();
    const f32 margin = dxh_env("COLO_GMAXMOVES_CAM_MARGIN", 28.0f);
    f32 d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
    const f32 n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (n < 1e-3f) return;
    for (int i = 0; i < 3; i++) d[i] /= n;
    int best = 0;
    f32 bestc = -2.0f;
    for (int k = 0; k < nsub; k++) {
        const f32 q[3] = { sub[k][0] - eye[0], sub[k][1] - eye[1], sub[k][2] - eye[2] };
        const f32 qn = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        const f32 c = qn > 1e-3f ? (q[0] * d[0] + q[1] * d[1] + q[2] * d[2]) / qn : 1.0f;
        if (c > bestc) { bestc = c; best = k; }
    }
    const f32* s0 = sub[best];
    gmm_rule[r].frames++;
    f32 turned = 0.0f, n2 = n;
    /* 2. the eye in along its ray until it is in the room's clear space */
    f32 pulled = 0.0f;
    if (gmm_in_body(eye)) {   /* (Sword's eye inside a Pokemon as XD draws it: backed out along the look, away from it) */
        for (int k = 1; k <= 48; k++) {
            const f32 s = 1.0f + (f32)k / 16.0f, p[3] = { at[0] + s * (eye[0] - at[0]), at[1] + s * (eye[1] - at[1]), at[2] + s * (eye[2] - at[2]) };
            if (!gmm_in_body(p) && p[1] > floor) { for (int i = 0; i < 3; i++) eye[i] = p[i]; pulled = -(s - 1.0f); break; }
        }
    }
    if (!gmm_clear(t, eye, floor, margin)) {
        f32 pv[3] = { at[0], at[1], at[2] };
        if (!gmm_clear(t, pv, floor, margin)) { pv[0] = s0[0]; pv[1] = s0[1]; pv[2] = s0[2]; }
        if (!gmm_clear(t, pv, floor, margin)) { pv[0] = 0.0f; pv[1] = floor + 20.0f; pv[2] = 0.0f; }
        f32 last = 0.0f;   /* (from the eye inward: the first point of the ray inside the clear space) */
        for (int k = 95; k >= 1; k--) {
            const f32 s = (f32)k / 96.0f, p[3] = { pv[0] + s * (eye[0] - pv[0]), pv[1] + s * (eye[1] - pv[1]), pv[2] + s * (eye[2] - pv[2]) };
            if (gmm_clear(t, p, floor, margin) && !gmm_in_body(p)) { last = s; break; }
        }
        int raised = 0;
        if (last <= 0.0f && !(gmm_clear(t, pv, floor, margin) && !gmm_in_body(pv))) {
            /* (no such point - the ray runs from below the floor through one Pokemon's body into the other's: Sword's
             *  eye raised straight up, over the floor and then over the body it is in, still looking at the
             *  same point (Mesagoza's Vine Lash 180-300 had the eye under the floor behind Venusaur);
             *  COLO_GMAXMOVES_RAISE=0: Sword's eye kept, as before) */
            last = 1.0f;
            if (!dmh_off("COLO_GMAXMOVES_RAISE")) {
                if (eye[1] < floor + margin) eye[1] = floor + margin;
                /* (raised until the eye is out of the bodies and its sight line to the look point clears them: the
                 *  first 70% of the line, the look point itself being in the subject's body) */
                for (int k = 0; k < 120; k++) {
                    int hit = gmm_in_body(eye);
                    for (int j = 1; j <= 14 && !hit; j++) {
                        const f32 u = 0.05f * (f32)j, q[3] = { eye[0] + u * (at[0] - eye[0]), eye[1] + u * (at[1] - eye[1]), eye[2] + u * (at[2] - eye[2]) };
                        hit = gmm_in_body(q);
                    }
                    if (!hit) break;
                    eye[1] += margin * 0.5f;
                }
                raised = 1;
            }
        }
        pulled = 1.0f - last;
        if (!raised) for (int i = 0; i < 3; i++) eye[i] = pv[i] + last * (eye[i] - pv[i]);
        gmm_rule[r].pulled++;
        if (pulled > gmm_rule[r].most) gmm_rule[r].most = pulled;
    }
    /* 3. the look onto the subject, from the eye where it now is (after the pull: a pulled-in eye had lost
     *    the subject below the frame) */
    d[0] = at[0] - eye[0]; d[1] = at[1] - eye[1]; d[2] = at[2] - eye[2];
    {
        const f32 dn = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dn < 1e-3f) return;
        for (int i = 0; i < 3; i++) d[i] /= dn;
        n2 = dn;
    }
    /* (when Sword's look point is above the subject's top - its shot aims at an effect high over the
     *  Pokemon, which XD draws small or not at all - the subject is held inside the frame's inner 60%, not at its edge,
     *  so the shot shows the Pokemon and not the roof and the upper stands; COLO_GMAXMOVES_HIGHLOOK=0 off) */
    f32 tvf = empty ? 0.5f : 1.0f;
    if (!empty && best < gmm_nbody && at[1] > gmm_body[best][1] + gmm_body[best][4] && !dmh_off("COLO_GMAXMOVES_HIGHLOOK")) tvf = 0.6f;
    const f32 tv = tanf(fov * 0.5f * (3.14159265f / 180.0f)) * tvf;
    if (look && !gmm_in_frame(eye, d, s0, tv)) {
        f32 q[3] = { s0[0] - eye[0], s0[1] - eye[1], s0[2] - eye[2] };
        const f32 qn = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        if (qn > 1e-3f) {
            for (int i = 0; i < 3; i++) q[i] /= qn;
            f32 lo = 0.0f, hi = 1.0f, dm[3];
            for (int it = 0; it < 18; it++) {
                const f32 m = 0.5f * (lo + hi);
                for (int i = 0; i < 3; i++) dm[i] = d[i] + m * (q[i] - d[i]);
                const f32 mn = sqrtf(dm[0] * dm[0] + dm[1] * dm[1] + dm[2] * dm[2]);
                for (int i = 0; i < 3; i++) dm[i] /= mn > 1e-5f ? mn : 1.0f;
                if (gmm_in_frame(eye, dm, s0, tv)) hi = m; else lo = m;
            }
            for (int i = 0; i < 3; i++) dm[i] = d[i] + hi * (q[i] - d[i]);
            const f32 mn = sqrtf(dm[0] * dm[0] + dm[1] * dm[1] + dm[2] * dm[2]);
            if (mn > 1e-5f) {
                turned = acosf(fmaxf(-1.0f, fminf(1.0f, (d[0] * dm[0] + d[1] * dm[1] + d[2] * dm[2]) / mn))) * (180.0f / 3.14159265f);
                for (int i = 0; i < 3; i++) { d[i] = dm[i] / mn; at[i] = eye[i] + d[i] * n2; }
            }
            gmm_rule[r].turned++;
        }
    }
    if ((pulled != 0.0f || turned > 0.0f) && (f % 30) == 0)
        G8D_LOG("gen8: dynamax fx: camera rule: frame %d: subject %d, eye pulled in %.0f%%, look turned %.1f degrees -> eye (%.1f %.1f %.1f) at (%.1f %.1f %.1f)\n",
                f, best, (double)(pulled * 100.0f), (double)turned, (double)eye[0], (double)eye[1], (double)eye[2], (double)at[0], (double)at[1], (double)at[2]);
}
static void gmm_cam_rule_report(int r)
{
    if (!gmm_rule[r].frames) return;
    G8D_LOG("gen8: dynamax fx: camera rule: run %d: %u shot frames, eye pulled in on %u (at most %.0f%%), look turned on %u\n", r,
            gmm_rule[r].frames, gmm_rule[r].pulled, (double)(gmm_rule[r].most * 100.0f), gmm_rule[r].turned);
    memset(&gmm_rule[r], 0, sizeof gmm_rule[r]);
}
static void dmh_color_put_back(int r, int w);
static void dmh_free(int r)
{
    gmm_cam_rule_report(r);
    if (!dmh.on) return;
    dmh_show_all(r);
    dmh_color_put_back(r, 0); dmh_color_put_back(r, 1); dmh_col[r].armed = 0;
    if (dmh_fps[r].frames > 30 && dmh_fps[r].last > dmh_fps[r].start)
        colo_log("gen8: dynamax fx: move run %d: %u frames in %.2f s: %.1f a second, the worst half second %.1f\n", r, dmh_fps[r].frames,
                 (double)(dmh_fps[r].last - dmh_fps[r].start) / 1e6, (double)(dmh_fps[r].frames - 1) * 1e6 / (double)(dmh_fps[r].last - dmh_fps[r].start),
                 (double)dmh_fps[r].worst);
    memset(&dmh_fps[r], 0, sizeof dmh_fps[r]);
    dmh_w(r, DMH_ON, 0);
    dmh_w(r, DM_PARTICLE_RING, 0);
    if (dmh.block[r]) { GSmemFree(dmh.block[r]); dmh.block[r] = 0; }
    dmh.block_size[r] = 0;
}
/* a move starts on run r: its objects, their models' GX part read into one block of the game's heap */
static void dmh_start(int r, const char* key, u32 tsize)
{
    if (!dmh.on) return;
    dmh_free(r);
    const gptr ke = dmh_key(key);
    if (!ke) return;
    const u32 nobj = rd32(ke + 0x20) < DMH_MAXOBJ ? rd32(ke + 0x20) : DMH_MAXOBJ, obj_off = rd32(ke + 0x24);
    static u32 gx_at[DMH_MAX_MODELS];
    u32 total = 0, dyn_at[DMH_MAXOBJ];
    for (u32 i = 0; i < dmh.nmodel; i++) gx_at[i] = 0xFFFFFFFFu;
    for (u32 i = 0; i < nobj; i++) {
        const gptr ob = dmh.low + obj_off + 0x18 * i;
        const s32 mi = (s16)rd16(ob + 2);
        const u32 size = rd8(ob + 8);
        dyn_at[i] = 0xFFFFFFFFu;
        if (mi < 0 || (u32)mi >= dmh.nmodel || (size && size != tsize)) continue;
        const gptr md = dmh.low + dmh.model_off + 0x50 * (u32)mi;
        if (rd32(md + 0x3C) & 1) continue;
        if (gx_at[mi] == 0xFFFFFFFFu) { gx_at[mi] = total; total += (rd32(md + 0x38) + 31) & ~31u; }
        dyn_at[i] = total; total += 2 * rd32(md + 0x44);
    }
    dmh_w(r,7,0);
    dmh_w(r, DMH_KEY, ke); dmh_w(r, DMH_BASE, dmh.low); dmh_w(r, DMH_NOBJ, nobj);
    {   /* COLO_GMAXMOVES_UNIT: 0 (default) the models and a normal target's sets in Sword's per-Pokemon units; 1 both in
         * the giant's height / 4,500; 2 the models in Sword's, the sets in the giant's height / 4,500 */
        const char* um = getenv("COLO_GMAXMOVES_UNIT");
        dmh_w(r, DMH_UNITMODE, um && (*um == '1' || *um == '2') ? (u32)(*um - '0') : 0);
    }
    for (u32 i = 0; i < DMH_MAXOBJ; i++) { dmh_w(r, DMH_TAB + 2 * i, 0); dmh_w(r, DMH_TAB + 2 * i + 1, 0); }
    /* The original models take precedence over particle detail. Keep enough
     * contiguous space free for the battle, or use the old direct draw path. */
    const u32 vtx_at = (total + 31u) & ~31u;
    u32 scratch = DX_PAGE_SIZE * DX_VERTEX_PAGES;
    if (dmh_off("COLO_GMAXMOVES_MATERIALS") || (strncmp(key, "max-", 4) && strncmp(key, "gmax-", 5) && strncmp(key, "move-", 5)) ||
        GSmemGetLargestFree() < vtx_at + scratch + (8u << 20) ||
        (colo_fx_layer_on() && (!strncmp(key, "move-", 5) || (rd32(dxh.blob[r] + 0x2C) & 0x100u))))   /* (their particles do not pass through here: port_src/xd/dmxlayer.inc) */
        scratch = 0;
    if (total || scratch) {
        const u64 t0 = dxh_us();
        gptr block = GSmemAllocAlign(scratch ? vtx_at + scratch : total, 32);
        if (!block && scratch) {
            scratch = 0;
            if (total) block = GSmemAllocAlign(total, 32);
        }
        if (!block) {
            colo_log("gen8: dynamax fx: key %s: the game's heap refused the move models' %u bytes: drawn without them\n", key, total);
        } else {
            int ok = 1;
            for (u32 mi = 0; ok && mi < dmh.nmodel; mi++) {
                if (gx_at[mi] == 0xFFFFFFFFu) continue;
                const gptr md = dmh.low + dmh.model_off + 0x50 * mi;
                const u32 sz = rd32(md + 0x38);
                ok = !fseek(dxh.f, (long)(dmh.sec_off + rd32(md + 0x34)), SEEK_SET) && fread(G(block + gx_at[mi]), 1, sz, dxh.f) == sz;
            }
            if (!ok) { GSmemFree(block); colo_log("gen8: dynamax fx: key %s: a move model could not be read\n", key); }
            else {
                /* (the heap can hand out memory that GX still knows as a copy of the screen, a Pokemon's shadow: as in dxh_load) */
                colo_gx_invalidate(block, total);
                dmh.block[r] = block; dmh.block_size[r] = scratch ? vtx_at + scratch : total;
                if (scratch) {
                    dmh_w(r, DM_PARTICLE_RING, block + vtx_at);
                    G8D_LOG("gen8: dynamax fx: %s: indexed mesh reservoir %u bytes\n", key, scratch);
                }
                for (u32 i = 0; i < nobj; i++) {
                    if (dyn_at[i] == 0xFFFFFFFFu) continue;
                    const gptr ob = dmh.low + obj_off + 0x18 * i;
                    dmh_w(r, DMH_TAB + 2 * i, block + gx_at[(s16)rd16(ob + 2)]);
                    dmh_w(r, DMH_TAB + 2 * i + 1, block + dyn_at[i]);
                }
                colo_log("gen8: dynamax fx: key %s: %u move model objects, %u bytes of the game's heap, read in %u us\n", key, nobj, total,
                         (u32)(dxh_us() - t0));
            }
        }
    }
    dmh_w(r, DMH_ON, 1);
    const u32 fr = dmh_heap_free();
    if (fr < dmh.least_free) dmh.least_free = fr;
    G8D_LOG("gen8: dynamax fx: heap free %u bytes (largest %u) with the move models (least seen with them %u)\n", fr, GSmemGetLargestFree(),
            dmh.least_free);
}
static int dxh_open(void)
{
    if (dxh.tried) return dxh.f != 0;
    dxh.tried = 1;
    const char* path = getenv("COLO_DYNAMAX_PTCL");
    FILE* f = path && *path && dxh_enabled() ? fopen(path, "rb") : NULL;
    u8 head[0x40];
    if (!f) { if (path && *path) colo_log("gen8: dynamax fx: %s not read: no particles\n", path); return 0; }
    if (fread(head, 1, sizeof head, f) != sizeof head || memcmp(head, "DMXK", 4) || dxh_be32(head + 4) != 1) {
        fclose(f); colo_log("gen8: dynamax fx: %s is no Dynamax particle file\n", path); return 0;
    }
    dxh.nkeys = dxh_be32(head + 8); dxh.ntex = dxh_be32(head + 16); dxh.ncam = dxh_be32(head + 32);
    const u32 key_off = dxh_be32(head + 12), tex_off = dxh_be32(head + 20), place_off = dxh_be32(head + 24);
    dxh.place_size = dxh_be32(head + 28);
    const u32 cam_off = dxh_be32(head + 36);
    if (dxh.ncam > DXH_MAX_CAM || dxh.nkeys > 8192 || dxh.ntex > 262144 ||
        !dxh.place_size || dxh.place_size > (128u << 20)) { fclose(f); return 0; }
    dxh.keys = malloc((size_t)dxh.nkeys * DXH_KEY);
    dxh.pics = malloc((size_t)dxh.ntex * DXH_PIC);
    dxh.cams = malloc((size_t)(dxh.ncam ? dxh.ncam : 1) * DXH_CAM);
    dxh.place = colo_low_alloc(dxh.place_size);
    int ok = dxh.keys && dxh.pics && dxh.cams && dxh.place && dxh.ncam <= DXH_MAX_CAM;
    ok = ok && !fseek(f, (long)key_off, SEEK_SET) && fread(dxh.keys, DXH_KEY, dxh.nkeys, f) == dxh.nkeys;
    ok = ok && !fseek(f, (long)tex_off, SEEK_SET) && fread(dxh.pics, DXH_PIC, dxh.ntex, f) == dxh.ntex;
    ok = ok && (!dxh.ncam || (!fseek(f, (long)cam_off, SEEK_SET) && fread(dxh.cams, DXH_CAM, dxh.ncam, f) == dxh.ncam));
    ok = ok && !fseek(f, (long)place_off, SEEK_SET) && fread(G(dxh.place), 1, dxh.place_size, f) == dxh.place_size;
    for (u32 c = 0; ok && c < dxh.ncam; c++) {
        const u32 n = dxh_be32(dxh.cams + DXH_CAM * c + 24), at = dxh_be32(dxh.cams + DXH_CAM * c + 28);
        if (n > 131072) { ok=0; break; }
        if (!n) continue;
        u8* raw = malloc((size_t)n * 32);
        dxh.camdata[c] = malloc((size_t)n * 32);
        ok = raw && dxh.camdata[c] && !fseek(f, (long)at, SEEK_SET) && fread(raw, 32, n, f) == n;
        for (u32 k = 0; ok && k < n * 8; k++) dxh.camdata[c][k] = dxh_bef(raw + 4 * k);
        free(raw);
    }
    u32 cap = 0;
    for (u32 k = 0; ok && k < dxh.nkeys; k++) { const u32 s = dxh_be32(dxh.keys + DXH_KEY * k + 36); if (s > cap) cap = s; }
    if (cap > (64u << 20)) ok=0;
    dxh.blob_cap = (cap + 31) & ~31u;
    for (int r = 0; ok && r < DX_RUNS; r++) ok = (dxh.blob[r] = colo_low_alloc(dxh.blob_cap)) != 0;
    dxh.stage = ok ? colo_low_alloc(4 * DX_STAGE_WORDS * DX_STAGES) : 0;
    dxh.scratch = ok ? colo_low_alloc(64) : 0;
    ok = ok && dxh.stage && dxh.scratch;
    if (!ok) { fclose(f); colo_log("gen8: dynamax fx: %s could not be read: no particles\n", path); return 0; }
    memset(G(dxh.stage), 0, 4 * DX_STAGE_WORDS * DX_STAGES);
    dxh.f = f;
    dxh.least_free = 0xFFFFFFFFu;
    dmh_open(f, head);
    colo_log("gen8: dynamax fx: %s: %u keys, %u pictures, %u cameras; placements %u bytes, emitter buffers 2 x %u bytes\n",
             path, dxh.nkeys, dxh.ntex, dxh.ncam, dxh.place_size, dxh.blob_cap);
    return 1;
}
/* (game code's) */
void* colo_dmxfx_stage(void) { return dxh.stage ? G(dxh.stage) : 0; }
void* colo_dmxfx_work(u32 size)
{
    static gptr work;
    static u32 have;
    if (!work && size) {
        work = colo_low_alloc(size);
        if (work) { memset(G(work), 0, size); have = size; }
        colo_log("gen8: dynamax fx: %u bytes for the particles and emitters %s\n", size, work ? "made" : "not made: none drawn");
    }
    return work && have >= size ? G(work) : 0;
}
/* a shot's trail as long behind it as in the source, though our two stand farther apart (port_src/xd/dmxtrail.inc); COLO_MOVES_FX_TRAILS=0: it stays where it was let out */
u32 colo_move_trails(void) { static int on = -1; if (on < 0) on = !dmh_off("COLO_MOVES_FX_TRAILS"); return (u32)on; }
static u32 dxh_notes_left;
void colo_dmxfx_note(u32 what, u32 a, u32 b, u32 c)
{
    if (what == 100) {   /* (a test's view: the player's passes, 12 after each 60 frames of a run) */
        if (!dxh_notes_left || !getenv("COLO_DYNAMAX_FX_PASS_LOG")) return;
        dxh_notes_left--;
        G8D_LOG("gen8: dynamax fx: pass camera %08x cobj %08x retrace %u\n", a, b, c);
        return;
    }
    if (what >= 101 && what <= 103) {
        G8D_LOG("gen8: dynamax fx: drawn %s: %.2f %.2f %.2f\n", what == 101 ? "quad corner 0" : what == 102 ? "quad corner 2 (x y, alpha)" : "mesh vertex",
                (double)(s32)a / 100.0, (double)(s32)b / 100.0, what == 102 ? (double)c : (double)(s32)c / 100.0);
        return;
    }
    G8D_LOG("gen8: dynamax fx: note %u: %u %u %u\n", what, a, b, c);
}

static int dxh_key_index(const char* name)
{
    for (u32 k = 0; k < dxh.nkeys; k++) if (!strncmp((const char*)dxh.keys + DXH_KEY * k, name, 32)) return (int)k;
    return -1;
}
static gptr dxh_place_key(const char* name)
{
    const gptr p = dxh.place;
    if (!p || rd32(p) != 0x444D504Cu) return 0;
    const u32 n = rd32(p + 8), at = rd32(p + 12);
    for (u32 k = 0; k < n; k++) {
        const gptr e = p + at + 0x30 * k;
        if (!strncmp((const char*)G(e), name, 32)) return e;
    }
    return 0;
}

#include "gmm_director.inc"

/* ---- a run ---- */
typedef struct {
    int on, key;
    gptr block;                /* the key's pictures in the game's heap (0: none) */
    u32 block_size;
    int pics;                  /* 1 full, 2 half, 0 none */
    G8DMon* m;
    gptr out;
    int mode;                  /* 1 entrance, 2 return, 3 move */
    u32 t0;                    /* g8_clock at the script's frame 0 */
    s32 last_f;
    f32 ez[3];
    f32 ut, ug, h_full, h_own_world;
    f32 trainer_h;
    u32 started_at;            /* (the step it started: a run that never ends is ended) */
    u32 load_us;
    int cam;                   /* 1: it holds the camera */
    gptr tgt;                  /* (a move) its target */
    f32 reach;                 /* (a move) the user's body's reach round its feet */
    f32 th, hnow_cam;          /* (a move) its target's height, the user's, for Sword's shots */
    u8 attack_hud;            /* closed while this move holds its camera */
    u8 closing;               /* (a move) 1: its shots are over, its camera goes on the next tick; 2: its camera went, its last effects still play; 3: that comes on the next tick */
    GmmTravel shot_track;
#if !COLO_XD
    f32 previous_eye[3];
    int previous_held;
#endif
    gptr cast_paused;
    f32 shot_h[2], shot_reach[2]; /* fixed framing measurements for a mode-3 move */
    f32 most, sky[2], wide[2], side; int seen;   /* what the shots show (dxh_pictures) */
    f32 eye[4];                                  /* where our eye is as the target is struck, and its lens (0: not known) */
    s32 own;                                     /* from this tick on Sword's own shot shows the target (dxh_owns; 0: ours does) */
    u8 signs;                                    /* the game's signs of its status that wait for its end (dxh_signs) */
    f32 guard;                 /* (Max Guard) the centimetre its shield fits our picture with (dxh_guard_cm; 0: not known yet) */
    u8 exact;                  /* its file has the scripts' own places and sizes (header flag 0x100) */
    u8 sizes;                  /* 0: COLO_DYNAMAX_FX_SIZES=0, sizes, points and tint as they were (to compare) */
    f32 cm[2];                 /* our units in a centimetre of Sword's script at the user and at a giant target (dxh_giant_cm) */
    int shots;                 /* (an entrance) Sword's shots wanted: its cut-scene plays (m->cut_on ends at the growth's end) */
    int native;
    u8 down;                   /* (a return) its faint's, Sword's eg_down_ball (host/gen8_dynamax.inc g8d_down_play): its shots, its size */                /* (an entrance) the native XD entrance poses the trainer: XD's own motion is left alone */
    gptr tseq;                 /* (an entrance, fallback) the trainer whose motion sections it played, 0: none */
    u8 tflags;                 /* its ModelSequence flags before (+0x54; bit 8: a section that holds its last pose) */
} DxhRun;
static DxhRun dxr[DX_RUNS + 1];             /* (the last: the giants' own effects' pictures, never a run) */
static int mvfx_live(int r);
static void mvfx_released(int r);
static int mvd_closes(int r);      /* (host/move_doubles.inc: the same for an ordinary move of two against two) */
static void mvfx_reset(void);
static void mvh_frame(int r, const DxhRun* x, s32 f), mvh_over(void);      /* (host/move_halves.inc) */
static void mvf_over(gptr user, gptr tgt), mvf_step(void);      /* (host/move_fell.inc) */
static void mvfx_frame(int r, DxhRun* x, s32 f, const f32* feet, f32 hnow);   /* (ordinary moves: host/moves_fx.inc) */
static int cmfx_live(int r), cmfx_field(int r);
static void cmfx_released(int r);
static void cmfx_reset(void);
static void cmfx_frame(int r, s32 f);          /* (mode 5, the battle's common effects: host/common_fx.inc) */
static void cmfx_hold(void);
static void mxp_update(int r, const f32* feet, f32 height, const f32* ez, const f32* tfeet, f32 theight);   /* (host/max_points.inc) */
static int mxp_point(u32 run, int w, u32 point, f32* out);

/* Maushold guards as a family. Only its own Max Guard emitter should use group dimensions. */
int colo_dmxfx_family_shield(u32 run)
{
    if (run >= DX_RUNS || !dxh.keys) return 0;
    const DxhRun* x = &dxr[run];
    if (!x->on || x->mode != 3 || !x->out || (u32)x->key >= dxh.nkeys) return 0;
    if (strncmp((const char*)dxh.keys + DXH_KEY * x->key, "max-guard", 32)) return 0;
    if (g6m_national(x->out) != 925) return 0;
    const char* enabled = getenv("COLO_BATTLE_POLISH");
    return enabled && atoi(enabled) != 0;
}

static u64 dxh_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000u + (u64)ts.tv_nsec / 1000u;
}
/* the game's current OSAlloc heap's free bytes in all (host/xd/harness.inc's "heap" table: HeapArray's {size, free
 * list, used list}, free cells {prev, next, size}) */
static u32 dxh_heap_free(void)
{
    const gptr heaps = rd32(0x804EAA80u);
    u32 total = 0, cells = 0;
    for (int h = 0; heaps && h < 16; h++) {   /* (every heap: the one GSmem's blocks come from is not always the current) */
        if ((s32)rd32(heaps + 12u * (u32)h) <= 0) continue;
        for (gptr c = rd32(heaps + 12u * (u32)h + 4); c && cells < 100000; c = rd32(c + 4), cells++) total += rd32(c + 8);
    }
    return total;
}
static u32 dmh_heap_free(void) { return dxh_heap_free(); }
static void dxh_heap_note(const char* when)
{
    const u32 free_now = dxh_heap_free(), largest = GSmemGetLargestFree();
    if (free_now < dxh.least_free) dxh.least_free = free_now;
    G8D_LOG("gen8: dynamax fx: heap free %u bytes (largest %u) %s (least seen %u)\n", free_now, largest, when, dxh.least_free);
}
/* the key's file into the run's buffer, its pictures into the game's heap (full size; refused: half; refused: none) */
static int dxh_load(int r, int key, int want_half)
{
    const u8* ke = dxh.keys + DXH_KEY * key;
    const u32 blob_off = dxh_be32(ke + 32), blob_size = dxh_be32(ke + 36), list_off = dxh_be32(ke + 40), n = dxh_be32(ke + 44);
    const u64 t_start = dxh_us();
    DxhRun* x = &dxr[r];
    const gptr blob = dxh.blob[r];
    x->block = 0; x->block_size = 0; x->pics = 0;
    if (blob_size < 64 || blob_size > dxh.blob_cap || n > 65536 || fseek(dxh.f, (long)blob_off, SEEK_SET) || fread(G(blob), 1, blob_size, dxh.f) != blob_size) return 0;
    /* A zero-set MPTC record is valid for model- or camera-only moves.
     * An incomplete texture table must never redirect writes past the blob. */
    const u32 ntab = rd32(blob + 0x18), toff = rd32(blob + 0x1C);
    if (memcmp(G(blob),"MPTC",4) || rd32(blob+4)!=2 || n!=ntab ||
        toff>blob_size || n>(blob_size-toff)/32) return 0;
    const gptr table = blob+toff;
    u16* list = malloc((size_t)(n ? n : 1) * 2);
    u8 lb[2];
    if (!list) return 0;
    if (n && fseek(dxh.f, (long)list_off, SEEK_SET)) { free(list); return 0; }
    for (u32 i = 0; i < n; i++) {
        if (fread(lb,1,2,dxh.f)!=2 || (list[i]=dxh_be16(lb))>=dxh.ntex) { free(list); return 0; }
    }
    /* each picture's place in the block: 32-aligned, full or half */
    for (int pass = want_half ? 2 : 1; pass <= 2 && !x->block; pass++) {
        u32 total = 0;
        for (u32 i = 0; i < n && i < ntab; i++) {
            const u8* pe = dxh.pics + DXH_PIC * list[i];
            const u32 size=dxh_be32(pe + (pass == 1 ? 12 : 24));
            if (size > (128u << 20) || total > (128u << 20)-size) { free(list); return 0; }
            total += (size+31u) & ~31u;
        }
        if (!total) { x->pics = 0; break; }
        const gptr block = GSmemAllocAlign(total, 32);
        if (!block) { dxh.refused++; colo_log("gen8: dynamax fx: the game's heap refused %u bytes (%s size pictures)\n", total, pass == 1 ? "full" : "half"); continue; }
        u32 at = 0;
        int ok = 1;
        for (u32 i = 0; ok && i < n && i < ntab; i++) {
            const u8* pe = dxh.pics + DXH_PIC * list[i];
            const u32 off = dxh_be32(pe + (pass == 1 ? 8 : 20)), size = dxh_be32(pe + (pass == 1 ? 12 : 24));
            const gptr te = table + 0x20 * i;
            ok = !fseek(dxh.f, (long)off, SEEK_SET) && fread(G(block + at), 1, size, dxh.f) == size;
            if (pass == 2) {   /* (the half-size picture's size and format in the emitter file's table) */
                wr16(te, dxh_be16(pe + 16)); wr16(te + 2, dxh_be16(pe + 18));
                if (pe[5]) wr8(te + 4, pe[5]);
            }
            wr32(te + 8, (block + at) - blob);   /* (from the file's start, wrapping: as port_src/megafx_core.inc's) */
            wr32(te + 12, size);
            at += (size + 31) & ~31u;
        }
        if (!ok) { GSmemFree(block); colo_log("gen8: dynamax fx: a picture could not be read\n"); break; }
        /* The heap can reuse an address that GX still associates with a
         * shadow copy. Publish these CPU writes before any GX texture load. */
        colo_gx_invalidate(block, total);
        x->block = block; x->block_size = total; x->pics = pass;
        if (pass == 2) dxh.fallbacks++;
    }
    free(list);
    x->load_us = (u32)(dxh_us() - t_start);
    dxh.loads++;
    colo_log("gen8: dynamax fx: key %s: %u bytes of emitters, %u pictures: %s (%u bytes of the game's heap), read in %u us\n",
             (const char*)ke, blob_size, n, x->pics == 1 ? "full size" : x->pics == 2 ? "HALF size (the heap refused full)" : !n ? "no textures in key" : "NO particles (the heap refused)",
             x->block_size, x->load_us);
    dxh_heap_note("with it");
    return 1;
}
/* The game's own signs of one that is frozen or sleeps, ice about it, letters over its head, are two generators of its sequence. Each is made once, for
 * the size its Pokemon has then, and what it has thrown stays in the world: when a sleeper became a giant, the letters that it had breathed as a small one
 * stood before its belly, one of them as large as its body in the near shot. They are away while it grows or goes back, and are made anew when that is
 * over, by its size of then (patches/series-xd/922), if it still sleeps. COLO_DYNAMAX_SIGNS=0: as before. */
static void dxh_signs(DxhRun* x, int over)
{
    extern void GSparticleDestroyGenerator(gptr generator, u8 now);
    extern void Sequence_SetStatus(gptr seq, u8 status);
    const gptr seq = x->out && (x->mode == 1 || x->mode == 2) && !x->down ? fightOutPokemon_GetSequencePtr(x->out) : 0;
    if (!dxh_model_of_seq(seq) || dmh_off("COLO_DYNAMAX_SIGNS")) { if (over) x->signs = 0; return; }
    for (int i = 0; i < 2; i++) {       /* (ModelSequence: m_iceGen and its flag 4, status 2; m_sleepGen and its flag 2, status 1) */
        const gptr sign = rd32(seq + 0xB4 + 4 * i);
        if (!over && sign) {
            if (!(x->signs >> i & 1)) G8D_LOG("gen8: dynamax fx: the sign of its %s is away while it changes its size\n", i ? "sleep" : "ice");
            GSparticleDestroyGenerator(sign, 1);
            wr32(seq + 0xB4 + 4 * i, 0);
            x->signs |= 1 << i;
        } else if (over && (x->signs >> i & 1) && !sign && (rd8(seq + 0x54) & (i ? 2 : 4))) Sequence_SetStatus(seq, i ? 1 : 2);     /* (out of sight itself: the game hides its sign with the next step) */
    }
    if (over) x->signs = 0;
}
static void dxh_trainer_motion_back(DxhRun* x);
extern void GSmodelSetShadowFlags(gptr model, u32 flags);
extern void GSmodelClearShadowFlags(gptr model, u32 flags);
static void dxh_face_back(int r);       /* (below: who was turned for a Max Move) */
static void dxh_free(int r)
{
    DxhRun* x = &dxr[r];
    dxh_face_back(r);
    if (x->cast_paused && x->out && g8d_model_of(x->out) == x->cast_paused)
        GSmodelSetShadowFlags(x->cast_paused, 1);
    x->cast_paused = 0;
    dxh_signs(x, 1);
    if (x->mode == 4) mvfx_released(r);
    if (x->mode == 5) cmfx_released(r);
    dxh_trainer_motion_back(x);
    if (x->block) {
        GSmemFree(x->block);
        G8D_LOG("gen8: dynamax fx: run %d's %u bytes given back to the game's heap\n", r, x->block_size);
        x->block = 0;
        dxh_heap_note("after");
    }
    dmh_free(r);
    if (x->attack_hud) {
        fightMenuAllFightOutPokemonOpenStatusMenu(1);
        x->attack_hud = 0;
        G8D_LOG("gen8: dynamax fx: HP windows reopened after attack at step %u\n", g8d_now());
    }
    x->on = 0; x->pics = 0;
}

/* the stage words */
static void dxh_w(int r, u32 w, u32 v) { wr32(dxh.stage + 4 * (DX_STAGE_WORDS * r + w), v); }
static void dxh_f(int r, u32 w, f32 v) { wrf32(dxh.stage + 4 * (DX_STAGE_WORDS * r + w), v); }
static u32 dxh_rw(int r, u32 w) { return rd32(dxh.stage + 4 * (DX_STAGE_WORDS * r + w)); }
static f32 dxh_rf(int r, u32 w) { const u32 v = dxh_rw(r, w); f32 x; memcpy(&x, &v, 4); return x; }
/* (which camera passes draw a move's or a return's run (port_src/xd/dmxfx.c asks for each pass). Before,
 *  a run was drawn only in the first pass of a retrace; when the game renders a second view inside the same retrace,
 *  the frame shown had no particles, no darkening and no flashes, so the effect flickered (doubles, Agate
 *  Village). Now, while the run's shots hold the camera, every pass whose eye is the held eye draws it, and
 *  no other; without held shots (the returns, a move's own XD camera) the rule before, except that a second render
 *  in a retrace draws too when the run's frame moved on (-2; the real clock's catch-up frames). COLO_GMAXMOVES_PASS=0:
 *  the rule before;
 *  COLO_GMAXMOVES_PASSLOG=1: each pass logged (a test's view, the first 6000)) */
s32 colo_gmm_pass(u32 run, u32 mode, const void* dispCam, u32 now, u32 last, const void* cpraw)
{
    const gptr cpp = (gptr)(uintptr_t)cpraw;
    const f32 cp[3] = { rdf32(cpp), rdf32(cpp + 4), rdf32(cpp + 8) };
    static int logleft = -1;
    if (logleft < 0) logleft = getenv("COLO_GMAXMOVES_PASSLOG") ? 6000 : 0;
    if (run >= DX_RUNS) {   /* (a giant's own effects: in the pass of the shots that hold the camera, else as a run without shots) */
        for (u32 r = 0; r < DX_RUNS; r++)
            if (dxr[r].on && (dxr[r].mode == 2 || dxr[r].mode == 3) && dxh_rw((int)r, DX_W_CAM_ON) == 1)
                return colo_gmm_pass(r, (u32)dxr[r].mode, dispCam, now, last, cpraw);
        return -2;
    }
    if (mode != 2 && mode != 3) return -1;
    s32 g = -1;
    const int held = dxh_rw((int)run, DX_W_CAM_ON) == 1;
    f32 dd = -1.0f;
    if (held) {
        f32 e[3];
        for (int k = 0; k < 3; k++) e[k] = dxh_rf((int)run, DX_W_CAM_EYE + k) - cp[k];
        dd = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
#if !COLO_XD
        /* In Colosseum the battle matrix is installed before the particle
         * clock advances. A fast dolly can be over two units ahead of
         * the displayed view. Match either exact shot sample from this
         * run, with the same tolerance. Never widen it for other views. */
        if (mode == 3 && dxr[run].previous_held) {
            for (int k = 0; k < 3; k++) e[k] = dxr[run].previous_eye[k] - cp[k];
            dd = fminf(dd, sqrtf(e[0]*e[0] + e[1]*e[1] + e[2]*e[2]));
        }
#endif
    }
    if (dmh.on && !dmh_off("COLO_GMAXMOVES_PASS")) g = !held ? -2 : dd < dxh_env("COLO_GMAXMOVES_PASS_EYE", 2.0f) ? 1 : 0;
    if (logleft > 0) {
        extern void GXGetProjectionv(float*);
        extern void GXGetViewportv(float*);
        extern void GXGetScissor(u32*, u32*, u32*, u32*);
        extern unsigned int GXPC_FrameCount(void);
        extern void* GXPC_FifoRecordPtr(void);
        extern gptr colo_GXGetCPUFifo(void);
        extern gptr colo_GXGetGPFifo(void);
        void* recp = GXPC_FifoRecordPtr();
        float pj[7] = { 0 }, vp[6] = { 0 };
        u32 sl = 0, st = 0, sw = 0, sh = 0;
        GXGetProjectionv(pj); GXGetViewportv(vp); GXGetScissor(&sl, &st, &sw, &sh);
        logleft--;
        G8D_LOG("gen8: dynamax fx: pass copy %u run %u mode %u camera %08x retrace %u (last drawn %u) held %d eye off %.2f pass eye (%.1f %.1f %.1f) -> %d; frame %d live %d drawn %08x; proj %.0f %.3f %.3f %.3f %.3f; view %.0f %.0f %.0f %.0f %.2f %.2f; scissor %u %u %u %u; record %08x cpu fifo %08x gp fifo %08x\n",
                GXPC_FrameCount(), run, mode, (u32)(uintptr_t)dispCam, now, last, held, (double)dd, (double)cp[0], (double)cp[1], (double)cp[2], (int)g, dxh_rw((int)run, DX_W_FRAME), dxh_rw((int)run, DX_W_LIVE), (u32)dxh_rw((int)run, DX_W_DBG_DRAWN),
                (double)pj[0], (double)pj[1], (double)pj[2], (double)pj[3], (double)pj[4], (double)vp[0], (double)vp[1], (double)vp[2], (double)vp[3], (double)vp[4], (double)vp[5], sl, st, sw, sh,
                recp ? GA(recp) : 0u, colo_GXGetCPUFifo(), colo_GXGetGPFifo());
    }
    return g;
}
static void dxh_v(int r, u32 w, const f32* v) { for (int k = 0; k < 3; k++) dxh_f(r, w + k, v[k]); }

static int dxh_pos(gptr seq, f32* p)
{
    if (!seq || !dxh.scratch) return 0;
    Sequence_GetPosition(seq, dxh.scratch);
    for (int k = 0; k < 3; k++) p[k] = rdf32(dxh.scratch + 4 * k);
    return 1;
}
static void dxh_set_pos(gptr seq, const f32* p)
{
    if (!seq || !dxh.scratch) return;
    for (int k = 0; k < 3; k++) wrf32(dxh.scratch + 4 * k, p[k]);
    Sequence_SetPosition(seq, dxh.scratch);
}

/* ---- the trainer: its row of the battle grid (gBattleGrid: 4 rows of {trainer, Pokemon, Pokemon, -}) ---- */
static gptr dxh_trainer_seq(gptr out)
{
    const gptr own = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (!own) return 0;
    for (int row = 0; row < 4; row++) {
        const gptr at = 0x80478170u + 16 * row;
        if (rd32(at + 4) == own || rd32(at + 8) == own) return rd32(at);
    }
    return 0;
}
extern void Sequence_SetVisibility(gptr seq, u32 visible);
static gptr dxh_model_of_seq(gptr seq) { return seq && rd32(seq + 8) == 1 ? rd32(seq + 0x94) : 0; }
#include "face_turn.inc"
/* A Max Move. Every giant of Sword's stands on the middle line of the field, sixteen metres before the other side, so its scripts have no turn for it, or one of
 * less than five degrees at their first tick, and their shots, beams and blows go along the line between the two. Ours stand in their lanes: a foe of the other one was
 * struck out of the corner of the giant's mouth. COLO_DYNAMAX_FACE=0: straight on, as before. */
static FaceTurn dxh_facing[DX_RUNS];
static void max_pose_anew(int r);       /* (host/max_pose.inc) */
static void dxh_face(int r, gptr user, gptr tgt)
{
    if (dmh_off("COLO_DYNAMAX_FACE") || !face_turn(&dxh_facing[r], user, tgt, 0)) return;
    max_pose_anew(r);
    for (int i = 0; i < 2; i++) if (dxh_facing[r].out[i])
        G8D_LOG("gen8: dynamax fx: run %d: %s turns %.1f degrees to the other\n", r, i ? "its target" : "the giant", (double)((dxh_facing[r].set[i] - dxh_facing[r].was[i][1]) * 57.29578f));
}
static void dxh_face_back(int r) { if (face_back(&dxh_facing[r])) max_pose_anew(r); }

static void g8d_trainer_front(gptr seq, f32* p);   /* (host/gen8_dynamax.inc) */
/* each Dynamaxed Pokemon's trainer, moved in front of its giant (G8DMon.trainer_*: kept here by slot) */
static struct { gptr seq; f32 was[3], at[3], d; u8 moved, hidden; } dxt[SLOTS];
static void dxh_trainer_move(int slot, gptr out, const f32* giant, const f32* ez, f32 reach)
{
    const gptr seq = dxh_trainer_seq(out);
    if (!seq || slot < 0 || slot >= SLOTS) return;
    if (!dxt[slot].moved) {
        if (!dxh_pos(seq, dxt[slot].was)) return;
        dxt[slot].seq = seq;
    }
    /* in front of the giant toward the field's middle, its body's reach x the gap; not past most of the way there */
    const f32 gap = dxh_env("COLO_DYNAMAX_FX_TRAINER_GAP", 1.15f);
    const f32 half = giant[0] < 0.0f ? -giant[0] : giant[0];
    f32 d = reach * gap;
    if (d > half * 0.92f) d = half * 0.92f;
    if (d < 4.0f) d = 4.0f;
    dxt[slot].d = d;
    for (int k = 0; k < 3; k++) dxt[slot].at[k] = giant[k] + ez[k] * d;
    dxt[slot].at[1] = dxt[slot].was[1];
    if (!dxt[slot].moved)
        G8D_LOG("gen8: dynamax fx: trainer %08x moved from (%.1f %.1f %.1f) to (%.1f %.1f %.1f): the giant at (%.1f %.1f %.1f), its reach %.1f\n",
                seq, (double)dxt[slot].was[0], (double)dxt[slot].was[1], (double)dxt[slot].was[2], (double)dxt[slot].at[0],
                (double)dxt[slot].at[1], (double)dxt[slot].at[2], (double)giant[0], (double)giant[1], (double)giant[2], (double)reach);
    dxt[slot].moved = 1;
    dxh_set_pos(seq, dxt[slot].at);
}
/* the entrance's shots over: the trainer back to its place behind the giant, where it would stand inside it: out of
 * sight while the giant stands (COLO_DYNAMAX_FX_TRAINER_HIDE, 1), seen again when it returns */
static void dxh_trainer_stand_aside(int slot)
{
    if (slot < 0 || slot >= SLOTS || !dxt[slot].moved) return;
    dxt[slot].moved = 0;
    int still = 0;
    for (int r = 0; r < 4; r++) if (rd32(0x80478170u + 16 * r) == dxt[slot].seq) still = 1;
    if (!still) return;
    dxh_set_pos(dxt[slot].seq, dxt[slot].was);
    if (dxh_env("COLO_DYNAMAX_FX_TRAINER_HIDE", 1.0f) > 0.5f) { Sequence_SetVisibility(dxt[slot].seq, 0); dxt[slot].hidden = 1; }
    G8D_LOG("gen8: dynamax fx: trainer %08x back to its place%s while its giant stands\n", dxt[slot].seq, dxt[slot].hidden ? ", out of sight" : "");
}
/* ---- the giant stands back: Sword's giants stand behind their trainers (its own stage: a normal-size Pokemon 400
 * in front of its trainer, a giant 1,200 behind); XD's Pokemon stand in front of theirs. While a Pokemon is a giant its
 * place moves away from the field's middle by COLO_DYNAMAX_BACK (default 0: off) times the giant height (COLO_DYNAMAX_HEIGHT),
 * so its trainer stands clear in front of it and Sword's shots of the two Pokemon keep their gap; back when it is its
 * own size again ---- */
static struct { gptr seq; f32 was[3], at[3]; u8 held; } dxb[SLOTS];
static void dxh_back_hold(void)
{
    if (!dxh.scratch) return;
    const f32 frac = dxh_env("COLO_DYNAMAX_BACK", 0.0f);   /* (off: the native entrance places the giant where XD stands it) */
    for (int i = 0; i < SLOTS; i++) {
        G8DMon* m = &g8.b[i];
        const int want = frac > 0.0f && m->out && (m->on || m->ret_on || m->shrinking);
        const gptr seq = m->out ? fightOutPokemon_GetSequencePtr(m->out) : 0;
        if (dxb[i].held && (!want || seq != dxb[i].seq)) {
            f32 p[3];
            if (seq == dxb[i].seq && dxh_pos(seq, p) && p[0] == dxb[i].at[0] && p[2] == dxb[i].at[2]) dxh_set_pos(seq, dxb[i].was);
            dxb[i].held = 0;
            G8D_LOG("gen8: dynamax: slot %d back to its own place\n", i);
        }
        if (!want || !seq) continue;
        f32 p[3];
        if (!dxh_pos(seq, p)) continue;
        if (!dxb[i].held) {
            const f32 n = (f32)sqrt((double)(p[0] * p[0] + p[2] * p[2]));
            if (n < 1.0f) continue;
            const f32 d = frac * g8d_target_height();
            for (int k = 0; k < 3; k++) dxb[i].was[k] = p[k];
            dxb[i].at[0] = p[0] + p[0] / n * d; dxb[i].at[1] = p[1]; dxb[i].at[2] = p[2] + p[2] / n * d;
            dxb[i].seq = seq; dxb[i].held = 1;
            G8D_LOG("gen8: dynamax: slot %d stands back as a giant: (%.1f %.1f %.1f) -> (%.1f %.1f %.1f)\n", i,
                    (double)p[0], (double)p[1], (double)p[2], (double)dxb[i].at[0], (double)dxb[i].at[1], (double)dxb[i].at[2]);
            dxh_set_pos(seq, dxb[i].at);
        } else if (p[0] == dxb[i].was[0] && p[2] == dxb[i].was[2]) dxh_set_pos(seq, dxb[i].at);   /* (the battle put it back) */
    }
}
static void dxh_trainer_back(int slot)
{
    if (slot >= 0 && slot < SLOTS && dxt[slot].hidden) {
        dxt[slot].hidden = 0;
        for (int r = 0; r < 4; r++) if (rd32(0x80478170u + 16 * r) == dxt[slot].seq) { Sequence_SetVisibility(dxt[slot].seq, 1); break; }
        G8D_LOG("gen8: dynamax fx: trainer %08x seen again\n", dxt[slot].seq);
    }
    if (slot < 0 || slot >= SLOTS || !dxt[slot].moved) return;
    dxt[slot].moved = 0;
    for (int r = 0; r < 4; r++) if (rd32(0x80478170u + 16 * r) == dxt[slot].seq) { dxh_set_pos(dxt[slot].seq, dxt[slot].was); break; }
    G8D_LOG("gen8: dynamax fx: trainer %08x back to its place\n", dxt[slot].seq);
}
/* (each step while it stands moved: the battle may put it back) */
static void dxh_trainer_hold(void)
{
    for (int s = 0; s < SLOTS; s++) {
        if (!dxt[s].moved) continue;
        int still = 0;
        for (int r = 0; r < 4; r++) if (rd32(0x80478170u + 16 * r) == dxt[s].seq) still = 1;
        if (!still) { dxt[s].moved = 0; continue; }
        f32 p[3];
        if (dxh_pos(dxt[s].seq, p) && (p[0] != dxt[s].at[0] || p[2] != dxt[s].at[2])) dxh_set_pos(dxt[s].seq, dxt[s].at);
    }
}
/* the trainer's motions in the entrance: XD's trainers have no Dynamax Band throw; their own motion sections, timed to
 * Sword's (ba_g_ballthrow01 start 0, its throw's end 81-450, ba_g_land01 450): COLO_DYNAMAX_FX_TRAINER_SECTION
 * "recall,throw" (sections of the trainer's model) */
static int dxh_section(int which)
{
    static int sec[2] = { -1, -1 };
    if (sec[0] < 0) {
        const char* e = getenv("COLO_DYNAMAX_FX_TRAINER_SECTION");
        /* (default 2,5: probed on Michael's model, in full-size pictures: section 2 (motions 58, 59, 59) puts the
         * arm out, raises the fist high and brings it down, the nearest XD has to Sword's recall and Band pose; section 5
         * (58, 59) the same arm out and up, used as the throw; "0,0" plays none) */
        sec[0] = 2; sec[1] = 5;
        if (e && *e) sscanf(e, "%d,%d", &sec[0], &sec[1]);
    }
    return sec[which & 1];
}
/* XD holds a trainer in its last pose after sections 5 and 10 (ModelSequence::DoAnimation sets flag 8, and while it is
 * set DoDefaultAnimation and ModelMotionStart do nothing: no idle, no order motion, for the rest of the battle). So
 * the trainer's flags are kept before the first section played and put back when the run ends, then XD's own idle
 * (section 0: DoDefaultAnimation) starts again. */
static void dxh_trainer_section(DxhRun* x, gptr tseq, int section)
{
    if (!x->tseq) { x->tseq = tseq; x->tflags = rd8(tseq + 0x54); }
    Sequence_DoAnimation(tseq, section);
}
static void dxh_trainer_motion_back(DxhRun* x)
{
    const gptr seq = x->tseq;
    x->tseq = 0;
    if (!seq) return;
    int still = 0;
    for (int r = 0; r < 4; r++) if (rd32(0x80478170u + 16 * r) == seq) still = 1;
    if (!still || rd32(seq + 8) != 1) return;
    const u8 now = rd8(seq + 0x54);
    if ((now & 8) && !(x->tflags & 8)) wr8(seq + 0x54, now & ~8);
    Sequence_DoAnimation(seq, 0);
    G8D_LOG("gen8: dynamax fx: trainer %08x back to its own motion (flags %02x -> %02x, section %u)\n", seq, now, rd8(seq + 0x54), rd8(seq + 0x52));
}
static void dxh_trainer_sections_log(gptr seq)
{
    const gptr secs = seq ? rd32(seq + 0x9C) : 0;
    if (!secs) return;
    for (int s = 0; s < 17; s++) {
        const gptr at = secs + 0xD0 * s;
        const u32 n = rd32(at + 4);
        char line[160];
        int len = snprintf(line, sizeof line, "gen8: dynamax fx: trainer %08x section %d: %u motions:", seq, s, n);
        for (u32 k = 0; k < n && k < 8 && len < 140; k++) len += snprintf(line + len, sizeof line - len, " %u/%u", rd32(at + 0x8C + 8 * k), rd32(at + 0x90 + 8 * k));
        G8D_LOG("%s\n", line);
    }
}

/* ---- the others out of sight while the entrance plays (Sword's field has only the trainer and its Pokemon) ---- */
static gptr dxh_hidden[12];
static int dc_near_keeps(void);      /* (host/gen8_dmxcam.inc: a move's last picture stays, and its trainers (1) or everybody else (2) stay out of it) */
static void dc_near_back(void);
static void dxh_others(gptr keep_a, gptr keep_b, int shown)
{
    if (shown) {
        const int kept = dc_near_keeps();
        for (int k = 0; k < 12; k++) if (dxh_hidden[k] && (kept < 1 || (kept < 2 && k % 3))) { Sequence_SetVisibility(dxh_hidden[k], 1); dxh_hidden[k] = 0; }
        return;
    }
    dc_near_back();
    dc_aside_back();
    for (int k = 0; k < 12; k++) {
        const gptr seq = rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3));
        if (!seq || seq == keep_a || seq == keep_b) continue;
        if (dxh_hidden[k] == seq) { if (rd8(seq + 6)) Sequence_SetVisibility(seq, 0); continue; }
        if (dxh_hidden[k] || !rd8(seq + 6)) continue;
        Sequence_SetVisibility(seq, 0);
        dxh_hidden[k] = seq;
    }
}

/* ---- start, step, end ---- */
static int dxh_slot(G8DMon* m) { return m ? (int)(m - g8.b) : -1; }
static f32 dxh_factor(DxhRun* x, s32 f)
{
    G8DMon* m = x->m;
    if (!m) return 1.0f;
    if (x->mode == 1) return m->cut_on ? g8d_cut_curve(m, (f32)f) : (m->k > 1.0f ? m->k : 1.0f);
    if (x->mode == 2) return x->down ? g8d_down_curve(m, (f32)f) : g8d_ret_curve(m, (f32)f);
    return m->k > 1.0f ? m->k : 1.0f;
}
static int xdmax_bind(gptr model, int f, f32 height);
static s32 dxh_cam_end(void);
static void dxh_recall_for_throw(gptr seq, s32 f)
{
    if (!seq || !rd8(seq + 6)) return;
    Sequence_SetVisibility(seq, 0);
    if (getenv("XD_THROW_LOG"))
        colo_log("[XD Max] Hid field sequence %08x for trainer shot at tick %d, visible %u\n", seq, f, rd8(seq + 6));
}
/* Keep c197's approach, the second colour and the scripted release.
 * On these two moves the first black dimmer lasts beyond impact.
 * At 51% even the brightest splash was cut to 125/255 after compositing. */
static gptr gmm_track_copy(int r)
{
    return dmh.low + ((dmh.low_size + 31) & ~31u) + (u32)r * DMH_TRACK_BYTES;
}
static void gmm_exposure(int r, const char* key)
{
    const int rapid = !strcmp(key,"gmax-rapidflow");
    if (!rapid && strcmp(key,"gmax-drumsolo")) return;
    const gptr ke = dmh_key(key);
    const u32 count = rapid ? 31 : 16, index = rapid ? 4 : 2;
    const f32 opacity = rapid ? .21f : .24f;
    if (!ke || rd32(ke + 0x28) != count || dmh.low_size < count * 0x20) return;
    const u32 off = rd32(ke + 0x2C);
    if (off > dmh.low_size - count * 0x20) return;
    const gptr src = dmh.low + off, fade = src + index * 0x20;
    if (rd16(fade) != (rapid ? 60 : 0) || rd16(fade + 2) != (rapid ? 105 : 59) ||
        rd16(fade + 4) != 197 || rd32(fade + 12) || rd32(fade + 16) ||
        rd32(fade + 20) || rdf32(fade + 24) <= opacity) return;
    const gptr copy = gmm_track_copy(r);
    memcpy(G(copy), G(ke), 0x40);
    memcpy(G(copy + 0x40), G(src), count * 0x20);
    wr32(copy + 0x2C, copy + 0x40 - dmh.low);
    wrf32(copy + 0x40 + index * 0x20 + 24, opacity);
    dmh_w(r, DMH_KEY, copy);
    G8D_LOG("gen8: max shot %s impact exposure, dimmer %.2f\n",key,opacity);
}
/* Golem rolls and Machamp punches through the stone at the usual 0.52H.
 * Use the run's own copy, preserving the defender's c125 and the drop. */
static void gmm_launch_rock(int r, int machamp, f32 unit)
{
    const gptr ke = dmh_key("max-rock");
    if (!ke || rd32(ke + 0x20) != 1 || dmh.low_size < DMH_ROCK_BYTES) return;
    const u32 obj = rd32(ke + 0x24);
    if (obj > dmh.low_size - 0x18) return;
    const gptr ob = dmh.low + obj;
    const u32 events = rd32(ob + 0x0C);
    if (rd16(ob) != 10 || rd16(ob + 10) != 26 || events > dmh.low_size - 26 * 0x20) return;
    const gptr ev = dmh.low + events;
    if (rd32(ev) || rd16(ev + 4) != 125 || rd16(ev + 10) ||
        rdf32(ev + 12) != 0 || rdf32(ev + 16) != 0 || rdf32(ev + 20) != 780) return;
    const gptr copy = gmm_track_copy(r);
    memcpy(G(copy), G(ke), 0x40);
    memcpy(G(copy + 0x40), G(ob), 0x18);
    memcpy(G(copy + 0x58), G(ev), 26 * 0x20);
    wr32(copy + 0x24, copy + 0x40 - dmh.low);
    wr32(copy + 0x40 + 0x0C, copy + 0x58 - dmh.low);
    wrf32(copy + 0x58 + 20, (machamp ? 1575.0f : 1725.0f) * unit);
    /* The renderer consumes the preceding object frame at the cut. */
    const gptr hide = copy + 0x58 + 11 * 0x20;
    if (rd32(hide) == 0x00a900a9u && rd16(hide + 4) == 134 && !rd8(hide + 10))
        wr32(hide, 0x00a800a8u);
    dmh_w(r, DMH_KEY, copy);
    G8D_LOG("gen8: max shot %s Rockfall launch at %.2fH\n", machamp ? "Machamp" : "Golem", machamp ? 1.05 : 1.15);
}
/* Only the private MPTC copy in a mode-3 run is adjusted. Names identify
 * the authored material inside a set, independently of pack ordering.
 * The alpha multiplier precedes the erosion threshold on mesh shells. */
static void gmm_materials(const char* key, gptr blob, u32 len, int directed)
{
    const int sleep = !strcmp(key, "gmax-snooze");
    const int dark = !strcmp(key, "gmax-oneblow") || !strcmp(key, "max-dark");
    const int poison = !strcmp(key, "max-poison");
    const int trash = !strcmp(key, "gmax-malodor");
    const int foam = !strcmp(key, "gmax-foamburst");
    const int water = !strcmp(key, "gmax-rapidflow");
    const int snipe = directed && !strcmp(key, "gmax-hydrosnipe");
    if (!(sleep || dark || poison || trash || foam || water || snipe) || len < 64 || rd32(blob+40) != 0xbe0) return;
    const u32 nset = rd32(blob+8), sets = rd32(blob+12);
    const u32 nrec = rd32(blob+16), records = rd32(blob+20);
    if (sets > len || nset > (len-sets)/64 || records > len || nrec > (len-records)/0xbe0) return;
    for (u32 i=0; i<nset; ++i) {
        const gptr set = blob + sets + 64*i;
        const char* name = (const char*)G(set);
        const u32 first = rd16(set+48), n = rd16(set+50);
        if (first > nrec || n > nrec-first) continue;
        for (u32 j=first; j<first+n; ++j) {
            const gptr rec = blob + records + j*0xbe0;
            const char* mat = (const char*)G(rec);
            f32 alpha = 1, size = 1, gain = 1;
            if (snipe && !strncmp(name,"eg765_0818_df_water_",20) && !strncmp(mat,"laser",5)) {
                /* Flat laser cards run across the new pressure jet. Keep
                 * their droplets, replace only the two linear cores. */
                alpha=0;
            } else if (snipe && !strncmp(name,"eg765_0818_df_boom_under",48) && !strncmp(mat,"bg",32)) {
                /* A solid blue foreground plate hides the floor splash. */
                alpha=.12f; size=.70f;
            } else if (poison && !strncmp(name,"eg764_at_bubble",48)) {
                if (!strncmp(mat,"smoke",32)) { alpha=.46f; size=.62f; }
                if (!strncmp(mat,"bubble01",32)) { alpha=.71f; size=.77f; }
            } else if (trash && (!strncmp(name,"eg764_0569_at_bubble",48)
                                  || !strncmp(name,"eg764_0569_at_ground",48))) {
                /* With some particle seeds the last puff wraps the lens. */
                if (!strncmp(mat,"smoke",5)) { size=.64f; alpha=.48f; }
                else if (!strncmp(mat,"dust",4)) { size=.82f; alpha=.74f; }
            } else if (trash && !strncmp(mat,"chips",32)) {
                /* Colour key 0 is already saturated. A 2.08x HDR boost
                 * plus a full-size foreground card turned it neon green. */
                alpha=.60f; size=.51f; gain=.52f;
                wr8(rec+0x9f,1); wrf32(rec+0x2dc,610.f); wrf32(rec+0x2e0,2320.f);
                wr8(rec+0x36,0);
            } else if (!strcmp(key,"gmax-oneblow") && !strncmp(name,"eg772_0892_kobushi_trail",48) &&
                       (!strncmp(mat,"akuaura0",8) || !strncmp(mat,"murasaki_aura",32))) {
                /* The fist's 4x4 smoke atlas fades to zero at every cell
                 * boundary. UV scale Y=2 crops away both transparent edges,
                 * exposing a rotating red card during the windup. */
                const gptr uv = rec + 0x618;
                if (rdf32(uv + 16*4) == 4.f && rdf32(uv + 17*4) == 4.f && rdf32(uv + 7*4) == 2.f)
                    wrf32(uv + 7*4, 1.f);
            } else if ((sleep || dark) && !strncmp(name,"eg772",5)) {
                /* Keep the edge of the cell opaque. The overlapping
                 * front faces should transmit the illuminated actor.
                 * Nothing here matches eg772_0861_blk_end. */
                if (!strncmp(mat,"LightParam01",32) || !strncmp(mat,"core",32) ||
                    !strncmp(mat,"dorm_diso",9) || !strncmp(mat,"core_many",32)) {
                    wr8(rec+0x9e,1);
                    wrf32(rec+0x2cc, sleep ? 1.17f : 1.92f);
                    wrf32(rec+0x2d0, sleep ? .44f : .30f);
                    if (!strncmp(mat,"core_many",32)) alpha=.78f;
                    else if (sleep) alpha=.87f;
                } else if (!strncmp(mat,"glow_charge_under",17)) alpha=.38f;
                else if (!strncmp(mat,"fresnel_dorm",32)) alpha=.74f;
                else if (!strncmp(mat,"ring_smoke",10) || !strncmp(mat,"dorm_out",32)) alpha=.79f;
            } else if (foam && !strncmp(name,"eg765_0099_02_bubble01",48)) {
                /* Preserve the expanding ring and leave gaps through both
                 * the clustered foam and the separate bubble sprites. */
                if (!strncmp(mat,"motobubble",32)) { alpha=.54f; size=.86f; }
                else if (!strncmp(mat,"bubble",32)) alpha=.54f;
                else if (!strncmp(mat,"wave_awa_base_nuki",32)) { alpha=.14f; size=.57f; gain=.83f; }
                else if (!strncmp(mat,"awa",32)) { alpha=.21f; gain=.53f; }
            } else if (foam && !strncmp(name,"eg765_c6_boom",48)) {
                /* The central plume stacks ~35 cards for 82 ticks. Enable
                 * their packed erosion curves and limit the combined veil.
                 * The short impact flash and the earlier jet are separate. */
                if (!strncmp(mat,"smok",32) || !strncmp(mat,"smok_Copy1",32)) {
                    if (rd8(rec+0x4f)==3) wr8(rec+0x4b,2);
                    alpha=.024f; size=.78f; gain=.65f;
                } else if (!strncmp(mat,"muzzle_shuwawa",32)) {
                    /* Secondary alpha is 20 before the emitter fade. */
                    alpha=.006f; size=.82f; gain=.46f;
                } else if (!strncmp(mat,"splash_add",32)) { alpha=.19f; gain=.56f; }
                else if (!strncmp(mat,"flash_bill",32)) alpha=.16f;
            } else if (water && !strncmp(name,"eg765_0892_renda_hit",48)) {
                if (!strncmp(mat,"slash",5) || !strncmp(mat,"splash",32)) gain=1.38f;
            }
            if (alpha != 1) wrf32(rec+0x1bc, rdf32(rec+0x1bc)*alpha);
            if (gain != 1) wrf32(rec+0x2c0, rdf32(rec+0x2c0)*gain);
            if (size != 1) for (int k=0; k<3; ++k) {
                const gptr v = rec + 0x248 + 4*k;
                wrf32(v, rdf32(v)*size);
            }
        }
    }
}

static const GmmShot* gmm_attack_plan(const char* key, int play_shots)
{
    return dmh.on && play_shots && !dmh_off("COLO_GMAXMOVES_DIRECTOR")
        && !dmh_off("COLO_GMAXMOVES_CAMRULE") && !dmh_off("COLO_GMAXMOVES_VISIBLE")
        ? gmm_plan(key) : NULL;
}
/* ---- how large a centimetre of a Max Move's script is here ----
 * The scripts count in plain centimetres: a set has the same numbers at a giant and at a Pokemon of normal size, and only
 * the shot's distance differs. So a centimetre is our giant's height / Sword's of the same giant (their middle: 23 m, over
 * all 874 of archive/gpokemon), which leaves every effect as large against the body as Sword has it.
 * COLO_DYNAMAX_FX_GIANT_CM (4,500, from the landing shot) stays the entrance's, and the older files' at the user, whose
 * sizes there were set by hand for it. */
static f32 dxh_giant_cm(gptr out)
{
#ifdef G8D_LEAST        /* (host/gen8_dynamax.inc knows each giant's body) */
    const gptr model = out ? g8d_model_of(out) : 0;
    const f32 u = model ? colo_dynamax_cm(model) : 0.0f;
    if (u > 0.0f) return u;
#else
    (void)out;
#endif
    return g8d_target_height() / dxh_env("COLO_DYNAMAX_FX_MOVE_CM", 2300.0f);
}
/* Some scripts show the giant that is struck smaller while the camera is on it (command 8, for target size 62), so that what
 * comes down on it is the larger: that is part of how large they have their effects against the body. Ours stays as large as
 * it is, and a centimetre there grows instead. Read from the scripts; the ticks are where they begin (all until the end). */
static f32 dxh_script_body(const char* key)
{
    static const struct { const char* key; f32 scale; } body[] = {
        { "max-fire", 0.7f }, { "gmax-wildfire", 0.7f }, { "gmax-centiferno", 0.7f },          /* eg757, _0006, _0851: 90 */
        { "max-ghost", 0.67f }, { "gmax-terror", 0.67f },                                      /* eg762, _0094: 70 */
        { "max-ice", 0.4f }, { "gmax-resonance", 0.4f },                                       /* eg763, _0131: 100 */
        { "max-fairy", 0.85f }, { "gmax-smite", 0.85f }, { "gmax-finale", 0.85f },             /* eg767, _0858, _0869: 0 */
        { "max-psychic", 0.65f }, { "gmax-gravitas", 0.65f },                                  /* eg769, _0826: 112 */
        { "max-grass", 0.55f }, { "gmax-tartness", 0.55f }, { "gmax-sweetness", 0.55f } };     /* eg773, _0841, _0842: 89 */
    for (u32 i = 0; i < sizeof body / sizeof body[0]; i++) {
        const size_t n = strlen(body[i].key);
        if (!strncmp(key, body[i].key, n) && (!key[n] || key[n] == '-')) return body[i].scale;      /* (its ending, "-shock", too) */
    }
    return 1.0f;
}
static f32 dxh_user_cm(const DxhRun* x)
{
    if (x->exact && x->sizes && (x->mode == 2 || x->mode == 3)) return x->guard > 0.0f && x->guard < x->cm[0] ? x->guard : x->cm[0];
    return x->h_full / dxh_env("COLO_DYNAMAX_FX_GIANT_CM", 4500.0f);
}
/* Max Guard (eg743). Its shield hangs 1,000 cm before the user and is 1,400, then 2,000 cm high, whichever giant it is; Sword films it from
 * 2,000 cm before the user, then from 3,700. Our shots go by the body, so before a small giant (Joltik, 850 cm) the shield hung beside
 * our eye and could not be seen. Here a centimetre is never more than what our picture at the user has for each of Sword's. */
static f32 dxh_guard_cm(int r, s32 f, const f32* eye, f32 fov)
{
    const f32 back = dmh_ease(15, gmm_bound((f32)(f - 1) / 91.0f, 0.0f, 1.0f));
    const f32 lens = 65.0f - 5.0f * back - 5.0f * dmh_ease(17, gmm_bound((f32)(f - 93) / 22.0f, 0.0f, 1.0f));
    f32 p[3];
    mxp_point((u32)r, 0, 30, p);
    return hypotf(eye[0] - p[0], eye[2] - p[2]) * tanf(0.0087266463f * fov) / (hypotf(1000.0f * back - 100.0f, 2000.0f + 1600.0f * back) * tanf(0.0087266463f * lens));
}
/* ... and our shot: as far away and as high as it was planned, but the shield and the body stand to each other, and to the middle of the
 * picture, as in Sword's. (Its shield hangs 12 m before the front of the body and its eye looks past both. In our nearer picture a deep
 * body's middle is far behind: from the script's own 14 degrees the shield hung at the edge beside a small giant.) */
static void dxh_guard_shot(int r, const DxhRun* x, s32 f, f32* eye, f32* at, f32 cm)
{
    const f32 back = dmh_ease(15, gmm_bound((f32)(f - 1) / 91.0f, 0.0f, 1.0f)), side[3] = { x->ez[2], 0.0f, -x->ez[0] };
    const f32 l = hypotf(eye[0] - at[0], eye[2] - at[2]), ex = 1000.0f * back - 100.0f, ez = 2000.0f + 1600.0f * back;
    f32 p[3];
    mxp_point((u32)r, 0, 30, p);
    const f32 front = (p[0] - at[0]) * x->ez[0] + (p[2] - at[2]) * x->ez[2], d = front + 1200.0f * cm;
    if (!(cm > 0.0f) || !(x->cm[0] > 0.0f) || !(front > 0.0f) || !(l > 1.05f * d)) return;
    const f32 shield = atan2f(ex, ez - 1200.0f), body = atan2f(ex, ez + front / x->cm[0]), look = atan2f(ex + 200.0f * back, ez - 80.0f * back);
    const f32 yaw = asinf(gmm_bound(l / d * sinf(shield - body), -0.9f, 0.9f)) - (shield - body), aim = yaw + look - body;
    for (int k = 0; k < 3; k += 2) eye[k] = at[k] + l * (cosf(yaw) * x->ez[k] + sinf(yaw) * side[k]);
    for (int k = 0; k < 3; k += 2) at[k] = eye[k] - l * (cosf(aim) * x->ez[k] + sinf(aim) * side[k]);
}
/* What our director's shots of the two show in a Max Move, and what Sword's own do. The director itself is asked
 * (host/gmm_director.inc, with a copy of its travel), so its rules for small, long and tall bodies and for the room all count. */
static f32 gmm_small_unit, dc_base[DX_RUNS][2];     /* (the camera's own, host/gen8_dmxcam.inc and gmm_director.inc: 0 without them) */
static f32 dxh_shot_eye[4];     /* (the eye and the lens of the shot that was asked for last) */
static f32 dxh_shot(const DxhRun* x, const GmmShot* plan, int w, int f, const f32* who, f32 gap, f32 floor, f32* top, f32* lens, f32* away)
{
    GmmTravel track = x->shot_track;
    const f32 h = x->shot_h[w];
    f32 eye[3], at[3], fov = 45.0f, d[3];
    track.stamp = 0;
    for (int k = 0; k < 3; k++) {
        at[k] = who[k] + (k == 1 ? 0.52f * h : 0.0f);
        eye[k] = at[k] + (w ? -1.65f : 1.65f) * h * x->ez[k];
    }
    memcpy(gmm_wide, x->wide, sizeof gmm_wide);
    gmm_side = x->side;
    gmm_small_unit = w ? x->th : 0.0f;
    const f32 hangs = dc_base[x - dxr][w], base[3] = { who[0], who[1] + hangs, who[2] };
    gmm_direct(plan, &track, f, base, x->ez, h, x->shot_reach[w], gmm_bound(gap / 112.0f, 0.8f, 1.25f), floor + 0.5f * hangs, gmm_room(), eye, at, &fov);
    for (int k = 0; k < 3; k++) { d[k] = eye[k] - at[k]; dxh_shot_eye[k] = eye[k]; }
    dxh_shot_eye[3] = fov;
    const f32 far = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), half = far * tanf(0.5f * 0.01745329252f * fov);
    if (lens) *lens = fov;
    if (away) {
        for (int k = 0; k < 3; k++) d[k] = eye[k] - who[k] - (k == 1 ? 0.5f * h : 0.0f);
        *away = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (int k = 0; k < 3; k++) d[k] = eye[k] - at[k];
    }
    if (!isfinite(half) || far < 1.0f) return 0.0f;
    if (top) *top = at[1] - who[1] + 0.94f * half * sqrtf(fmaxf(0.0f, 1.0f - d[1] * d[1] / (far * far)));
    return 2.0f * half;
}
static int dxh_camera_at(DxhRun* x, s32 f, f32* eye, f32* at, f32* fov, const f32* ot, const f32* og);
/* the height of the recorded picture at the target from one tick to another, and how far away its eye is: their means, in the
 * script's centimetres */
static f32 dxh_source_picture(DxhRun* x, int from, int to, const f32* feet, const f32* tf, f32 cm, f32* away)
{
    /* A camera of the world's (c47) counts from the field's middle, our recorded rows from the target; the script has the target
     * behind the middle by so much (c2 and c3 of the moves with such shots; what they do to a small target of Max Lightning puts it
     * behind the script's own eye on one of the two sides: not counted). */
    const char* key = (const char*)dxh.keys + DXH_KEY * x->key;
    const int giant = x->tgt && g8d_active(x->tgt), bolt = !strcmp(key, "max-electric") || !strcmp(key, "gmax-voltcrash") || !strcmp(key, "gmax-stunshock");
    const f32 behind = !strcmp(key, "gmax-vinelash") ? giant ? 1660.0f : 1000.0f : !giant ? 0.0f : bolt ? 1600.0f
                     : strcmp(key, "gmax-drumsolo") ? 0.0f : from < 230 ? 1660.0f : 2410.0f;
    const f32 tez[3] = { -x->ez[0], 0.0f, -x->ez[2] };
    f32 sum = 0.0f, dist = 0.0f;
    int n = 0;
    gmm_tcm = cm;
    for (int f = from; f <= to; f += 8) {
        f32 eye[3], at[3], fov = 50.0f, far = 0.0f;
        if (!dxh_camera_at(x, f, eye, at, &fov, feet, tf)) continue;
        if (dmh.on) dmh_camera((int)(x - dxr), f, tf, tez, x->th, eye, at, &fov);
        for (int k = 0; k < 3; k++) { const f32 d = eye[k] - tf[k] + behind * cm * tez[k] - (k == 1 ? 0.5f * x->th : 0.0f); far += d * d; }
        const f32 span = 2.0f * sqrtf(far) * tanf(0.5f * 0.01745329252f * gmm_bound(fov, 20.0f, 90.0f)) / cm;
        if (isfinite(span)) { sum += span; dist += sqrtf(far) / cm; n++; }
    }
    gmm_tcm = 0.0f;
    *away = n ? dist / (f32)n : 0.0f;
    return n ? sum / (f32)n : 0.0f;
}
static f32 dxh_target_cm(const DxhRun* x, f32 height, f32 gap);
/* Some moves need another side at a normal-size target, now that everything stands where the script has it: Max Quake's wave
 * (and Sandblast's) runs along the lane, up to 15 m high: Sword's eye waits behind the target, from the front it runs
 * through the lens; so from beside the lane. Vine Lash bursts 20 m behind the target: Sword looks from the front, and from the
 * side it stands beside the target and before the lens. Max Ooze (and Malodor) sets two pillars 12 and 16 m before the target, to its
 * left and right: from the front they frame it, as in Sword, from the side one of them hides it; Finale's column of cream stands to
 * its left. At a giant Sword's eye and ours are in front in all of them. Phantasm's and Terror's furniture: Sword looks
 * from behind the target and has the chair that comes down before it far beyond; from our side it came through the lens and covered the whole
 * picture, half a second long at a giant. So our eye stands beside its way: at a giant to the one side, at a small target to the
 * other. (COLO_DYNAMAX_FX_SIDE=0: as planned) */
static f32 dxh_side(const DxhRun* x, const GmmShot* plan)
{
    if (!x->tgt || dxh_env("COLO_DYNAMAX_FX_SIDE", 1.0f) == 0.0f) return 0.0f;
    if (!strcmp(plan->key, "max-ghost") || !strcmp(plan->key, "gmax-terror")) return g8d_active(x->tgt) ? -fabsf((f32)plan->attack) : fabsf((f32)plan->attack);
    if (g8d_active(x->tgt)) return 0.0f;
    if (!strcmp(plan->key, "max-poison") || !strcmp(plan->key, "gmax-malodor")) return 9.0f;
    if (!strcmp(plan->key, "gmax-finale")) return 29.0f;
    if (!strcmp(plan->key, "max-ground") || !strcmp(plan->key, "gmax-sandblast")) return plan->attack < 0 ? -98.0f : 98.0f;
    return !strcmp(plan->key, "gmax-vinelash") ? 14.0f : 0.0f;
}
/* What comes out of the floor or down on a target of normal size in these is large beside our shot of it, which stands before it or
 * beside the lane: for 1.6 seconds of Max Quake the picture was full of the boulders round the lens (a ring of 14 m, 24 m with what flies
 * out of it), and Max Rockfall's slab, 35 m long, came down over the lens with the target. Sword's own shot is made for that: Quake's
 * ring of boulders covers 230 degrees, and its eye is on the floor behind the target in the middle of the gap, 10 m away, and looks up; before
 * that the wave comes towards it over the target. At Rockfall it lies on the floor just beyond the slab's end. So this
 * shot shows the target from that tick on, in its own centimetres, which are also those of the effects there: as many of our
 * units as leave its whole way in the room, 0.1 at most. (A giant is as large as what is round it: our own shots stay.)
 * COLO_DYNAMAX_FX_OWNSHOT=0: ours. */
static const struct { const char* key; int from; } dxh_owns[] = {
    { "max-ground", 151 }, { "gmax-sandblast", 151 }, { "max-rock", 211 }, { "gmax-volcalith", 211 } };
static int dc_room(const f32* eye, f32 floor);      /* (host/gen8_dmxcam.inc) */
static f32 dxh_own_lens[DX_RUNS][72][7];            /* that shot's lens every third tick: its eye, the way it looks, the tangent of half its angle */
static s32 dxh_own_shot(DxhRun* x, const GmmShot* plan, const f32* feet, const f32* tf, f32 gap, f32 height, f32 floor)
{
    s32 from = 0;
    if (!x->tgt || g8d_active(x->tgt) || dmh_off("COLO_DYNAMAX_FX_OWNSHOT")) return 0;
    for (u32 i = 0; i < sizeof dxh_owns / sizeof dxh_owns[0]; i++) if (!strcmp(plan->key, dxh_owns[i].key)) from = dxh_owns[i].from;
    if (!from) return 0;
    const f32 most = x->most, full = dxh_target_cm(x, height, gap);
    int in = 0;
    for (f32 u = full; u > 0.35f * full && !in; u *= 0.96f) {
        f32 eye[3], at[3], fov;
        x->most = u; in = 1;
        for (s32 f = from; f < plan->release && in; f += 5) in = dxh_camera_at(x, f, eye, at, &fov, feet, tf) && dc_room(eye, floor);
    }
    G8D_LOG("gen8: max pictures: %s: %s from tick %d on, a centimetre %.4f of %.4f\n", plan->key, in ? "Sword's own shot" : "no room for Sword's own shot", from, (double)(in ? x->most : most), (double)full);
    if (!in) { x->most = most; return 0; }
    for (int i = 0; i < 72; i++) {
        f32 eye[3], at[3], fov, *l = dxh_own_lens[x - dxr][i];
        if (from + 3 * i > plan->release || !dxh_camera_at(x, from + 3 * i, eye, at, &fov, feet, tf)) { if (i) memcpy(l, l - 7, sizeof dxh_own_lens[0][0]); continue; }
        const f32 d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] }, far = fmaxf(0.001f, sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
        for (int k = 0; k < 3; k++) { l[k] = eye[k]; l[3 + k] = d[k] / far; }
        l[6] = tanf(0.5f * 0.01745329252f * gmm_bound(fov, 5.0f, 150.0f));
    }
    return from;
}
/* (game code's, port_src/xd/dmxfields.inc: what is thrown in that shot is not thrown at its lens) the lens at a tick; 0: this is not such a shot.
 * COLO_DYNAMAX_FX_STONES=0: as the chances fall. */
u32 colo_dynamax_own_shot(u32 run, s32 f, gptr lens)
{
    if (run >= DX_RUNS || dxr[run].mode != 3 || !dxr[run].own || f < dxr[run].own || dmh_off("COLO_DYNAMAX_FX_STONES")) return 0;
    const s32 i = (f - dxr[run].own) / 3;
    for (int k = 0; k < 7; k++) wrf32(lens + 4 * k, dxh_own_lens[run][i < 71 ? i : 71][k]);
    return 1;
}
/* Once, as a move begins. `sky`: how high over the feet of the user and of the target our picture reaches before the strike (what
 * the script hangs still in the sky hangs there: port_src/xd/dmxplaces.inc dxq_sky). `wide`: Sword films a struck giant from
 * up to 70 m, because what goes on around it is that large (Max Wyrmwind's whirl: 50 m to each side); our shot of it opens
 * towards that, before and after the strike, while the giant keeps two fifths of the picture and the lens under 66 degrees.
 * `most`: a centimetre at the target is no larger than fills our picture like Sword's, and leaves our eye, which is nearer with a
 * wider lens, as far outside of what whirls round the target (a long lens in Sword does not count: what its picture shows is no
 * wider than that picture). COLO_DYNAMAX_FX_PICTURE: 1.15 times both at a giant; at a small target no more than Sword's. */
static void dxh_pictures(DxhRun* x, const GmmShot* plan, const f32* feet, const f32* tf, f32 gap, f32 height, f32 theight)
{
    const f32 floor = fminf(feet[1], tf[1]);
    f32 lens, span[2], source[2], from = 0.0f, away = 0.0f;
    x->th = theight; x->hnow_cam = height;
    x->most = x->sky[0] = x->sky[1] = x->eye[3] = 0.0f; x->wide[0] = x->wide[1] = 1.0f;
    x->side = 0.0f; x->own = 0;
    if (!x->exact || !x->sizes || !plan) return;
    x->side = dxh_side(x, plan);
    dxh_shot(x, plan, 0, plan->cut / 2, feet, gap, floor, &x->sky[0], 0, 0);
    if (x->tgt && plan->burst) {
        const int at[2] = { (plan->cut + plan->hit) / 2, plan->hit + 32 };
        const f32 cm = dxh_target_cm(x, theight, gap), body = 2.4f * fmaxf(x->shot_h[1], 0.95f * x->shot_reach[1]);
        source[0] = dxh_source_picture(x, plan->cut + 2, plan->hit - 2, feet, tf, cm, &from);
        source[1] = dxh_source_picture(x, plan->hit, plan->release - 2, feet, tf, cm, &from);
        for (int i = 0; i < 2; i++) {
            span[i] = dxh_shot(x, plan, 1, at[i], tf, gap, floor, 0, &lens, 0);
            if (!g8d_active(x->tgt) || span[i] < 1.0f) continue;
            f32 w = fminf(0.9f * source[i] * cm, body) / span[i];
            for (x->wide[i] = w = gmm_bound(w, 1.0f, 2.0f); w > 1.0f; x->wide[i] = w = fmaxf(1.0f, w - 0.05f))
                if (dxh_shot(x, plan, 1, at[i], tf, gap, floor, 0, &lens, 0) > 0.0f && lens < 66.0f) break;
        }
        const f32 shown = dxh_shot(x, plan, 1, at[1], tf, gap, floor, 0, &lens, &away);
        memcpy(x->eye, dxh_shot_eye, sizeof x->eye);
        dxh_shot(x, plan, 1, at[0], tf, gap, floor, &x->sky[1], 0, 0);
        if (source[1] > 1.0f && from > 1.0f) x->most = fminf(shown / source[1], away / fminf(from, source[1])) * dxh_env("COLO_DYNAMAX_FX_PICTURE", g8d_active(x->tgt) ? 1.15f : 1.0f);
        G8D_LOG("gen8: max pictures: %s: Sword's %.0f cm, %.0f after the strike from %.0f away; ours %.1f, %.1f high, opened %.2f, %.2f to %.1f (lens %.0f) from %.1f; a centimetre %.4f of %.4f; the sky %.1f over the user, %.1f over the target\n",
                plan->key, (double)source[0], (double)source[1], (double)from, (double)span[0], (double)span[1], (double)x->wide[0], (double)x->wide[1], (double)shown, (double)lens, (double)away,
                (double)dxh_target_cm(x, theight, gap), (double)cm, (double)x->sky[0], (double)x->sky[1]);
        x->own = dxh_own_shot(x, plan, feet, tf, gap, theight, floor);
    }
    gmm_wide[0] = gmm_wide[1] = gmm_side = 0.0f;
}
/* at the target: a giant as the user. The others are true to size here, ten centimetres a unit (a little less where the two
 * stand close). The older files have their sizes by hand for the body's height / 120: a very tall Pokemon (Alolan
 * Exeggutor, 39 units) made that fill the picture, so it ends at a body of 20 units. */
static f32 dxh_target_cm(const DxhRun* x, f32 height, f32 gap)
{
    if (!x->sizes) return 0.0f;                 /* (0: the player's own rule, as it was) */
    if (x->tgt && g8d_active(x->tgt)) {
        const f32 u = x->cm[1] > 0.0f ? x->cm[1] : x->cm[0];
        return x->exact && x->most > 0.0f ? fminf(u, x->most) : u;
    }
    if (!x->tgt) return x->exact ? x->cm[0] : 0.0f;
    if (x->exact) {
        /* ... and no larger in the picture than in Sword's (dxh_pictures): ours comes nearer, the nearer the smaller the target is. */
        const f32 u = fminf(0.1f, gap > 1.0f ? gap / 1120.0f : 0.1f);
        return x->most > 0.0f ? fminf(u, x->most) : u;
    }
    return fminf(height / 120.0f, 20.0f / 120.0f);
}
/* a key starts on a Pokemon: mode 1 its entrance, 2 a return, 3 a move (its target: tgt) */
#include "max_pose.inc"
/* What still lights the whole field (a terrain's light takes 240 steps) ends for the run r. COLO_DYNAMAX_FIELD_CUT=0: it plays on */
extern u32 colo_dmxfx_stage_away(u32 run, s32 f);       /* (port_src/xd/backdrop.inc) */
static void dxh_field_ends(int r, const char* why)
{
    if (dmh_off("COLO_DYNAMAX_FIELD_CUT")) return;
    for (int i = 0; i < DX_RUNS; i++) if (i != r && dxr[i].on && dxr[i].mode == 5 && cmfx_field(i)) {
        G8D_LOG("gen8: dynamax fx: run %d, a light over the field, ends at frame %d for %s\n", i, (int)dxh_rw(i, DX_W_FRAME), why);
        dxh_w(i, DX_W_ON, 0); colo_dmxfx_step(0); dxh_free(i);
    }
}
static int dxh_start(G8DMon* m, const char* key, int mode, gptr tgt)
{
    if (!m || !dxh_open()) return -1;
    const gptr place = dxh_place_key(key);
    const int bk = place ? (int)rd32(place + 0x28) : -1;
    if (!place || bk < 0 || (u32)bk >= dxh.nkeys) { G8D_LOG("gen8: dynamax fx: no key %s\n", key); return -1; }
    if (mode != 5) { g8p_next_view(); face_let(); }
    int r = -1;
    for (int i = 0; mode != 5 && i < DX_RUNS; i++) if (dxr[i].on && dxr[i].m == m && dxr[i].mode == mode) r = i;   /* (its own again) */
    for (int i = 0; r < 0 && i < DX_RUNS; i++) if (!dxr[i].on) r = i;
    if (r < 0) {   /* (both busy: the older gives way, a common effect before a move or an entrance) */
        r = (dxr[0].mode == 5) != (dxr[1].mode == 5) ? dxr[1].mode == 5 : dxr[0].started_at <= dxr[1].started_at ? 0 : 1;
    }
    if (dxr[r].on) {
        if ((dxr[r].mode == 3 || dxr[r].mode == 4) && dxr[r].cam) {
            dxh_w(r, DX_W_CAM_ON, 2);
            colo_dmxfx_camera();
            dxh_others(0, 0, 1);
        }
        dxh_w(r, DX_W_ON, 0); colo_dmxfx_step(0); dxh_free(r);
    }
    /* An entrance, a return and a Max Move begin with a picture of their own. What still lights the whole field then belongs to the picture before it: the
     * light of a terrain takes 240 steps, in Sword it is over before anything follows it, here the return comes after 66, and its last puffs stood at the
     * trees behind the shrinking giant for two seconds. It ends with that cut. */
    if (mode < 4) dxh_field_ends(r, key);
    DxhRun* x = &dxr[r];
    memset(x, 0, sizeof *x);
    if (!dxh_load(r, bk, getenv("COLO_DYNAMAX_FX_HALF") && *getenv("COLO_DYNAMAX_FX_HALF") == '1')) return -1;
    x->exact = colo_fx_layer_on() && (rd32(dxh.blob[r] + 0x2C) & 0x100u) ? 1 : 0;
    x->sizes = !dmh_off("COLO_DYNAMAX_FX_SIZES");
    x->cm[0] = dxh_giant_cm(m->out);
    x->cm[1] = tgt && g8d_active(tgt) ? dxh_giant_cm(tgt) / dxh_script_body(key) : 0.0f;
    dxh_f(r, DX_W_TUNIT, 0); dxh_f(r, DX_W_VUNIT, 0); dxh_f(r, DX_W_USKY, 0); dxh_f(r, DX_W_TSKY, 0); dxh_w(r, DX_W_CUT, 0);
    if (mode == 3 && tgt && g8d_cut_enabled() && !dxh_hud_closed
            && dxh_env("COLO_DYNAMAX_FX_HUD", 1.0f) >= 0.5f
            && gmm_attack_plan(key, dxh_env("COLO_DYNAMAX_FX_MOVE_CAM", 1.0f) > 0.5f)) {
        /* The native slide-out yields several frames. Do this before t0,
         * sound and poses, while the camera still belongs to the battle. */
        fightMenuAllFightOutPokemonCloseStatusMenu(1);
        x->attack_hud = 1;
        G8D_LOG("gen8: dynamax fx: HP windows closed before attack at step %u\n", g8d_now());
    }
    x->on = 1; x->key = bk; x->m = m; x->out = m->out; x->mode = mode; x->last_f = -1; x->tgt = tgt;
    dxh_w(r, DX_W_ACCENT, 0);    /* a reused run never inherits the last hit */
    if (mode == 3 && tgt && g8d_cut_enabled() && !dmh_off("COLO_GMAXMOVES_IMPACT")) {
        const GmmShot *shot = gmm_attack_plan(key, dxh_env("COLO_DYNAMAX_FX_MOVE_CAM", 1.0f) > 0.5f);
        const GmmAccent *accent = shot ? gmm_accent(shot->key) : NULL;
        x->shot_track.accent = accent;
        if (accent && !x->exact) {          /* (a file with Sword's own effects needs no others) */
            dxh_w(r, DX_W_ACCENT, accent->style);
            dxh_w(r, DX_W_CORE, accent->core);
            dxh_w(r, DX_W_EDGE, accent->edge);
            dxh_w(r, DX_W_RELEASE, shot->release);
            for (int i=0; i<4; ++i) dxh_w(r, DX_W_BEAT+i, accent->beat[i]);
        }
    }
    if (mode == 3) {
        if (dmh.on && !x->exact && !dmh_off("COLO_GMAXMOVES_DIRECTOR"))   /* (corrections by hand of the older files' records) */
            gmm_materials(key, dxh.blob[r], dxh_be32(dxh.keys + DXH_KEY * bk + 36), x->shot_track.accent != NULL);
        max_pose_start(r,key);
    }
    x->started_at = g8d_now();
    x->down = mode == 2 && m->down == 2 ? 1 + m->down_switch : 0;   /* (1 a faint's, 2 a switch-out's) */
    x->shots = (mode == 1 && m->cut_on) || x->down
        || (mode == 2 && m->ret_on && xdmax_polish() && dxh_key_index("return-switch") >= 0);
    x->reach = 0.0f;
    x->t0 = mode == 1 ? m->cut_t0 : x->down ? m->down_t0 : mode == 2 ? m->ret_t0 : g8d_now();
    const gptr seq = fightOutPokemon_GetSequencePtr(m->out), model = g8d_model_of(m->out);
    f32 feet[3] = { 0, 0, 0 };
    dxh_pos(seq, feet);
    x->ez[0] = feet[0] > 0.0f ? -1.0f : 1.0f; x->ez[1] = 0.0f; x->ez[2] = 0.0f;
    const f32 fac = dxh_factor(x, (s32)(g8d_now() - x->t0));
    const f32 lo = model ? colo_model_joint_span(G(model), 0) : 0.0f, hi = model ? colo_model_joint_span(G(model), 1) : 0.0f;
    x->h_own_world = hi - lo > 0.1f ? (hi - lo) / (fac > 0.01f ? fac : 1.0f) : 10.0f;
    x->h_full = x->h_own_world * (m->k > 1.0f ? m->k : 1.0f);
    if (mode == 2 && hi - lo > 0.1f) x->h_full = hi - lo;   /* (a return starts on the giant as it stands: a faint's curve isn't the turns' one) */
    const gptr tseq = dxh_trainer_seq(m->out), tmodel = dxh_model_of_seq(tseq);
    x->trainer_h = tmodel ? colo_model_joint_span(G(tmodel), 1) - colo_model_joint_span(G(tmodel), 0) : 0.0f;
    if (x->trainer_h < 1.0f) x->trainer_h = 15.0f;
    x->ut = x->trainer_h / dxh_env("COLO_DYNAMAX_FX_TRAINER_CM", 150.0f);
    x->ug = dxh_user_cm(x);
    dxh_w(r, DX_W_BLOB, dxh.blob[r]);
    dxh_w(r, DX_W_PLACE, place);
    dxh_w(r, DX_W_PLACE_BASE, dxh.place);
    /* (bit 16: a move's effects keep abreast of its camera, dmxfx.c colo_dmxfx_step) */
    dxh_w(r, DX_W_START, (mode == 3 || mode == 4) && !dmh_off("COLO_MOVES_FX_ABREAST") ? 1u << 16 : 0u);
    dxh_w(r, DX_W_MODE, (u32)mode);
    dxh_w(r, DX_W_PICS, (u32)x->pics);
    dxh_w(r, DX_W_TSIZE, tgt && g8d_active(tgt) ? 62 : 63);
    dxh_w(r, DX_W_CAMERA, 0);
    dxh_w(r, DX_W_STOP, 0);
    dxh_w(r, DX_W_HIDE, 0);
    dxh_w(r, DX_W_SEED, g8d_now() * 2654435761u + (u32)r);
    dxh_w(r, DX_W_FRAME, 0);  /* No previous attack/entrance tick during pre-update. */
    dxh_w(r, DX_W_DONE, 0); dxh_w(r, DX_W_LAST, 0); dxh_w(r, DX_W_LEFT, 0);
    if (mode == 5 && !strncmp(key, "move-", 5)) dmh_free(r);     /* (a move's particles lent to a common effect: without its models. host/xd/doll_scene.inc) */
    else if (mode >= 3 || (mode == 2 && !dmh_off("COLO_GMAXMOVES_RETURN")))   /* (a return: its screen and colour keys) */
        dmh_start(r, key, mode >= 3 && tgt && g8d_active(tgt) ? 62 : 63);
    if (mode == 3 && dmh.on) { extern u32 colo_retrace_count(void); colo_log("gen8: dynamax fx: move %s starts at retrace %u\n", key, colo_retrace_count()); }
    if (mode == 2 && dmh.on) { extern u32 colo_retrace_count(void); colo_log("gen8: dynamax fx: return %s starts at retrace %u\n", key, colo_retrace_count()); }
    const float hdr_default = mode == 2 && xdmax_polish() ? 155.f : 250.f;
    dxh_w(r, DX_W_HDR, ((u32)dxh_env("COLO_DYNAMAX_FX_HDR", hdr_default) & 0xFFFu) | (((u32)dxh_env("COLO_DYNAMAX_FX_VERTS", 12000.0f) / 256u) & 0x7FFu) << 12 |
                       (dmh.on && mode != 1 && !dmh_off("COLO_GMAXMOVES_TRACKS") ? 1u : 0u) << 27 |   /* (tracks 0x1C apart) */
                       (dmh.on && mode == 3 && !dmh_off("COLO_GMAXMOVES_FIELDUNIT") ? 1u : 0u) << 26 |   /* (the field unit for ground places) */
                       (dmh.on && mode != 1 ? ((u32)dxh_env("COLO_GMAXMOVES_ZBIAS", 2.0f) > 7u ? 7u : (u32)dxh_env("COLO_GMAXMOVES_ZBIAS", 2.0f)) : 0u) << 23 |   /* (the depth pull, 0.2% a step) */
                       ((u32)dxh_env("COLO_DYNAMAX_FX_DEBUG_DRAW", 0.0f) & 3u) << 28 |
                       (dmh.on && mode != 1 && !dmh_off("COLO_GMAXMOVES_NEARFADE") ? 1u : 0u) << 30 |   /* (the eye inside a sprite) */
                       (dmh_off("COLO_GMAXMOVES_FADE") || !dmh.on ? 1u : 0u) << 31);   /* (the fade rule: only with the models' section) */
    G8D_LOG("gen8: dynamax fx: run %d key %s (mode %d) at step %u: Pokemon at (%.1f %.1f %.1f), its joints %.1f high now (%.1f as a giant), "
            "trainer %08x %.1f high; units %.4f (trainer) %.4f (giant)\n", r, key, mode, g8d_now(), (double)feet[0], (double)feet[1],
            (double)feet[2], (double)(hi - lo), (double)x->h_full, tseq, (double)x->trainer_h, (double)x->ut, (double)x->ug);
    if (mode == 1) dxh_trainer_sections_log(tseq);
    /* Use a separate word after the 16 object pairs, leaving words 6
       and 7 free for vertex pages and the move-specific prop. Bit 0
       feathers c333 into the arena floor.
       Bit 1 holds a point of light over the timeout form swap. */
    if (dmh.on)
        dmh_w(r, DMH_SCENE_FX, mode >= 3 ? !dmh_off("COLO_GMAXMOVES_GROUND_FADE") :
              mode == 2 && xdmax_polish() ? (m->ret_on ? 3u : 1u) : 0u);
    dxh_w(r, DX_W_ON, 1);
    /* XD builds its visibility list before the next camera update. Stage
     * the trainer, camera and recall together without advancing any FX. */
    const u32 species = mode == 1 && xdmax_polish() ? g6m_national(x->out) : 0;
    const float span = species == 924 || species == 925 ? x->h_full * 2.20f : x->h_full;
    x->native = mode == 1 && x->shots && dxh_cam_end() > 0 && xdmax_bind(tmodel, 0, span);
    if (mode == 3 && tgt) dxh_face(r, m->out, tgt);
    if (x->native || (mode == 2 && x->shots && xdmax_polish()) || (mode == 3 && dmh.on && tgt && !dmh_off("COLO_GMAXMOVES_DIRECTOR")))
        dxh_update(0);
    return r;
}
static void dxh_stop(G8DMon* m, int mode)
{
    for (int r = 0; r < DX_RUNS; r++) if (dxr[r].on && dxr[r].m == m && (mode < 0 ? dxr[r].mode != 5 : dxr[r].mode == mode)) dxh_w(r, DX_W_STOP, 1);   /* (what it faints from plays on) */
}
static int g8d_cut_enabled(void);
/* the battle's HP windows: Sword shows none while its entrance's shots play; closed when they start, opened again when
 * the battle's camera is back (XD's own fightMenu calls, without waiting; COLO_DYNAMAX_FX_HUD=0 leaves them) */
static void dxh_hud(int show)
{
    if (dxh_env("COLO_DYNAMAX_FX_HUD", 1.0f) < 0.5f || show == !dxh_hud_closed) return;
    /* When both trainers transform, leave the HUD closed across the
       handoff. Opening and then closing it adds a second shot of the
       previous giant without its effects, exactly as the fade lifts. */
    if (show && xdmax_polish())
        for (int i = 0; i < SLOTS; i++) if (g8.b[i].out && g8.b[i].wanted) return;
    if (show) fightMenuAllFightOutPokemonOpenStatusMenu(1); else fightMenuAllFightOutPokemonCloseStatusMenu(0);
    dxh_hud_closed = !show;
    G8D_LOG("gen8: dynamax fx: HP windows %s\n", show ? "opened again" : "closed for Sword's shots");
}
/* Sword's shot of the entrance at frame f: 1 and eye, target, fov when the key's schedule has one */
static int dxh_camera_at(DxhRun* x, s32 f, f32* eye, f32* at, f32* fov, const f32* ot, const f32* og)
{
    /* The pack has eg_down_cam_04 on the switch key but no camera table
       on "return". The timeout script uses that same shot from tick zero. */
    const int key = x->mode == 2 && !x->down ? dxh_key_index("return-switch") : x->key;
    if (key < 0) return 0;
    const u8* ke = dxh.keys + DXH_KEY * key;
    const u32 n = dxh_be32(ke + 60), off = dxh_be32(ke + 56);
    static u8 sched[8 * 1024];
    static u32 sched_off;
    if (!n || n > 1024) return 0;
    if (sched_off != off) {
        if (fseek(dxh.f, (long)off, SEEK_SET) || fread(sched, 8, n, dxh.f) != n) return 0;
        sched_off = off;
    }
    int pick = -1;
    const u32 want = x->mode == 3 ? (dxh_rw((int)(x - dxr), DX_W_TSIZE) == 62 ? 3u : 2u) : 0xFFu;   /* (a move: by its target's size) */
    for (u32 i = 0; i < n; i++)
        if ((s16)dxh_be16(sched + 8 * i) <= f && (want == 0xFFu ? dxh_cam_kind(sched + 8 * i) < 2 : dxh_cam_kind(sched + 8 * i) == want)) pick = (int)i;
    if (pick < 0) return 0;
    const u8* s = sched + 8 * pick;
    const u32 cam = dxh_cam_index(s), frame_kind = dxh_cam_kind(s);
    if (cam >= dxh.ncam || !dxh.camdata[cam]) return 0;
    const u32 frames = dxh_be32(dxh.cams + DXH_CAM * cam + 24);
    s32 k = f - (s16)dxh_be16(s) + (s16)dxh_be16(s + 4);
    if (k < 0) k = 0;
    if ((u32)k >= frames) k = (s32)frames - 1;
    const f32* c = dxh.camdata[cam] + 8 * k;
    if (frame_kind >= 2) {   /* a Max Move's shots: each Sword key in its own Pokemon's frame (who 0 the user at ot, 1 its
                              * target at og; +z toward the other, a point id's height on it), on the real Pokemon at
                              * their real places, its offsets in that Pokemon's own Sword units (the giant's height /
                              * 1,500, a normal-size target's / 120): the gap between them is the battle's own */
        const u32 rows = dxh_be32(dxh.cams + DXH_CAM * cam + 24) / 3;
        if (!rows) return 0;
        s32 k3 = f - (s16)dxh_be16(s) + (s16)dxh_be16(s + 4);
        if (k3 < 0) k3 = 0;
        if ((u32)k3 >= rows) k3 = (s32)rows - 1;
        const f32* ra = dxh.camdata[cam] + 24 * k3;
        f32 wz[3] = { og[0] - ot[0], 0.0f, og[2] - ot[2] };
        const f32 gap = (f32)sqrt((double)(wz[0] * wz[0] + wz[2] * wz[2]));
        if (gap < 1.0f) return 0;
        wz[0] /= gap; wz[2] /= gap;
        f32 pe[2][3], pt[2][3];
        for (int ab = 0; ab < 2; ab++) {
            const f32* loc = ra + 8 * ab;
            const u32 code = (u32)ra[8 + 6 + ab], who = code / 64, point = code % 64;
            const f32* o = who ? og : ot;
            const f32 fz[3] = { who ? -wz[0] : wz[0], 0.0f, who ? -wz[2] : wz[2] };
            const f32 fx[3] = { fz[2], 0.0f, -fz[0] };   /* (up x forward) */
            const f32 h = who ? x->th : x->hnow_cam;
            f32 u = who ? h / (frame_kind == 3 ? 1500.0f : 120.0f) : h / 1500.0f;
            if (x->exact && x->sizes) u = who ? dxh_target_cm(x, h, gap) : x->cm[0];     /* (the effects' own: they belong together) */
            else
            if (dmh.on && gap / 1400.0f < u && !dmh_off("COLO_GMAXMOVES_FIELDUNIT")) u = gap / 1400.0f;   /* (the field unit: gmm_uf) */
            const f32 ph = (point == 0 || point == 15 || point == 32) ? 0.0f : point == 6 ? 0.7f : point == 8 ? 0.9f : 0.5f;
            for (int i = 0; i < 3; i++) {
                const f32 up = i == 1 ? 1.0f : 0.0f;
                pe[ab][i] = o[i] + up * ph * h + u * (fx[i] * loc[0] + up * loc[1] + fz[i] * loc[2]);
                pt[ab][i] = o[i] + up * ph * h + u * (fx[i] * loc[3] + up * loc[4] + fz[i] * loc[5]);
            }
        }
        const f32 t = ra[7];
        for (int i = 0; i < 3; i++) { eye[i] = pe[0][i] + t * (pe[1][i] - pe[0][i]); at[i] = pt[0][i] + t * (pt[1][i] - pt[0][i]); }
        /* (c57 shakes: in the camera's own right and up, the user's Sword units. Each shake value held
         *  for two frames: Sword's effect frames are 60 a second but Sword shows 30, so on Sword the shake moves at most
         *  every second frame; here every frame is shown and the shake jittered twice as fast (Max Ooze's close-up of
         *  the user). COLO_GMAXMOVES_SHAKE_HOLD=1: every frame's value, as before) */
        const s32 hold = dmh.on ? (s32)dxh_env("COLO_GMAXMOVES_SHAKE_HOLD", 2.0f) : 1;
        const f32* rs = hold > 1 ? dxh.camdata[cam] + 24 * (k3 - k3 % hold) : ra;
        const f32 sx = rs[16], sy = rs[17];
        if (sx != 0.0f || sy != 0.0f) {
            f32 d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
            const f32 dn = (f32)sqrt((double)(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
            if (dn > 1e-4f) {
                for (int i = 0; i < 3; i++) d[i] /= dn;
                f32 rx[3] = { -d[2], 0.0f, d[0] };   /* (d x up) */
                const f32 rn = (f32)sqrt((double)(rx[0] * rx[0] + rx[2] * rx[2]));
                if (rn > 1e-4f) { rx[0] /= rn; rx[2] /= rn; }
                const f32 uy[3] = { rx[1] * d[2] - rx[2] * d[1], rx[2] * d[0] - rx[0] * d[2], rx[0] * d[1] - rx[1] * d[0] };
                const f32 us = x->hnow_cam / 1500.0f;
                for (int i = 0; i < 3; i++) { const f32 o2 = us * (rx[i] * sx + uy[i] * sy); eye[i] += o2; at[i] += o2; }
            }
        }
        const f32 floor = (ot[1] < og[1] ? ot[1] : og[1]) + dxh_env("COLO_DYNAMAX_FX_CAM_FLOOR", 1.0f);
        if (eye[1] < floor) { const f32 dd = floor - eye[1]; eye[1] += dd; at[1] += dd; }
        *fov = gmm_shot_fov(dxh.camdata[cam], (s32)rows, k3);
        return 1;
    }
    const f32* o = frame_kind ? og : ot;
    /* (the landing shots are made for Sword's giant: eg_land01's last shot, 3,850 away at 45 degrees looking up about 30,
     * frames it from the knees up when it is about 4,500 tall (COLO_DYNAMAX_FX_CAM_GIANT_CM); the particles keep
     * 1,275) */
    const f32 u = frame_kind ? x->h_full / dxh_env("COLO_DYNAMAX_FX_CAM_GIANT_CM", 4500.0f) : x->ut;
    f32 ex[3], ey[3] = { 0.0f, 1.0f, 0.0f };
    ex[0] = ey[1] * x->ez[2] - ey[2] * x->ez[1]; ex[1] = ey[2] * x->ez[0] - ey[0] * x->ez[2]; ex[2] = ey[0] * x->ez[1] - ey[1] * x->ez[0];
    for (int i = 0; i < 3; i++) {
        eye[i] = o[i] + u * (ex[i] * c[0] + ey[i] * c[1] + x->ez[i] * c[2]);
        const f32 t = o[i] + u * (ex[i] * c[3] + ey[i] * c[4] + x->ez[i] * c[5]);
        at[i] = eye[i] + (t - eye[i]) * 40.0f;   /* (Sword's target is 5 units ahead: a point further on the same line) */
    }
    /* (Sword's land shots start under its ground (y -98): no lower than COLO_DYNAMAX_FX_CAM_FLOOR (1.0) above the floor,
     * the same look) */
    const f32 floor = o[1] + dxh_env("COLO_DYNAMAX_FX_CAM_FLOOR", 1.0f);
    if (eye[1] < floor) { const f32 up = floor - eye[1]; eye[1] += up; at[1] += up; }
    *fov = c[6];
    return 1;
}
static s32 dxh_cam_end(void) { return (s32)dxh_env("COLO_DYNAMAX_FX_CAM_END", 1036.0f); }
/* each step (colo_dynamax_update, before the particles' own step): the stages, the camera, the player's step */
#include "max_probe.inc"
#include "xd_throw.inc"
#include "gen8_dmxcam.inc"
#include "xd/backdrop.inc"   /* (the stage while a move plays) */
/* eg_ball01 c28: a dark silhouette as the plates open, three red pulses
   with the growth beats, then ordinary battle colour. Keep a little fill
   so the model's forms still read on stages with a black backdrop. */
static void xdmax_growth(int r, gptr out, gptr model, s32 f)
{
    if (!dmh.on || !dxh.scratch || !xdmax_polish() || dmh_off("COLO_GMAXMOVES_COLOR")) return;
    if (f < 500 || f >= 673 || !model) { dmh_color_put_back(r, 0); return; }
    const float reveal = xdmax_ramp(f, 645, 673);
    const float pulse = xdmax_ramp(f, 518, 534) + xdmax_ramp(f, 581, 604) + xdmax_ramp(f, 631, 648);
    const float key[3] = { .057f + .065f * pulse, .022f + .008f * pulse, .065f + .017f * pulse };
    float tint[3];
    for (int k = 0; k < 3; k++) tint[k] = key[k] + (1.f - key[k]) * reveal;
    dmh_tint(r, 0, out, model, tint, f, 1);
}
/* At Agate the left edge of the low, wide Clawitzer shot looks
   through a break between hills on the far flank. Orbit the camera
   and its aim together, keeping the same range and pitch. */
static void xdmax_agate(const float *feet, float *eye, float *at, float *return_fov)
{
    if (feet[0] >= 0.f || feet[2] <= 0.f || fightFloor_GetFightFloorDataId(0) != 14) return;
    /* The entrance needs a 30-degree orbit to see the eyes round the
       claw. The lower return camera sees both ends of the ridge, so use
       17 degrees and frame between them throughout the shrink. */
    const float cs = return_fov ? .9563048f : .8660254f;
    const float sn = return_fov ? .2923717f : .5f;
    if (return_fov) *return_fov *= .76f;
    for (int i = 0; i < 2; i++) {
        float *p = i ? at : eye;
        const float x = p[0] - feet[0], z = p[2] - feet[2];
        p[0] = feet[0] + cs * x - sn * z;
        p[2] = feet[2] + sn * x + cs * z;
    }
}
/* Keep the same bearings and beats as eg_down. Normally the chest is
   about halfway up the giant. Mew's tail spans most of its joint range.
   Its body floats much higher. Use the scripted shrink curve for a steady
   focus instead of chasing the animated tail's bounding box each tick. */
static float xdmax_return(DxhRun* x, s32 f, const float *feet, float *eye, float *at, float *fov)
{
    const u32 species = g6m_national(x->out);
    const int mew = species == 151;
    const float h = fmaxf(x->h_full, 2.f);
    const float normal = 1.f / fmaxf(x->m->k, 1.f);
    const float shrink = x->down ? g8d_down_curve(x->m, (float)f) * normal :
        1.f - (1.f - .37f) * xdmax_ramp(f, 21, 55) + (normal - .37f) * xdmax_ramp(f, 76, 142);
    const int rear = x->down == 1 && f >= 31 && f < 61;
    const int wide = x->down == 1 && f >= 61 && f < 117;
    /* Multiple bodies share one skeleton. Maushold's ears extend to
       3.05 units above ground, across a 6.55-unit span, on just 1.94
       units of measured joint height. Frame the whole family. */
    const int family = species == 924 || species == 925;
    const float y = feet[1] + h * shrink * (mew || family ? .80f : .53f);
    const float finish = !x->down ? xdmax_ramp(f, 82, 161) :
                         x->down == 2 ? xdmax_ramp(f, 0, 29) : xdmax_ramp(f, 133, 187);
    // Follow the silhouette while it shrinks. On a switch, stop the
    // dolly with the shrink so the giant never appears to grow back.
    const float close = x->down == 2 ? fmaxf(.91f, 1.6f * normal) : fmaxf(.47f, 1.9f * normal);
    const float pull = (x->down != 1 || f >= 117) ? 1.65f - finish * (1.65f - close) :
                       rear ? 1.82f : wide ? 1.13f : 1.f;
    const float wide_start = family ? 3.05f : species == 693 ? 1.25f : 1.f;
    const float tight = family && !x->down ? 1.6f : 1.f;
    const float width = tight + (wide_start - tight) * (1.f - xdmax_ramp(f, x->down == 1 ? 136 : 21, x->down == 1 ? 191 : 108));
    for (int k = 0; k < 3; k++) eye[k] = feet[k] + (eye[k] - feet[k]) * pull * width;
    const float rise = family ? .30f - .23f * finish : rear ? .31f : wide ? .16f : .07f + finish * .10f;
    eye[1] = fmaxf(eye[1], feet[1] + 1.f + h * rise);
    at[0] = feet[0]; at[1] = y; at[2] = feet[2];
    /* By the body itself (host/gen8_dmxcam.inc), on the same bearings and beats: whole as a giant and at its own size. */
    if (dc_return(x->out, g8d_model_of(x->out), x->m->k, x->down || f < G8C_RHIDE_F, x->down, rear ? 1 : wide ? 2 : 0,
                  x->down ? g8d_down_curve(x->m, (float)f) * normal :
                            g8d_ret_curve(x->m, fminf((float)f, 79.f)) * normal * (1.f + .3f * xdmax_ramp(f, 24, 64)),
                  x->down ? 0.f : xdmax_ramp(f, 74, 134),
                  x->down == 1 && f < 117 ? rear ? .74f : wide ? .70f : .84f : .82f, .50f + .16f * finish, feet, eye, at, fov))
        return at[1];
    if (!x->down && species == 693) xdmax_agate(feet, eye, at, fov);
    if (x->down != 1 || f >= 117) *fov *= 1.12f;
    return y;
}
/* Final G-Max shot only. Hidden joints can tower above the face (Venusaur
 * has a 41-unit tail rig and a 15-unit canopy). The original form's scale
 * can also put the camera inside the new model. Use the idle mesh and eye
 * sockets in model units. In compact rooms preserve the visible span. */
static int xdmax_arrival(u32 species, float scale, const float *feet,
                         const float *right, const float *forward, float *eye, float *at, float *fov)
{
    static const struct {
        u32 id;
        float near_d, far_d, face, settle, side, front, back, base, rise;
    } shots[] = {
        {   3, 23, 29,  5.f, 6.8f,    0, 7.6f, 4.2f,  0,  9 }, /* Venusaur */
        {  52, 15, 30,25.5f,19.2f,    0, 1.1f,    0, 11, 20 }, /* Meowth */
        { 861, 23, 33, 22.f,17.5f,    0,    0,    0,  0, 15 }, /* Grimmsnarl */
        { 851, 18, 23, 4.2f, 4.1f,-1.7f, 9.5f, 5.0f,  0,  5 }, /* Centiskorch */
        { 841, 24, 33, 25.f, 20.f,    0,    0,    0, 11,  8 }, /* Flapple */
        { 842, 24, 33, 25.f, 20.f,    0,    0,    0, 11,  8 }, /* Appletun */
        { 869, 24, 33, 24.f, 20.f,    0,    0,    0,  0, 15 }, /* Alcremie */
        { 826, 21, 28,13.2f,10.7f,    0,    0,    0,1.2f, 4 }, /* Orbeetle */
    };
    for (u32 i=0; i<sizeof shots/sizeof shots[0]; i++) {
        if (shots[i].id!=species) continue;
        /* In the Eatery the last part of Orbeetle's sweep crosses a
         * wooden post. Keep its original camera in every other arena. */
        if (species == 826 && fightFloor_GetFightFloorDataId(0) != 95) return 0;
        const float d=hypotf(eye[0]-feet[0],eye[2]-feet[2]);
        if (d<.01f) return 0;
        /* The final track runs from 0.815 to 1.50 original body heights. */
        const float t=fminf(1.f,fmaxf(0.f,(d/xdm.full-.815f)/.685f));
        const float pull=scale*(shots[i].near_d+t*(shots[i].far_d-shots[i].near_d))/d;
        const float z=shots[i].front+t*(shots[i].back-shots[i].front);
        for (int k=0;k<3;k+=2) {
            at[k]=feet[k]+scale*(shots[i].side*right[k]+z*forward[k]);
            eye[k]=at[k]+(eye[k]-feet[k])*pull;
        }
        at[1]=feet[1]+scale*(shots[i].face+t*(shots[i].settle-shots[i].face));
        eye[1]=feet[1]+scale*(shots[i].base+shots[i].rise*(eye[1]-feet[1])/xdm.full);
        /* Meowth grows from a 50-unit throw track to a 30.25-model-unit
         * tower. From tick 849 the only remaining native draws are the
         * storm. Offset their origin by the extra height, after sampling
         * the camera. xdmax_track restores the origin on every tick. */
        if (species == 52)
            xdm.org[1] = feet[1] + fmaxf(0.f, scale * 30.25f - xdm.full);
        /* Use one clear cylinder throughout the dolly. Sampling a new
         * room sector each tick can snap the eye at trees and pillars. */
        const u16* room = gmm_room();
        if (room && (gmm_room_was == 100 || gmm_room_was == 95)) {
            float radius, ceiling;
            gmm_fit_room(room, &radius, &ceiling);
            float r = hypotf(eye[0], eye[2]);
            const int above = gmm_room_was == 95 && scale*fminf(shots[i].face, shots[i].settle) > 68.3f;
            if (above || r > radius || eye[1] > feet[1] + ceiling) {
                const float before = hypotf(d * pull, eye[1] - at[1]);
                /* Centiskorch looks out through a narrow gap in its
                 * flames. Approach the eye along the original sightline.
                 * Both low bands in Bandstand Square clear 68 units. */
                if (species == 851 && gmm_room_was == 100 && r > radius) {
                    const float weight = fminf(.48f, (r-radius)/r);
                    for (int k=0; k<3; k+=2) {
                        const float face = feet[k] + scale*(12.f*forward[k] - 2.4f*right[k]);
                        eye[k] += weight*(face - eye[k]);
                    }
                    eye[1] += weight*(feet[1] + scale*3.8f - eye[1]);
                    if (eye[1] < feet[1] + 26.f) radius = 62.f;
                    r = hypotf(eye[0], eye[2]);
                }
                if (r > radius) {
                    eye[0] *= radius / r;
                    eye[2] *= radius / r;
                }
                const float half = .00872664626f;
                const float horizontal = hypotf(eye[0]-at[0], eye[2]-at[2]);
                /* Treasure Eatery's roof tops out at 68.3 units. Tall
                 * forms already pass through it. Track their faces in
                 * the clear space above it and keep the roof below the
                 * frame. Test the whole shot to avoid switching mid-cut. */
                if (above) {
                    eye[1] = feet[1] + 75.f;
                    *fov = 36.f + 4.f*t;
                    at[1] = fmaxf(at[1], eye[1] + horizontal*tanf(*fov * half) - 3.f);
                    return 1;
                }
                eye[1] = fminf(eye[1], feet[1] + ceiling);
                /* Match the projected height at the point of focus so
                 * moving in past the hedge does not crop the subject. */
                const float after = hypotf(horizontal, eye[1]-at[1]);
                *fov = gmm_bound(atanf(tanf(*fov * half) * before / fmaxf(1.f, after)) / half, 25.f, 98.f);
            }
        }
        /* Orbeetle's face is about 14 model units ahead of the saucer
         * center. Keep the safe eye and lens, then aim at the face. */
        if (species == 826) {
            for (int k=0; k<3; k+=2)
                at[k] = feet[k] + forward[k]*scale*(13.7f - t);
            at[1] = feet[1] + scale*(11.8f - 1.2f*t);
        }
        return 1;
    }
    return 0;
}
#include "gen8_dmxaura.inc"
static void dxh_update(u32 steps)
{
    xdmax_fade_tick(0);
    static u32 tlog_next;   /* (COLO_DYNAMAX_TRAINER_LOG=1: each trainer's motion state twice a second, for the proof runs) */
    if (steps && g8d_now() >= tlog_next && getenv("COLO_DYNAMAX_TRAINER_LOG")) {
        tlog_next = g8d_now() + 30;
        for (int r = 0; r < 4; r++) {
            const gptr seq = rd32(0x80478170u + 16 * r);
            if (seq && rd32(seq + 8) == 1)
                colo_log("gen8: trainer row %d %08x at step %u: section %u step %u flags %02x visible %u\n", r, seq, g8d_now(), rd8(seq + 0x52),
                         rd8(seq + 0x53), rd8(seq + 0x54), rd8(seq + 6));
        }
    }
    xdm.active=0;
    dxh_back_hold();
    if (!dxh.f || !dxh.stage) return;
    dxh_trainer_hold();
    int any = 0, cam_wanted = 0, release_attack = 0;
    for (int r = 0; r < DX_RUNS; r++) {
        DxhRun* x = &dxr[r];
        if (!x->on) continue;
        const int cam_left = x->mode == 1 && x->shots && (s32)(g8d_now() - x->t0) < dxh_cam_end();   /* (the shots go on after the particles) */
        /* (XD queues a picture's models one tick before it: whom a move's last shot left out is shown again first, and its camera
         * goes on the next tick; else the battle's first picture after it was the empty arena. That tick is the last one that still has
         * its effects: camera, dark and effects go in one picture, as in Sword; else its target stood there bare for a moment.) */
        int over = x->closing == 1;
        if (x->closing == 3) { x->closing = 2; dxh_w(r, DX_W_CAM_ON, 2); x->cam = 0; dxh_w(r, DX_W_FREE, 1); dxh_face_back(r); }
        else if (x->mode == 3 && x->exact && x->cam && !x->closing && (s32)dxh_rw(r, DX_W_LEFT) > 4 && x->m && x->m->out == x->out) {
            /* (Phantasm's and Snooze's black curtain opens for 30 steps after the script has let the battle go: it opens on the battle's
             * own picture, as in Sword, not on the target of a move that is over. What stood at the target ends with its shot: our battle's
             * camera stands so near a giant that Phantasm's pillar burned round the eye, over the black.) */
            const GmmShot* own = gmm_attack_plan((const char*)dxh.keys + DXH_KEY * x->key, 1);
            if (own && own->hit && (s32)(g8d_now() - x->t0) >= own->release - 1) { x->closing = 3; dmh_show_all(r); dxh_others(0, 0, 1); }
        }
        if (x->mode == 3 && x->cam && !x->closing && (dxh_rw(r, DX_W_DONE) || (steps == 1 && dxh_rw(r, DX_W_LAST))) && x->m && x->m->out == x->out) {
            x->closing = 1; any = 1;
            dmh_show_all(r); dxh_others(0, 0, 1);
            if (dxh_rw(r, DX_W_DONE)) continue;
        }
        if (x->mode == 4 && x->cam && x->m && x->m->out == x->out && mvd_closes(r)) { any = 1; continue; }
        if ((x->mode == 4 ? !mvfx_live(r) : x->mode == 5 ? !cmfx_live(r) : ((dxh_rw(r, DX_W_DONE) || over) && !cam_left)) || g8d_now() - x->started_at > 3600u || !x->m || x->m->out != x->out ||
            (x->down && !fightOutPokemon_GetSequencePtr(x->out))) {   /* (a faint's: XD's own faint has let its Pokemon go) */
            G8D_LOG("gen8: dynamax fx: run %d ends at frame %d: %u sets, %u particles at most, %u not made (the pool full)\n", r,
                    (int)dxh_rw(r, DX_W_FRAME), dxh_rw(r, DX_W_SETS), dxh_rw(r, DX_W_PEAK), dxh_rw(r, DX_W_DROPPED));
            if (x->closing == 2) dxh_hud(1);
            if (x->cam && x->mode == 4) { mvh_over(); mvf_over(0, 0); }
            if (x->cam) release_attack = 1;   /* (an entrance's too: else the battle's camera stood still, with its lens, until the next Max Move) */
            if (x->cam) { dxh_w(r, DX_W_CAM_ON, 2); x->cam = 0; dxh_others(0, 0, 1); if (x->mode != 2) dxh_hud(1); if (x->mode == 1) dxh_trainer_stand_aside(dxh_slot(x->m)); }
            dxh_w(r, DX_W_ON, 0);
            colo_dmxfx_step(0);
            dxh_free(r);
            continue;
        }
        any = 1;
        const s32 f = (s32)(g8d_now() - x->t0);
        const gptr seq = fightOutPokemon_GetSequencePtr(x->out), model = g8d_model_of(x->out);
        f32 feet[3] = { 0, 0, 0 };
        dxh_pos(seq, feet);
        dxh_signs(x, 0);
        /* (an ordinary move goes on from the battle's own picture, so what lights the field stays; but where its script takes the stage away, that goes with
         * it: Dynamax Cannon 130 steps after Electric Terrain had the terrain's last bolt over a third of its black) */
        for (int i = 0; x->mode == 4 && i < DX_RUNS; i++) if (i != r && dxr[i].on && dxr[i].mode == 5 && cmfx_field(i) && colo_dmxfx_stage_away(r, f)) dxh_field_ends(r, "a move that has the stage away");
        if (x->mode == 2 && !x->down) dc_go_home(r, f, feet);
        const f32 fac = dxh_factor(x, f);
        f32 hnow = x->h_own_world * fac;
        if (model && fac > 0.05f && rd8(seq + 6)) {
            const f32 lo = colo_model_joint_span(G(model), 0), hi = colo_model_joint_span(G(model), 1);
            if (hi - lo > 0.1f) { hnow = hi - lo; x->h_own_world = hnow / fac; }
        }
        if (x->mode != 2) {
            x->h_full = x->h_own_world * (x->m->k > 1.0f ? x->m->k : 1.0f);
            x->ug = dxh_user_cm(x);
        }
        const int slot = dxh_slot(x->m);
        f32 ot[3] = { feet[0], feet[1], feet[2] };
        const gptr tseq = dxh_trainer_seq(x->out);
        if (x->mode == 1 && slot >= 0) {
            if (model && !dxt[slot].moved) {
                const f32 reach = colo_model_joint_radius(G(model)) / (fac > 0.01f ? fac : 1.0f) * (x->m->k > 1.0f ? x->m->k : 1.0f);
                dxh_trainer_move(slot, x->out, feet, x->ez, reach);
            }
            if (dxt[slot].moved) {   /* (the giant's place may change: its Gigantamax model is placed by its size) */
                dxt[slot].at[0] = feet[0] + x->ez[0] * dxt[slot].d; dxt[slot].at[2] = feet[2] + x->ez[2] * dxt[slot].d;
                ot[0] = dxt[slot].at[0]; ot[1] = dxt[slot].at[1]; ot[2] = dxt[slot].at[2];
            }
            mx_probe(dxh_model_of_seq(tseq),f,slot,ot,x->ez);
            /* the trainer's motions */
            if (tseq && getenv("COLO_DYNAMAX_FX_TRAINER_PROBE")) {   /* (a test: each section with motions in turn, 90 frames each) */
                static const int probe[] = { 1, 2, 4, 5, 10, 0 };
                for (int i = 0; i < 6; i++) if (x->last_f < 90 * i && f >= 90 * i) {
                    Sequence_DoAnimation(tseq, probe[i]);
                    G8D_LOG("gen8: dynamax fx: probe: trainer section %d at frame %d\n", probe[i], f);
                }
            }
            /* (the native entrance poses the trainer at draw time and puts every joint back after it: XD's own
             * motion runs on underneath untouched. Only the earlier entrance plays the trainer's own sections.) */
            if (tseq && !x->native && x->last_f < 0 && dxh_section(0)) dxh_trainer_section(x, tseq, dxh_section(0));
            if (tseq && !x->native && x->last_f < 380 && f >= 380 && dxh_section(1)) dxh_trainer_section(x, tseq, dxh_section(1));
        } else if (tseq && dxh_pos(tseq, ot)) g8d_trainer_front(tseq, ot);
        /* Retain the initial scale while a giant leans into the attack. */
        if (x->mode == 3 && max_pose[r].cue) {
            if (max_pose[r].actor_height == 0.0f) max_pose[r].actor_height = hnow;
            else if (max_pose[r].actor_height > 0.1f) {
                hnow = x->h_full = max_pose[r].actor_height;
                x->ug = dxh_user_cm(x);
            }
            max_pose_update(r,x->out,x->tgt,(s32)dxh_rw(r, DX_W_FRAME));
        }
        x->last_f = f;
        f32 ey[3] = { 0.0f, 1.0f, 0.0f }, ex[3];
        ex[0] = ey[1] * x->ez[2] - ey[2] * x->ez[1]; ex[1] = ey[2] * x->ez[0] - ey[0] * x->ez[2]; ex[2] = ey[0] * x->ez[1] - ey[1] * x->ez[0];
        dxh_v(r, DX_W_OT, ot); dxh_f(r, DX_W_UT, x->ut);
        /* eg_down_finish_exp01 uses 15x and 25x emitter groups. Leave
           the giant's face above the burst and ease back to full size
           for the rings that follow. Camera units remain unchanged. */
        float burst = x->down == 1 && xdmax_polish() ? .72f + .28f * xdmax_ramp(f, 108, 120) : 1.f;
        /* The floating body is a small fraction of Mew's tail span.
           Reduce the opaque core while the outer rings crest. */
        if (x->down == 1 && xdmax_polish() && g6m_national(x->out) == 151)
            burst *= 1.f - .34f * xdmax_ramp(f, 61, 87) * (1.f - xdmax_ramp(f, 114, 124));
        if (x->mode == 2 && !x->down) burst = dc_lights(x->out, f, x->ug);
        dxh_v(r, DX_W_OG, feet); dxh_f(r, DX_W_UG, x->ug * burst);
        dxh_v(r, DX_W_EX, ex); dxh_v(r, DX_W_EY, ey); dxh_v(r, DX_W_EZ, x->ez);
        dxh_f(r, DX_W_HNOW, hnow); dxh_f(r, DX_W_HFULL, x->h_full);
        dxh_v(r, DX_W_FEET, feet);
        if (x->mode == 2) mxp_update(r, feet, hnow, x->ez, 0, 0.0f);
        if (x->mode == 4) { mvfx_frame(r, x, f, feet, hnow); mvh_frame(r, x, f); }   /* (an ordinary move's key, host/moves_fx.inc; move_halves.inc) */
        if (x->mode == 5) cmfx_frame(r, f);                   /* (a common effect's, host/common_fx.inc) */
        if (dmh.on && x->mode >= 2)
            dmh_poke_color(r, x->out, x->mode != 2 ? x->tgt : 0, (s32)dxh_rw(r, DX_W_FRAME), x->mode >= 4 ? 3 : x->mode);
        if (x->mode == 3) {   /* a move: the user's frame faces its target, the target's faces back */
            if (dmh.on) dmh_fps_tick(r);
            if (x->reach <= 0.0f && model && fac > 0.05f) x->reach = colo_model_joint_radius(G(model));
            const gptr tseq2 = x->tgt ? fightOutPokemon_GetSequencePtr(x->tgt) : 0, tmodel2 = dxh_model_of_seq(tseq2);
            f32 tf[3] = { -feet[0], feet[1], feet[2] }, th = 10.0f, d[3];
            if (tseq2) dxh_pos(tseq2, tf);
            if (tmodel2) { const f32 lo = colo_model_joint_span(G(tmodel2), 0), hi = colo_model_joint_span(G(tmodel2), 1); if (hi - lo > 0.1f) th = hi - lo; }
            if (max_pose[r].cue && tmodel2) {
                if (max_pose[r].target_height == 0.0f) max_pose[r].target_height = th;
                else th = max_pose[r].target_height;
            }
            d[0] = tf[0] - feet[0]; d[1] = 0.0f; d[2] = tf[2] - feet[2];
            const f32 n = (f32)sqrt((double)(d[0] * d[0] + d[2] * d[2]));
            if (n > 0.01f) { x->ez[0] = d[0] / n; x->ez[1] = 0.0f; x->ez[2] = d[2] / n; }
            ex[0] = ey[1] * x->ez[2] - ey[2] * x->ez[1]; ex[1] = ey[2] * x->ez[0] - ey[0] * x->ez[2]; ex[2] = ey[0] * x->ez[1] - ey[1] * x->ez[0];
            dxh_v(r, DX_W_EX, ex); dxh_v(r, DX_W_EZ, x->ez);
            const f32 tez[3] = { -x->ez[0], 0.0f, -x->ez[2] };
            dxh_v(r, DX_W_TFEET, tf); dxh_f(r, DX_W_THEIGHT, th); dxh_v(r, DX_W_TEZ, tez);
            dxh_w(r, DX_W_TSIZE, x->tgt && g8d_active(x->tgt) ? 62 : 63);
            mxp_update(r, feet, hnow, x->ez, x->tgt ? tf : 0, th);
            const int play_shots = g8d_cut_enabled() && dxh_env("COLO_DYNAMAX_FX_MOVE_CAM", 1.0f) > 0.5f && x->tgt;
            const GmmShot* plan = gmm_attack_plan((const char*)dxh.keys + DXH_KEY * x->key, play_shots);
            const int subject = !plan ? -1 : (plan->burst && f >= plan->cut);
            if (plan && x->shot_h[0] == 0) {
                /* Record before hiding either model. Avoid pumping the lens along
                 * with a tail, wing or damage motion later in the shot. */
                x->shot_h[0] = fmaxf(1, hnow); x->shot_h[1] = fmaxf(1, th);
                const u32 user = figthOutPokemonGetPokemonDataId(x->out) & 0xFFFF;
                const u32 national = g6m_national(x->out);
                x->shot_track.machamp = national == 68 && !strcmp(plan->key, "max-rock");
                x->shot_track.high_perch = x->m && x->m->swapped && national == 818 && !strcmp(plan->key, "max-ice");
                if (x->shot_track.machamp || (user == 76 && !strcmp(plan->key, "max-rock")))
                    gmm_launch_rock(r, x->shot_track.machamp, x->exact ? hnow / 1500.0f / x->ug : 1.0f);
                if (!x->exact) gmm_exposure(r, plan->key);
                if (x->m && x->m->swapped && national == 826 && model && (rd32(model) & 0x10000000u)) {
                    /* The giant disc exceeds the game's ground shadow map.
                     * Omit its rectangular cast during the directed shot. */
                    x->cast_paused = model;
                    GSmodelClearShadowFlags(model, 1);
                }
                x->shot_track.eevee = x->m && x->m->swapped && user == 133;
                x->shot_reach[0] = x->reach;
                x->shot_reach[1] = tmodel2 ? colo_model_joint_radius(G(tmodel2)) : th * 0.6f;
                for (int j = 0; j < 2; j++) {
                    const f32 h = x->shot_h[j], raw = x->shot_reach[j];
                    const gptr actor = j ? tmodel2 : model;
                    if (actor && raw > 2.1f * h) {
                        const f32 body = colo_model_radius_within(G(actor), 2.1f * h);
                        const u32 actor_id = figthOutPokemonGetPokemonDataId(j ? x->tgt : x->out) & 0xFFFF;
                        x->shot_reach[j] = gmm_body_radius(h, raw, body, actor_id);
                        G8D_LOG("gen8: max shot radius %d raw %.2f body %.2f h %.2f framed %.2f\n",
                                j, raw, body, h, x->shot_reach[j]);
                    }
                    /* By the body itself (host/gen8_dmxcam.inc). A Gigantamax look keeps the measures its shots were composed with. */
                    const G8DMon* giant = j ? x->tgt ? g8d_active_mon(x->tgt) : 0 : x->m;
                    f32 real_h, real_reach;
                    dc_base[r][j] = 0;
                    dc_actor_net(r, actor, j, giant != 0, giant && giant->swapped);
                    if (!(giant && giant->swapped) && dc_actor(actor, giant != 0, &real_h, &real_reach, &dc_base[r][j])) {
                        G8D_LOG("gen8: max shot body %d: joints %.2f high, %.2f reach; body %.2f, %.2f, its lowest point %.2f up\n",
                                j, h, x->shot_reach[j], real_h, real_reach, dc_base[r][j]);
                        x->shot_h[j] = fmaxf(1, real_h); x->shot_reach[j] = real_reach;
                    }
                }
            }
            if (plan && x->shot_h[0] > 0 && !x->seen) { x->seen = 1; dxh_pictures(x, plan, feet, tf, n, hnow, th); }
            const f32 tcm = dxh_target_cm(x, th, n);
            dxh_f(r, DX_W_TUNIT, tcm);
            dxh_f(r, DX_W_VUNIT, subject == 1 && tcm > 0.0f ? tcm : x->ug);
            dxh_f(r, DX_W_USKY, x->sky[0]); dxh_f(r, DX_W_TSKY, x->sky[1]);
            dxh_w(r, DX_W_CUT, x->exact && plan && plan->hit ? plan->cut : 0);
            /* XD queues models one tick before the corresponding image.
             * Switch both draw lists together so a giant cannot obscure
             * the incoming subject on the first frame of its shot. */
            const int visible = plan && plan->burst && f == plan->cut - 1 ? 1 : subject;
            if (dmh.on && !x->closing) dmh_visibility(r, x->out, x->tgt, plan ? f : (s32)dxh_rw(r, DX_W_FRAME), visible);
            if (dmh.on && !plan && x->closing != 2) dmh_hp_windows(r, (s32)dxh_rw(r, DX_W_FRAME));
            /* Sword's shots of the move (its c50 camera keys, c57 shakes baked in), until the particles end */
            if (play_shots && x->closing != 2) {
                f32 eye[3], at[3], fov;
                x->th = th; x->hnow_cam = hnow;
                const int recorded = dxh_camera_at(x, f, eye, at, &fov, feet, tf);
                if (recorded || plan) {
                    if (!recorded) {
                        /* eg743 is self-targeted. Its two camera anchors coincide.
                         * Some other moves start a few ticks before the first c50. */
                        for (int j = 0; j < 3; j++) {
                            at[j] = feet[j] + (j == 1 ? 0.52f * hnow : 0);
                            eye[j] = at[j] + x->ez[j] * hnow * 1.65f;
                        }
                        fov = 52;
                    }
                    gmm_uf = n / 1400.0f;
                    gmm_tcm = x->exact ? tcm : 0.0f;
                    for (int i = 0; i < 2; i++) gmm_wide[i] = x->exact ? x->wide[i] : 0.0f;
                    gmm_side = x->exact ? x->side : 0.0f;
                    gmm_front = x->exact && x->sizes;
                    for (int i = 0; i < 2; i++) gmm_rock[i] = colo_dynamax_rock(r, x->ug, 1 + i);
                    if (dmh.on) gmm_keep_drawn(r, x->out, x->tgt);
                    if (dmh.on && recorded) dmh_camera(r, f, tf, tez, th, eye, at, &fov);
                    if (plan) {
                        /* Keep allies and trainers out of tight shots. The end-of-run
                         * and battle-reset paths already restore these sequences. */
                        if (!x->closing) dxh_others(seq, tseq2, 0);
                        const f32 *who = subject ? tf : feet, hangs = dc_base[r][subject];
                        const f32 base[3] = { who[0], who[1] + hangs, who[2] };
                        gmm_small_unit = subject ? th : 0;   /* (what the effects at the target are sized by) */
                        const int own = recorded && subject && x->own && f >= x->own && f < plan->release;      /* (Sword's own shot of it: dxh_owns) */
                        const f32 oe[3] = { eye[0], eye[1], eye[2] }, oa[3] = { at[0], at[1], at[2] }, ol = fov;
                        gmm_direct(plan, &x->shot_track, f, base, x->ez, x->shot_h[subject], x->shot_reach[subject],
                                   gmm_bound(n / 112.0f, 0.8f, 1.25f), fminf(feet[1], tf[1]) + 0.5f * hangs, gmm_room(), eye, at, &fov);
                        if (own) { memcpy(eye, oe, sizeof oe); memcpy(at, oa, sizeof oa); fov = ol; }
                        else if (!subject || !(dc_incoming(r, plan, f, tmodel2, tf, x->ez, th, fminf(feet[1], tf[1]), eye, at, &fov) ||
                                          dc_broken_ground(r, plan, f, x->tgt && g8d_active(x->tgt), tf, x->ez, th, fminf(feet[1], tf[1]), eye, at, &fov)))
                            dc_actor_shot(r, subject, subject ? tf : feet, fminf(feet[1], tf[1]), eye, at, &fov);
                        if (!plan->burst && x->exact) {
                            if (x->sizes) dxh_guard_shot(r, x, f, eye, at, fminf(dxh_guard_cm(r, f, eye, fov), x->cm[0]));
                            x->guard = dxh_guard_cm(r, f, eye, fov);
                        }
                        if (getenv("COLO_GMAXMOVES_SHOTLOG"))
                            G8D_LOG("gen8: max shot %s %d subject %d h %.2f reach %.2f eye %.3f %.3f %.3f at %.3f %.3f %.3f fov %.2f\n",
                                plan->key, f, subject, x->shot_h[subject], x->shot_reach[subject], eye[0], eye[1], eye[2],
                                at[0], at[1], at[2], fov);
                    } else {
                    /* (Sword's shots pass close to the giant: the eye kept out of the user's body (its reach round its
                     * feet, below its height) and the target's, backed off along the look) */
                    for (int who = 0; who < 2; who++) {
                        const f32* c = who ? tf : feet;
                        const f32 rad = (who ? 0.6f * th : (x->reach > 1.0f ? x->reach : 0.4f * hnow)) * dxh_env("COLO_DYNAMAX_FX_MOVE_CAM_CLEAR", 1.1f);
                        const f32 hgt = who ? th : hnow;
                        for (int it = 0; it < 40; it++) {
                            const f32 dx = eye[0] - c[0], dz = eye[2] - c[2];
                            if (dx * dx + dz * dz >= rad * rad || eye[1] > c[1] + hgt * 1.05f) break;
                            f32 b[3] = { eye[0] - at[0], eye[1] - at[1], eye[2] - at[2] };
                            const f32 n = (f32)sqrt((double)(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]));
                            if (n < 1e-3f) break;
                            for (int k = 0; k < 3; k++) eye[k] += b[k] / n * (rad * 0.1f);
                        }
                    }
                    if (dmh.on) {   /* the camera rule (the user and its target the subjects, at half their height; one
                                     * that Sword's poke_visible hides is no subject) */
                        f32 sub[2][3];
                        int ns = 0;
                        if (!dmh_vis[r].hidden[0]) { sub[ns][0] = feet[0]; sub[ns][1] = feet[1] + 0.5f * hnow; sub[ns][2] = feet[2]; ns++; }
                        if (!dmh_vis[r].hidden[1]) { sub[ns][0] = tf[0]; sub[ns][1] = tf[1] + 0.5f * th; sub[ns][2] = tf[2]; ns++; }
                        if (!ns) { sub[0][0] = 0.5f * (feet[0] + tf[0]); sub[0][1] = feet[1]; sub[0][2] = 0.5f * (feet[2] + tf[2]); ns = -1; }
                        gmm_nbody = 0;
                        for (int who = 0; who < 2; who++) {
                            if (dmh_vis[r].hidden[who]) continue;
                            const f32* c = who ? tf : feet;
                            gmm_body[gmm_nbody][0] = c[0]; gmm_body[gmm_nbody][1] = c[1]; gmm_body[gmm_nbody][2] = c[2];
                            gmm_body[gmm_nbody][3] = (who ? 1.0f * th : (x->reach > 1.0f ? x->reach : 0.4f * hnow)) * dxh_env("COLO_DYNAMAX_FX_MOVE_CAM_CLEAR", 1.1f);   /* (the target as XD draws it: wider than its joints) */
                            gmm_body[gmm_nbody][4] = (who ? 1.3f * th : hnow * 1.05f);
                            gmm_nbody++;
                        }
                        gmm_cam_rule(r, f, eye, at, fov, (const f32 (*)[3])sub, ns, feet[1] < tf[1] ? feet[1] : tf[1]);
                        gmm_nbody = 0;
                    }
                    }
                    if (!x->cam && !dmh.on) dxh_hud(0);   /* (Sword keeps the HP windows through a Max Move's shots) */
                    if ((f % 30) == 0 && dxh_rw(r, DX_W_DBG_N))
                        G8D_LOG("gen8: dynamax fx: move frame %d: busiest set %u: %u particles at (%.1f %.1f %.1f) size %.3f; drawn %u seen, %u x 16 vertices\n", f,
                                dxh_rw(r, DX_W_DBG_SET), dxh_rw(r, DX_W_DBG_N), (double)dxh_rf(r, DX_W_DBG_P), (double)dxh_rf(r, DX_W_DBG_P + 1),
                                (double)dxh_rf(r, DX_W_DBG_P + 2), (double)dxh_rf(r, DX_W_DBG_S), dxh_rw(r, DX_W_DBG_DRAWN) >> 16, dxh_rw(r, DX_W_DBG_DRAWN) & 0xFFFF);
#if !COLO_XD
                    x->previous_held = x->shot_track.accent && x->cam && dxh_rw(r, DX_W_CAM_ON) == 1;
                    if (x->previous_held)
                        for (int k = 0; k < 3; k++) x->previous_eye[k] = dxh_rf(r, DX_W_CAM_EYE + k);
#endif
                    dxh_v(r, DX_W_CAM_EYE, eye); dxh_v(r, DX_W_CAM_AT, at); dxh_f(r, DX_W_CAM_FOV, fov);
                    dxh_w(r, DX_W_CAM_ON, 1);
                    if (!x->cam || (f % 60) == 0)
                        G8D_LOG("gen8: dynamax fx: move frame %d: %s camera (%.1f %.1f %.1f) -> (%.1f %.1f %.1f) fov %.1f; user (%.1f %.1f %.1f) target (%.1f %.1f %.1f)\n",
                                f, plan ? "directed" : "Sword's", (double)eye[0], (double)eye[1], (double)eye[2], (double)at[0], (double)at[1], (double)at[2], (double)fov,
                                (double)feet[0], (double)feet[1], (double)feet[2], (double)tf[0], (double)tf[1], (double)tf[2]);
                    x->cam = 1;
                }
            }
        }
        dxh_w(r, DX_W_HIDE, 0);
        /* the entrance's camera: Sword's shots, until the battle's again */
        /* Hold the borrowed lens until XD's recall or faint takes
           ownership. Releasing it two ticks early paired the battle
           lens with the outgoing shot for a single, much tighter draw. */
        const s32 cam_end = x->mode == 1 ? dxh_cam_end() :
            x->down == 2 ? (xdmax_polish() ? G8C_SW_HAND_F : G8C_SW_CAM_END_F) :
            x->down ? (xdmax_polish() ? G8C_DHAND_F : G8C_DCAM_END_F) :
            x->m->ret_on ? G8C_REND_F : 0;
        if (x->shots && f < cam_end) {
            f32 eye[3], at[3], fov;
            const int trainer_shot = x->mode == 1 && xdmax_track(dxh_model_of_seq(tseq),model,f,ot,feet,ex,x->ez,x->h_full,eye,at,&fov);
            /* Also cover a late trainer binding or an XD visibility refresh.
             * The native form swap and reveal still own ticks 96 and 502. */
            if (trainer_shot && f < G8C_FHIDE) dxh_recall_for_throw(seq, f);
            if (trainer_shot) xdmax_growth(r, x->out, model, f);
            if (x->mode == 1 && f < G8C_FHIDE) dc_remember(x->out, model);
            if (trainer_shot && xdmax_polish() && f >= 849 && !x->m->swapped && !dc_on()) {
                /* These broad groups have more width than height. The
                   original hero camera starts above the lead face. Keep
                   the same bearing and settle on that face below the ears. */
                const u32 species = g6m_national(x->out);
                const int family = species == 924 || species == 925;
                if (family || species == 693) {
                    const float early = 1.f - xdmax_ramp(f, 849, 953);
                    const float near = family ? 1.f - xdmax_ramp(f, 866, 879) : 0.f;
                    const float dolly = family ? 1.18f + .35f * early + .58f * near : 1.f + .40f * early;
                    const float d = hypotf(feet[0] - eye[0], feet[2] - eye[2]) * dolly;
                    const float aim = hypotf(at[0] - eye[0], at[2] - eye[2]);
                    const float target = feet[1] + xdm.full * (family ? .47f - .06f * near : .60f);
                    for (int k = 0; k <= 2; k += 2) {
                        const float off = (eye[k] - feet[k]) * (dolly - 1.f);
                        eye[k] += off; at[k] += off;
                    }
                    at[1] = eye[1] + (target - eye[1]) * aim / fmaxf(1.f, d);
                    fov *= 1.085f;
                    if (species == 693) xdmax_agate(feet, eye, at, NULL);
                }
            }
            if (trainer_shot && xdmax_polish() && f >= 620 && x->m->swapped && xdm.full > 1.f) {
                /* The ball track is calibrated to the original body, but
                   the swapped form can be much taller. Keep the top of the
                   new silhouette inside the final low shot. Use the height
                   recorded at swap so an idle motion cannot pump the lens. */
                const float h = x->m->h * x->m->k;
                const float extra = fminf(1.f, fmaxf(0.f, (h / xdm.full - 1.08f) * 2.25f));
                fov *= 1.f + .095f * extra * xdmax_ramp(f, 620, 680);
                if (f >= 849 && !xdmax_arrival(g6m_national(x->out), x->m->k, feet, ex, x->ez, eye, at, &fov) && extra > 0.f) {
                    const float distance = hypotf(feet[0] - eye[0], feet[2] - eye[2]);
                    const float aim = hypotf(at[0] - eye[0], at[2] - eye[2]);
                    const float high = atan2f(feet[1] + h * 1.06f - eye[1], distance) - .325f * fov * .017453293f;
                    const float lift = eye[1] + aim * tanf(fminf(high, 1.30f)) - at[1];
                    if (lift > 0.f) at[1] += extra * lift;
                    /* Cinderace stands on the fireball with crossed arms.
                       Rise above the elbows, holding the same point on
                       the giant as the original shot pulls back. */
                    if (g6m_national(x->out) == 815) {
                        const float rise = h * (.305f + .065f * xdmax_ramp(f, 849, 935));
                        eye[1] += rise;
                        at[1] += rise * (1.f - aim / fmaxf(distance, 1.f));
                    }
                }
            }
            if (trainer_shot && xdmax_polish()) dc_entrance(model, x->m->k, f, feet, eye, at, &fov);
            if (trainer_shot || dxh_camera_at(x, f, eye, at, &fov, ot, feet)) {
                if (x->mode == 2) {
                    float center = feet[1] + .5f * (hnow > 1.f ? hnow : 10.f);
                    if (xdmax_polish()) {
                        center = xdmax_return(x, f, feet, eye, at, &fov);
                        gmm_keep_drawn(r, x->out, 0);
                    }
                    const f32 sub[1][3] = { { feet[0], center, feet[2] } };
                    if (dmh.on) gmm_cam_rule(r, f, eye, at, fov, sub, 1, feet[1]);
                }
                dxh_v(r, DX_W_CAM_EYE, eye); dxh_v(r, DX_W_CAM_AT, at); dxh_f(r, DX_W_CAM_FOV, fov);
                dxh_w(r, DX_W_CAM_ON, 1);
                if (!x->cam) G8D_LOG("gen8: dynamax fx: Sword's camera from frame %d: eye (%.1f %.1f %.1f) at (%.1f %.1f %.1f) fov %.1f\n", f,
                                     (double)eye[0], (double)eye[1], (double)eye[2], (double)at[0], (double)at[1], (double)at[2], (double)fov);
                x->cam = 1;
                cam_wanted = 1;
                if (x->mode == 1) dxh_hud(0);   /* (a faint's: XD's own faint check has closed them; it opens the faller's) */
                if ((f % 60) == 0)
                    G8D_LOG("gen8: dynamax fx: frame %d: camera (%.1f %.1f %.1f) -> (%.1f %.1f %.1f) fov %.1f; trainer (%.1f %.1f %.1f) giant (%.1f %.1f %.1f) %.1f high; %u particles\n",
                            f, (double)eye[0], (double)eye[1], (double)eye[2], (double)at[0], (double)at[1], (double)at[2], (double)fov,
                            (double)ot[0], (double)ot[1], (double)ot[2], (double)feet[0], (double)feet[1], (double)feet[2], (double)hnow,
                            dxh_rw(r, DX_W_LIVE));
            }
            if ((f % 30) == 0 && dxh_rw(r, DX_W_DBG_N))
                G8D_LOG("gen8: dynamax fx: frame %d: busiest set %u: %u particles at (%.1f %.1f %.1f) size %.3f; eye (%.1f %.1f %.1f); drawn %u seen, %u x 16 vertices\n", f,
                        dxh_rw(r, DX_W_DBG_SET), dxh_rw(r, DX_W_DBG_N), (double)dxh_rf(r, DX_W_DBG_P), (double)dxh_rf(r, DX_W_DBG_P + 1),
                        (double)dxh_rf(r, DX_W_DBG_P + 2), (double)dxh_rf(r, DX_W_DBG_S), (double)eye[0], (double)eye[1], (double)eye[2],
                        dxh_rw(r, DX_W_DBG_DRAWN) >> 16, dxh_rw(r, DX_W_DBG_DRAWN) & 0xFFFF);
            if (x->cam) dxh_others(seq, x->mode == 2 ? 0 : tseq, 0);   /* the subject alone while the shot is active */
        } else if (x->cam && (x->mode == 1 || x->mode == 2)) {
            dxh_w(r, DX_W_CAM_ON, 2); x->cam = 0;
            dxh_others(0, 0, 1);
            if (x->mode == 1) { dxh_hud(1); dxh_trainer_stand_aside(slot); }
            G8D_LOG("gen8: dynamax fx: the battle's camera again at frame %d\n", f);
        }
    }
    (void)cam_wanted;
    /* The final attack may have been the last active run. Consume the camera
     * release on this tick so XD recovers its normal lens and camera updates. */
    const int auras = dxa_update(steps);
    if (!any && !release_attack && !auras) return;
    cmfx_hold();
    colo_dmxfx_camera();
    if (!any && !auras) return;
    colo_dmxfx_step(steps);
}
/* the battle ends, or the run's Pokemon goes: every run stops at once, every borrowed byte back */
static void dxh_reset(void)
{
    mvfx_reset();
    cmfx_reset();
    xdmax_fade_tick(1);
    xdm.active=0; xdm.root=0;
    for (int r = 0; r < DX_RUNS; r++) {
        if (!dxr[r].on) continue;
        if (dxr[r].cam) dxh_w(r, DX_W_CAM_ON, 2);
        dxr[r].attack_hud = 0;   /* battle teardown owns the menus now */
        dxh_w(r, DX_W_ON, 0);
        dxh_free(r);
    }
    dxa_reset();
    if (dxh.stage) { colo_dmxfx_camera(); colo_dmxfx_step(0); }
    memset(&dc_near, 0, sizeof dc_near);
    dxh_others(0, 0, 1);
    dxh_hud_closed = 0;   /* (the battle's end closes them its own way) */
    for (int s = 0; s < SLOTS; s++) if (dxt[s].hidden) dxh_trainer_back(s);
    memset(dxb, 0, sizeof dxb);
    for (int s = 0; s < SLOTS; s++) dxt[s].moved = 0;
    if (dxh.loads) G8D_LOG("gen8: dynamax fx: %u keys loaded, %u at half size, %u refused; the heap's least free %u bytes\n", dxh.loads,
                           dxh.fallbacks, dxh.refused, dxh.least_free);
}
static int dxh_playing_entrance(G8DMon* m)
{
    for (int r = 0; r < DX_RUNS; r++) if (dxr[r].on && dxr[r].m == m && dxr[r].mode == 1) return 1;
    return 0;
}
static int dxh_playing_move(G8DMon* m)
{
    for (int r = 0; r < DX_RUNS; r++) if (dxr[r].on && dxr[r].m == m && dxr[r].mode == 3) return 1;
    return 0;
}
/* the shots of its move are still to come or on (closing 2: its camera went, only its last effects still play) */
static int dxh_move_shots(G8DMon* m)
{
    for (int r = 0; r < DX_RUNS; r++) if (dxr[r].on && dxr[r].m == m && dxr[r].mode == 3 && dxr[r].closing != 2) return 1;
    return 0;
}
static int dxh_have_keys(void) { return dxh.f && dxh.stage; }
#else
static int dxh_playing_move(G8DMon* m) { (void)m; return 0; }
static int dxh_have_keys(void) { return 0; }
static void dxh_update(u32 steps) { (void)steps; }
static void dxh_reset(void) {}
static int dxh_playing_entrance(G8DMon* m) { (void)m; return 0; }
static int dxh_start(G8DMon* m, const char* key, int mode, gptr tgt) { (void)m; (void)key; (void)mode; (void)tgt; return -1; }
static void dxh_stop(G8DMon* m, int mode) { (void)m; (void)mode; }
static int dxh_slot(G8DMon* m) { (void)m; return -1; }
static f32 dxh_env(const char* name, f32 def) { (void)name; return def; }
static void dxh_trainer_back(int slot) { (void)slot; }
#endif
