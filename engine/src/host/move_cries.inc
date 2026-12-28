/* The cries that belong to moves (COLO_MOVES_FX_CRIES=0: none).
 *
 * Sword's battle scripts play a Pokemon's own cry by a command of its own (c179, c180: the side, the variant), at a tick of
 * the move. Such a cry is in no mix of the pack, so it is played here, at that tick of the run: the sound that the game's
 * script command WS_VOICE would take (fightOutPokemonGetVoiceSndId), so the Pokemon as it stands in the battle; a
 * transformed one, one in disguise and a roster pack's all cry as they would when they come in.
 *
 * This is every such command in the scripts of the Sword rows, older moves and newer ones. Moves that only sound like a
 * voice (Snarl, Boomburst, Clanging Scales, Parting Shot ...) have a recording of their own in their mix. */
typedef struct { u16 nat, tick; u8 who; } MvCry;   /* who: 0 the user, 1 the target */
static const MvCry mvcry_of[] = {
    { 45, 47, 0 },                      /* Growl */
    { 46, 49, 0 },                      /* Roar */
    { 269, 108, 1 },                    /* Taunt: the one that is provoked */
    { 304, 27, 0 },                     /* Hyper Voice */
    { 336, 32, 0 },                     /* Howl */
    { 568, 33, 0 }, { 568, 90, 1 },     /* Noble Roar: the user, then the one it frightens */
};
enum { MVCRY_COUNT = sizeof mvcry_of / sizeof mvcry_of[0] };
static struct { u32 done, heard; } mvcry;   /* of this run: which have come up; the tick a cry was heard last (+ 1) */
static void mvcry_new(void) { mvcry.done = 0; }
/* each tick of a run. One that is due while another cry sounds waits until that one has sounded out */
static void mvcry_step(s32 f)
{
    extern s32 fightOutPokemonGetVoiceSndId(gptr out);
    static int on = -1;
    if (on < 0) on = !dmh_off("COLO_MOVES_FX_CRIES");
    const u32 now = g8d_now() + 1;
    if (g6m_cry_sounding) mvcry.heard = now;
    if (!on || mv.source != 1 || (mvcry.heard && now - mvcry.heard < 3)) return;   /* (the flag falls for a moment each 5 ms) */
    for (u32 i = 0; i < MVCRY_COUNT; i++) {
        const MvCry* c = mvcry_of + i;
        if (c->nat != mv.nat || f < c->tick || mvcry.done & 1u << i) continue;
        mvcry.done |= 1u << i;
        const gptr out = c->who ? mv.tgt : mv.user;
        const u32 sound = out ? (u16)fightOutPokemonGetVoiceSndId(out) : 0;
        const int begun = out ? colo_cry_soon_sound(sound, 0xFF, 0) : 0;   /* (never waits here: host/cry_soon.inc) */
        if (mvfx_log()) colo_log("moves cries: move-%u: %s %08x cries at tick %d (script %u), sound %u, retrace %u%s\n", mv.nat, c->who ? "target" : "user", out, f, c->tick, sound, now - 1, begun ? "" : ", when it can");
        return;
    }
}
