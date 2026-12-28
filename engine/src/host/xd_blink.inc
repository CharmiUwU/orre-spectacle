/* The eyes of a converted trainer (COLO_TRAINER_LIST, host/xd/harness.inc).
 * Its face is one picture that holds sixteen, four by four: the same face with other eyes and brows. The model shows the first; half shut and shut eyes, a resolute
 * look, laughing, troubled and startled eyes, looks aside and down and a few more lie beside it. A table next to its battle file (eyes.bin, made by builders/masters-faces) says
 * which display objects are the face and which cells are right for this one: twelve, then whose motions the body has and which of the cells have shut eyes; one of version 1 has
 * the first five alone. Eyes that are always shut, a mask and dark glasses have none, and a trainer without a table is drawn as before.
 * It blinks every two to six seconds, now and then twice: three ticks half shut, two shut, four half shut. When to do so comes from a stream of chance of its own (HSD_Rand's
 * numbers on a seed of its own for each side), so neither the battle's numbers nor those of its cameras are moved on by it, and a battle played again blinks at the same ticks.
 * It looks resolute from the moment it moves (a command, a throw, a dance) until it has stood still for a second and blinks again, and once one side has nobody left who can
 * fight the winner is glad and the other one troubled, where the sheet has such a face; one face goes over into the other behind shut eyes, never in plain sight. Which look it is
 * in all the moments a mouth moves in, and what the eyes do in one of its clips, xd_mouth.inc says; these are the two it has without that.
 * As with a sleeper's eyes (host/sleep_eyes.inc) the picture is slid for one draw and put back after it: the model itself, and whatever else reads it, stays as its file has it.
 * COLO_TRAINER_BLINK=0: off. COLO_TRAINER_FACES=0: blinks alone. COLO_TRAINER_BLINK_LOG=1: each blink and each change of face. */
enum { BLK_TRAINERS = 4, BLK_FACES = 4, BLK_CLOSE = 3, BLK_SHUT = 2, BLK_OPEN = 4, BLK_BRIEF = 4, BLK_PAUSE = 5, BLK_SOON = 120, BLK_LATE = 360, BLK_HOLD = 60, BLK_AFTER = 20 };
enum { BLK_HALF_CELL, BLK_SHUT_CELL, BLK_FIRM, BLK_GLAD, BLK_SAD, BLK_WIDE, BLK_LEFT, BLK_RIGHT, BLK_DOWN, BLK_WINK, BLK_ANGRY, BLK_SOFT, BLK_CELLS, BLK_CALM, BLK_FIRST = 5 };      /* (a table of version 1 has the first five) */
static struct BlkTrainer {
    gptr seq, model, root;
    int side, parts, faces, face[BLK_FACES], meshes[BLK_FACES], cell[BLK_CELLS], girl, shut;      /* the table: how many display objects, which are the face, of how many meshes each; the cells; whose motions the body has (1: the girl's); which cells have shut eyes (a bit each) */
    u32 seed, seen, next, begun;
    u8 table, blinks, again, over, look, want, brief;                                  /* (a blink runs; another one follows it; it is past its first half; the face it has, and the one it goes to; a short blink) */
} blk[BLK_TRAINERS];
typedef struct { int n; gptr at[BLK_FACES]; u32 was[BLK_FACES][2]; } BlkSave;
static u32 blk_tick, blk_picture;
static int blk_known;

static int blk_switch(int which)
{
    static int on[3] = { -1, -1, -1 };
    if (on[which] < 0) { static const char *const name[3] = { "COLO_TRAINER_BLINK", "COLO_TRAINER_FACES", "COLO_TRAINER_BLINK_LOG" }; const char *e = getenv(name[which]); on[which] = e && *e ? *e != '0' : which < 2; }
    return on[which];
}
static u32 blk_chance(struct BlkTrainer *t) { t->seed = t->seed * 214013u + 2531011u; return t->seed >> 16; }
static void blk_wait(struct BlkTrainer *t, u32 now) { t->next = now + BLK_SOON + blk_chance(t) * (BLK_LATE - BLK_SOON) / 0x10000u; }
/* the table of a side's trainer: 1 when there is one and it is whole */
static int blk_load(struct BlkTrainer *t)
{
    extern const char *colo_xd_trainer_file(int side);
    char path[1200], magic[4];
    s32 h[4];
    const char *file = colo_xd_trainer_file(t->side), *slash = file ? strrchr(file, '/') : NULL;
    if (!slash || snprintf(path, sizeof path, "%.*s/eyes.bin", (int)(slash - file), file) >= (int)sizeof path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "MEYE", 4) && fread(h, 4, 4, f) == 4 && (h[0] == 1 || h[0] == 2) && h[2] > 0 && h[2] < 256 && h[3] > 0 && h[3] <= BLK_FACES;
    const size_t cells = ok && h[0] == 1 ? BLK_FIRST : BLK_CELLS;
    t->parts = ok ? h[2] : 0; t->faces = ok ? h[3] : 0;
    for (int i = 0; ok && i < t->faces; i++) ok = fread(h, 4, 2, f) == 2 && (t->face[i] = h[0]) >= 0 && h[0] < t->parts && (t->meshes[i] = h[1]) > 0;
    for (size_t i = cells; i < BLK_CELLS; i++) t->cell[i] = -1;
    t->girl = t->shut = 0;
    ok = ok && fread(t->cell, 4, cells, f) == cells && (cells == BLK_FIRST || (fread(&t->girl, 4, 1, f) == 1 && fread(&t->shut, 4, 1, f) == 1)) && fgetc(f) == EOF;
    for (int i = 0; ok && i < BLK_CELLS; i++) ok = t->cell[i] >= -1 && t->cell[i] < 16;
    fclose(f);
    t->seed = 0x9e3779b9u * (u32)(t->side + 1);
    for (const char *c = file; *c; c++) t->seed = (t->seed ^ (u8)*c) * 16777619u;
    if (!ok || blk_switch(2)) colo_log("trainer's eyes: side %d, %s%s\n", t->side, path, ok ? "" : " is damaged");
    return ok;
}
/* the pictures of the face in the model as it is now; 0: it is not the one the table was made for */
static int blk_pictures(const struct BlkTrainer *t, gptr *at)
{
    gptr j = t->root;
    int n = 0, found = 0;
    for (int i = 0; i < 4 && slp_in(j, 0x88) && !rd32(j + 0x18); i++) j = rd32(j + 0x10);      /* (all of it hangs on one joint, under the root) */
    if (!slp_in(j, 0x88) || (rd32(j + 0x14) & (1u << 5 | 1u << 14))) return 0;
    for (gptr d = rd32(j + 0x18); d; d = rd32(d + 4), n++) {
        if (n >= t->parts || !slp_in(d, 0x18)) return 0;
        for (int i = 0; i < t->faces; i++) {
            if (t->face[i] != n) continue;
            int meshes = 0;
            for (gptr p = rd32(d + 0xc); slp_in(p, 0x18) && meshes < 1024; p = rd32(p + 4)) meshes++;
            const gptr m = rd32(d + 8), o = slp_in(m, 0x1c) ? rd32(m + 8) : 0;
            if (meshes != t->meshes[i] || !slp_in(o, 0x54)) return 0;
            at[found++] = o;
        }
    }
    return n == t->parts && found == t->faces;
}
#include "xd_mouth.inc"
/* the face it should have now */
static int blk_wanted(const struct BlkTrainer *t)
{
    extern int colo_online_decided(void);
    if (!blk_switch(1)) return BLK_CALM;
    const int acts = rd8(t->seq + 0x52) || (xdm.active && xdm.root == t->root && xdm.frame < 450) || (zdance_bound && zdance_bound == GSmodelGetBound(t->model));
    if (mth_on()) return mth_look(t, acts);
    const int won = colo_online_decided(), look = won >= 0 ? (won == t->side ? BLK_GLAD : BLK_SAD) : acts ? BLK_FIRM : BLK_CALM;
    return look != BLK_CALM && t->cell[look] < 0 ? BLK_CALM : look;
}
static void blk_step(struct BlkTrainer *t, u32 now)
{
    static const char *const name[] = { "", "", "resolute", "glad", "troubled", "startled", "left", "right", "down", "with a wink", "angry", "soft", "", "calm" };
    const int first = !t->next || now - t->seen > 60u, want = blk_wanted(t), lids = t->cell[BLK_HALF_CELL] >= 0 && t->cell[BLK_SHUT_CELL] >= 0, told = mth_eyes(t);
    t->seen = now;
    if (first) { t->blinks = t->again = 0; t->look = t->want = (u8)want; blk_wait(t, now); }
    if (want != t->want) {
        const int aside = t->want >= BLK_LEFT && t->want <= BLK_DOWN;
        t->want = (u8)want;
        if (blk_switch(2)) colo_log("trainer's eyes: tick %u, side %d looks %s\n", now, t->side, name[want]);
        if (!lids) t->look = t->want;
        else if (told > 1 || mth_calls(t) == 2) { t->look = t->want; t->blinks = t->again = 0; t->next = now + BLK_HOLD; }      /* (behind the eyes a clip gives them, or behind the cut to them) */
        else if (want == BLK_CALM && !aside) { if (!t->blinks && (s32)(now + BLK_HOLD - t->next) > 0) t->next = now + BLK_HOLD; }      /* (the next blink of its own takes it) */
        else if (!t->blinks || t->over) { t->blinks = 1; t->again = t->over = t->brief = 0; t->begun = now; }
    }
    if (told && (s32)(now + BLK_AFTER - t->next) > 0) t->next = now + BLK_AFTER;            /* (the clip blinks for them) */
    if (lids && !t->blinks && (s32)(now - t->next) >= 0) {
        t->blinks = 1; t->over = 0; t->begun = now; t->again = !t->again && blk_chance(t) % 7u == 0;      /* (one in seven is followed by another) */
        t->brief = mth_on() && t->look == t->want && t->look != BLK_CALM && !(t->look >= BLK_LEFT && t->look <= BLK_DOWN);      /* (shut and half shut eyes have the first cell's brows: in another look they would jump) */
        if (blk_switch(2)) colo_log("trainer's eyes: tick %u, side %d blinks%s\n", now, t->side, t->again ? " twice" : "");
    }
    if (t->blinks) {
        const u32 at = now - t->begun;
        if (at >= BLK_CLOSE && !t->over) { t->over = 1; t->look = t->want; }
        if (at >= (t->brief ? BLK_BRIEF : BLK_CLOSE + BLK_SHUT + BLK_OPEN)) { t->blinks = 0; if (t->again) t->next = now + BLK_PAUSE; else blk_wait(t, now); }
    }
}
/* which cell is seen now, or -1: the one the file shows */
static int blk_cell(const struct BlkTrainer *t)
{
    const u32 at = blk_tick - t->begun;
    const int told = mth_cell(t);
    if (told >= 0) return told;
    if (t->blinks) return t->cell[t->brief || (at >= BLK_CLOSE && at < BLK_CLOSE + BLK_SHUT) ? BLK_SHUT_CELL : BLK_HALF_CELL];
    return t->look == BLK_CALM ? -1 : t->cell[t->look];
}
/* the trainers on the field, once a picture */
static void blk_trainers(void)
{
    const u32 now = g8d_now(), picture = GXPC_FrameCount();
    if (blk_known && blk_tick == now && blk_picture == picture) return;
    blk_tick = now; blk_picture = picture; blk_known = 1;
    if (mth_on()) mth_field(now);
    for (int r = 0; r < BLK_TRAINERS; r++) {
        struct BlkTrainer *t = &blk[r];
        const gptr seq = rd32(0x80478170u + 16 * r), model = dxh_model_of_seq(seq), root = model ? rd32(model + ((rd32(model) & 0x80u) ? 0x14 : 0xc)) : 0;
        const u32 side = seq ? rd16(seq + 4) - 0x100u : 2u;                                    /* (a side's own model: LOOK_MODEL, host/xd/online.c) */
        if (!root || side > 1u) { memset(t, 0, sizeof *t); continue; }
        if (t->seq != seq || t->model != model || t->root != root || t->side != (int)side) {
            memset(t, 0, sizeof *t);
            t->seq = seq; t->model = model; t->root = root; t->side = (int)side; t->table = (u8)blk_load(t); t->seed += now; mth_load(&mth[r], t->side);
        }
        if (mth_on()) mth_step(&mth[r], t, now);
        if (t->table) blk_step(t, now);
    }
}
/* 1: this tree is a trainer that shows another cell than the first, and `save` holds what was there (blk_end puts it back) */
static int blk_begin(gptr root, BlkSave *save)
{
    if (!root || (!blk_switch(0) && !mth_switch(0))) return 0;
    if (!g4_in_battle) { if (blk_known) { memset(blk, 0, sizeof blk); blk_known = 0; } mth_begins = 1; return 0; }
    blk_trainers();
    if (!blk_switch(0)) return 0;
    for (int r = 0; r < BLK_TRAINERS; r++) {
        const struct BlkTrainer *t = &blk[r];
        const int cell = t->table && t->root == root ? blk_cell(t) : -1;
        if (cell <= 0 || !blk_pictures(t, save->at)) continue;
        save->n = t->faces;
        for (int i = 0; i < save->n; i++) {
            const gptr o = save->at[i];
            for (int k = 0; k < 2; k++) { save->was[i][k] = rd32(o + 0x34 + 4 * k); wrf32(o + 0x34 + 4 * k, rdf32(o + 0x34 + 4 * k) - .25f * (f32)(k ? cell >> 2 : cell & 3)); }      /* (the place is taken off the points' own) */
            wr32(o + 0x4c, rd32(o + 0x4c) | 0x80000000u);                                     /* (its matrix is made anew) */
        }
        return 1;
    }
    return 0;
}
static void blk_end(const BlkSave *save)
{
    for (int i = 0; i < save->n; i++) {
        for (int k = 0; k < 2; k++) wr32(save->at[i] + 0x34 + 4 * k, save->was[i][k]);
        wr32(save->at[i] + 0x4c, rd32(save->at[i] + 0x4c) | 0x80000000u);
    }
}
