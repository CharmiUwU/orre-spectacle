/* XD: where the ball's light stands as a beaten Pokemon goes back into it.
 *
 * The *_downin sequence of all twelve balls hangs its light (discs on the floor, a pillar, a glow; its sparks hang on the light)
 * on the joint `origin` of the faint's section, with its place and its turn. On XD's own models that joint is the root of the
 * model, which no motion moves: the light lies on the floor, upright. The recall and the send-out (*_in, *_out) hang the same
 * kind of light there, by its place alone.
 *
 * On a pack's model it is the bone Origin under that root, which the newer games' faints lay down with the body, sink or
 * lift: a third of the looks had the light standing on its edge, the floor cut into a lit and a dark half, or no disc at all.
 *
 * So a light whose joint is not the root stays where it is while that bone lies still on the floor. If it does not, the light
 * stands upright, turned as the Pokemon is, on the floor under the middle of the lying body, and the body shrinks into the
 * light's middle: XD shrinks it about the model's own place, from which such a fall can end a body's length away.
 *
 * Of the bodies that fly or float (a fifth of the looks, Ho-Oh's by 16 units) that bone hovers with them: at the recall and
 * the send-out the disc hung in the air, seen on edge at the horizon or, from below, not at all. It lies on the floor under them.
 * COLO_FAINT_LIGHT_UPRIGHT=0: by the joint, as before. COLO_FAINT_LIGHT_LOG=1: where each one stands.
 *
 * And while these sequences play, the floor hides what of the Pokemon lies under it (colo_sequence_keeps_depth). COLO_BALL_LIGHT_DEPTH=0: not.
 * Of the light it hides nothing: the cards' soft ends lie under it, and the beam back to the trainer ended in a hard line on the ground. What
 * the arena hides of them is drawn on it before all that stands there (patches/series-xd/953-xd-ball-light-floor.patch).
 * COLO_BALL_LIGHT_FLOOR=0: not. */
#include "../colo.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
extern u32 colo_retrace_count(void);
extern int colo_model_box(gptr model, f32* lo, f32* hi);   /* host/xd/modelhull.inc: its real vertices as they stand */
extern u32 itemBallDB_GetDowninWzxDataId(u16 ball);
extern u32 itemBallDB_GetInWzxDataId(u16 ball);
extern u32 itemBallDB_GetOutWzxDataId(u16 ball);

enum { LIGHTS = 8, TOGETHER = 30 };   /* (a light and the hanging of its Pokemon start within a retrace or two, in either order) */
static struct { gptr model; f32 to[3]; u32 since; u8 placed, hung; } lights[LIGHTS];

static int option(const char* name, int unset) { const char* e = getenv(name); return e && *e ? atoi(e) : unset; }
static int logs(void) { static int on = -1; if (on < 0) on = option("COLO_FAINT_LIGHT_LOG", 0); return on; }
static int downin(u32 waza)
{
    for (u32 i = 0; waza && i < 13; i++) if (itemBallDB_GetDowninWzxDataId((u16)i) == waza) return 1;
    return 0;
}
static int in_or_out(u32 waza)
{
    for (u32 i = 0; waza && i < 13; i++) if (itemBallDB_GetInWzxDataId((u16)i) == waza || itemBallDB_GetOutWzxDataId((u16)i) == waza) return 1;
    return 0;
}
static int row_of(gptr model, int make)
{
    int old = 0;
    for (int i = 0; i < LIGHTS; i++) {
        if (lights[i].model == model) return i;
        if (lights[i].since < lights[old].since) old = i;
    }
    if (!make) return -1;
    lights[old].model = model; lights[old].placed = lights[old].hung = 0; lights[old].since = colo_retrace_count();
    return old;
}

/* ModelEntry::Start, a part of sequence `waza` that hangs on a joint of `model` which is not its root: the joint is at `at`,
 * turned `turn`; `pos`: the model's place. 1: the light stands at `pos` (written), turned as the model is */
u32 colo_faint_light(gptr model, u32 waza, gptr at, gptr turn, gptr pos)
{
    static int on = -1;
    if (on < 0) on = option("COLO_FAINT_LIGHT_UPRIGHT", 1);
    if (on && in_or_out(waza)) {
        const f32 over = rdf32(at + 4) - rdf32(pos + 4);
        const int floats = over > 0.4f || over < -0.05f;
        if (logs()) colo_log("faint light: %08x, sequence %x, retrace %u: recall or send-out, its joint is %.2f over the model's place (%.1f %.1f %.1f): %s\n",
                             model, waza, colo_retrace_count(), (double)over, (double)rdf32(pos), (double)rdf32(pos + 4), (double)rdf32(pos + 8), floats ? "on the floor under it" : "stays there");
        if (floats) { wrf32(pos, rdf32(at)); wrf32(pos + 8, rdf32(at + 8)); }
        return (u32)floats;
    }
    if (!on || !downin(waza)) return 0;
    f32 t[3], d[3], lo[3], hi[3], to[3];
    for (int k = 0; k < 3; k++) { t[k] = rdf32(turn + 4 * k); to[k] = rdf32(pos + 4 * k); d[k] = rdf32(at + 4 * k) - to[k]; }
    const f32 up = sinf(t[2]) * sinf(t[0]) * sinf(t[1]) + cosf(t[0]) * cosf(t[2]);   /* (how far up the light's own up would be) */
    const int still = up > 0.99998f && d[1] > -0.05f && d[1] < 0.4f && hypotf(d[0], d[2]) < 0.5f;
    const int boxed = !still && colo_model_box(model, lo, hi);
    if (!still) {
        to[0] = boxed ? 0.5f * (lo[0] + hi[0]) : to[0] + d[0];
        to[2] = boxed ? 0.5f * (lo[2] + hi[2]) : to[2] + d[2];
    }
    const int i = row_of(model, 1);
    memcpy(lights[i].to, to, sizeof to);
    lights[i].placed = (u8)!still; lights[i].since = colo_retrace_count();
    if (logs()) colo_log("faint light: %08x, sequence %x, retrace %u: by its joint it is tipped by %.1f, %.2f %.2f %.2f from the model's place: %s (%.1f %.1f)\n",
                         model, waza, colo_retrace_count(), (double)(acosf(fminf(1.0f, fmaxf(-1.0f, up))) * 57.29578f), (double)d[0], (double)d[1], (double)d[2],
                         still ? "stays there" : boxed ? "upright under the body" : "upright under the joint", (double)(to[0] - rdf32(pos)), (double)(to[2] - rdf32(pos + 8)));
    if (still) return 0;
    wrf32(pos, to[0]); wrf32(pos + 8, to[2]);
    return 1;
}
/* ModelEntry::Start: the model itself is hung on a part of sequence `waza`, which shrinks or grows it (the light starts a moment after) */
void colo_faint_light_hangs(gptr model, u32 waza)
{
    const int ours = downin(waza), i = row_of(model, ours);
    if (i < 0) return;
    if (!ours || colo_retrace_count() - lights[i].since > TOGETHER) lights[i].placed = 0;   /* (another one's, at the same address) */
    lights[i].hung = (u8)ours; lights[i].since = colo_retrace_count();
}
/* modelUpdateAttachments: the place of a model hung by place and size: it shrinks into the light's middle */
void colo_faint_light_into(gptr model, gptr pos, gptr scale)
{
    const int i = row_of(model, 0);
    if (i < 0 || !lights[i].placed || !lights[i].hung) return;
    const f32 k = 1.0f - fminf(1.0f, fmaxf(0.0f, rdf32(scale)));
    for (int q = 0; q < 3; q += 2) wrf32(pos + 4 * q, rdf32(pos + 4 * q) + k * (lights[i].to[q] - rdf32(pos + 4 * q)));
}
/* WazaSequence::Start (patches/series-xd/949-xd-ball-depth.patch), a sequence that puts its Pokemon on render layer 4: is it a ball's light
 * (send-out, recall, faint; 0xDB: a wild one's faint)? Then the layer keeps the depth, and the floor hides what lies under it */
u32 colo_sequence_keeps_depth(u32 waza, u32 kind, u32 flags)
{
    static int on = -1;
    if (on < 0) on = option("COLO_BALL_LIGHT_DEPTH", 1);
    const int ball = kind == 4 && (waza == 0xDB || downin(waza) || in_or_out(waza));
    if (logs()) colo_log("sequence %x, kind %u, flags %08x, retrace %u: its Pokemon is on layer 4%s\n", waza, kind, flags, colo_retrace_count(),
                         ball && on ? ", which keeps the depth" : "");
    return (u32)(ball && on);
}
/* The rest of the light, drawn on the floor (953): the parts that are marked for it as they start (ModelEntry::Start, those on layer 4) ... */
u32 colo_ball_light_on_floor(void)
{
    static int on = -1;
    if (on < 0) on = option("COLO_BALL_LIGHT_FLOOR", 1);
    return (u32)on;
}
u32 colo_ball_light_part(u32 waza, u32 kind)
{
    return kind == 4 && (waza == 0xDB || downin(waza) || in_or_out(waza));
}
/* ... with the depth test the other way round, only where they lie behind what has been drawn; and no depth written (baselib's state.cpp, psdisp.cpp) */
static u32 behind;
void colo_draw_behind(u32 on) { behind = on; }
u32 colo_drawing_behind(void) { return behind; }
