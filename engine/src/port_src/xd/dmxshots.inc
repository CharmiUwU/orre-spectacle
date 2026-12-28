/* The source's own camera beside ours (part of dmxfx.c). Our shots frame other bodies with other lenses, and two kinds of
 * things in the effects are made for the script's:
 *  - what hangs on the camera (a frame of shadow, streaks round the picture, the two eyes of Spectral Thief) lies at a
 *    distance where it fills the script's picture: here as much nearer or farther as our lens is wider or longer;
 *  - what counts from the eye (the push of a bent picture, the fades near the lens, a glow that grows no more on the screen)
 *    counts centimetres of the script's shot: here by our distance from what we look at over the script's.
 * The table is dmxshotdata.inc, from the scripts' camera commands. */
typedef struct { s16 a, b; u16 dist, lens; u8 size, ease; } DxcRow;          /* cm (0: as before), tenths of a degree (0: not known) */
typedef struct { u32 key; u16 first, n; } DxcKey;
#include "dmxshotdata.inc"
static const DxcKey* dxc_key[DX_RUNS];
static const u8* dxc_name[DX_RUNS];
static s32 dxc_last[DX_RUNS];
extern void cameraGetTargetPos(f32* pos);
extern void cameraGetTargetOfs(f32* ofs);

static f32 dxc_tan(f32 degrees) { const f32 a = degrees * (DX_TAU / 720.0f); return dx_sin(a) / dx_cos(a); }
static void dxc_update(u32 ri, DxRun* run, u8* st, void* cobj)
{
    const u8* name = (const u8*)SW(st, DX_W_PLACE);
    const s32 f = (s32)run->frame - 1;
    const u32 size = SW(st, DX_W_TSIZE);
    f32 lens = 0.0f, dist = 0.0f, fov = 0.0f, aspect = 0.0f, at[3], off[3];
    u32 i;
    run->lens = 1.0f; run->shot = 0.0f; run->edge[0] = run->edge[1] = 0.0f;
    if (!name) return;
    if (dxc_name[ri] != name || f < dxc_last[ri]) {
        u32 h = 0x811C9DC5u, lo = 0, hi = sizeof dxc_keys / sizeof dxc_keys[0];
        for (i = 0; i < 32 && name[i]; i++) h = (h ^ name[i]) * 0x01000193u;
        while (lo < hi) {
            const u32 mid = (lo + hi) / 2;
            if (dxc_keys[mid].key < h) lo = mid + 1; else hi = mid;
        }
        dxc_name[ri] = name;
        dxc_key[ri] = lo < sizeof dxc_keys / sizeof dxc_keys[0] && dxc_keys[lo].key == h ? &dxc_keys[lo] : 0;
    }
    dxc_last[ri] = f;
    if (!dxc_key[ri]) return;
    for (i = 0; i < dxc_key[ri]->n; i++) {
        const DxcRow* r = &dxc_rows[dxc_key[ri]->first + i];
        f32 t;
        if (r->a > f) break;                              /* (sorted by their start) */
        if (r->size && r->size != size) continue;
        t = r->b > r->a && f < r->b ? dm_ease(r->ease, (f32)(f - r->a) / (f32)(r->b - r->a)) : 1.0f;
        if (r->lens) lens = lens > 0.0f ? lens + (0.1f * (f32)r->lens - lens) * t : 0.1f * (f32)r->lens;
        if (r->dist) dist = dist > 0.0f ? dist + ((f32)r->dist - dist) * t : (f32)r->dist;
    }
    HSD_CObjGetPerspective(cobj, &fov, &aspect);
    run->edge[1] = fov > 1.0f && fov < 170.0f ? dxc_tan(fov) : 0.0f; run->edge[0] = run->edge[1] * aspect;
    if (lens > 1.0f && fov > 1.0f && fov < 170.0f) run->lens = dxc_tan(lens) / dxc_tan(fov);
    if (dist > 1.0f && dx_is_move(st)) {                  /* (a Max Move: the host says it, DX_W_VUNIT) */
        cameraGetTargetPos(at); cameraGetTargetOfs(off);
        for (i = 0; i < 3; i++) at[i] += off[i] - run->campos[i];
        run->shot = dx_len(at) / dist;
        if (!(run->shot > 1e-4f && run->shot < 50.0f)) run->shot = 0.0f;
    }
}
