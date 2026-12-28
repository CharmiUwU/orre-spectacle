/* XD: the memory of a shadow's picture.
 *
 * XD draws a model's shadow into a corner of the frame and copies it into a picture (HSD_ShadowCopyTex) that it takes from the
 * game's heap when a model needs one (HSD_ShadowSetSize) and gives back in the first frame no model does (modelShadowRender),
 * after waiting for the GPU: on the console the copy is in memory by then, and nothing is written there any more.
 *
 * Here the renderer stores a copy in memory up to two frames later (gx_render.cpp, PendingWriteBack). It leaves it out if the bytes
 * there are no longer those from before the copy, because then somebody else has the memory. That did not work for a picture
 * that was drawn only once: its memory still held what the owner before it had left there, and when that owner was a file
 * which was then loaded again at the same place, the bytes were the same ones, and the shadow's picture was written over
 * the file. So the second faint after an Explosion crashed in _psDispParticlesSub (the file of a Pokemon's faint, again at the
 * place of the last one: the picture table of its particles was white, 0xFFFFFFFF).
 *
 * A running number in a new picture's memory, once in every 4 KB of it, makes its bytes unlike those of any owner before or
 * after it, also of one that takes only a part of it; the first copy overwrites it. The pictures of the layers (screen copies for
 * fades, blur, glow, distortion, refraction, menus: GSgfxLayer::EffectTextureCopy) are made, copied into and given back in the
 * same way and get theirs right before their first copy. COLO_SHADOW_MEMORY=0 leaves it out. */
#include "../colo.h"
#include <stdlib.h>

void colo_xd_shadow_picture_made(gptr picture, u32 size)
{
    static int on = -1;
    static u32 made;
    if (on < 0) { const char* e = getenv("COLO_SHADOW_MEMORY"); on = !(e && e[0] == '0'); }
    if (!on || size < 8) return;
    made++;
    for (u32 at = 0; at + 8 <= size; at += 0x1000) {
        wr32(picture + at, 0x5AD03A9Cu);
        wr32(picture + at + 4, made);
    }
}

/* COLO_SHADOW_UNSEEN=1: a shadow has the parts of a model that nobody sees, too, as before (HSD_DObjDisp, patches/series-xd/962) */
s32 colo_shadow_unseen(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_SHADOW_UNSEEN"); on = e && e[0] == '1'; }
    return on;
}
