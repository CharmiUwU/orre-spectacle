/* Ultra Sun sequence 913. Loaded only when Battle Bond actually triggers.
 * The model and particle tables are relative to this single allocation, as
 * they are in the Megas' effect player. Texture addresses must name GS RAM.
 * Audio is cached separately, so the sampled release can ring out. */
extern void colo_gx_invalidate(gptr addr, u32 len);
static gptr g7ash_file;
static int g7ash_sound = -1, g7ash_revealed;
static gptr s7ash_change;
#if COLO_XD
extern gptr fightOutPokemon_GetSequencePtr(gptr out);
extern gptr GSmemAllocAlign(u32 size, u16 align);
extern void GSmemFree(gptr p);
extern u32 GSmemGetLargestFree(void);
extern void xd_ash_music_start(gptr out);

static void g7ash_reveal(gptr out)
{
    if (g7ash_revealed) return;
    g7ash_revealed = 1;
    xd_ash_music_start(out);
}

static int g7ash_open(gptr out)
{
    const char* path = getenv("COLO_ASH_EFFECT");
    const gptr seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (!path || !*path || !seq || rd32(seq + 8) != 1 || !rd32(seq + 0x94) || g7ash_file) return 0;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    enum { GAME_BYTES = 2072000, FILE_BYTES = 3213472 };
    gptr at = 0;
    if (fseek(f, 0, SEEK_END) || ftell(f) != FILE_BYTES || fseek(f, 0, SEEK_SET)) goto missing;
    if (GSmemGetLargestFree() < GAME_BYTES + 0x400000u) goto missing;
    at = GSmemAllocAlign(GAME_BYTES, 32);
    if (!at || fread(G(at), 1, GAME_BYTES, f) != GAME_BYTES) goto missing;
    /* This version's complete script/geometry block, including all offsets
     * and sound table entries. Reject a mismatched or damaged file before
     * it reaches the GPU. */
    u32 stamp = 2166136261u;
    const u8* src = G(at);
    for (u32 i = 0; i < GAME_BYTES; i++) stamp = (stamp ^ src[i]) * 16777619u;
    if (stamp != 0x4cc64d18u) goto missing;
    colo_gx_invalidate(at, GAME_BYTES);             /* (GX may still know this memory as a copy of the screen) */
    /* The wind material has five source constants. Its K5.a occupies the
     * unused GX K1.a after conversion. The source colour keys still target
     * K5. Retarget just those keys in our validated copy, preserving K1's
     * water colour and allowing its veil to rise and fall around the swap. */
    const gptr set = at + rd32(at + 0x1C);
    const gptr tl = at + rd32(set + 12);
    const gptr wind = at + rd32(tl + 4) + 32;
    const gptr keys = at + rd32(wind + 0x18);
    for (u32 i = 0; i < rd16(wind + 0x1C); i++) {
        const gptr key = keys + 24 * i;
        if (rd8(key+4) != 3 || rd8(key+5) != 5 || rd16(key+6)) continue;
        wr8(key+5, 1);
        wrf32(key+8, 0.f);
        wrf32(key+12, 182.f / 255.f);
        wrf32(key+16, 1.f);
        wrf32(key+20, .42f * rdf32(key+20));
    }
    if (g7ash_sound < 0) {
        if (g6m_nsnd + rd32(at + 0x28) > G6M_SOUNDS) goto missing;
        g7ash_sound = (int)g6m_nsnd;
        g6m_fx_sounds(at, f, GAME_BYTES, FILE_BYTES);
    }
    fclose(f);
    g7ash_file = at;
    colo_log("Battle Bond: script 913, effect 398 ticks, visual block %u, sound %d\n", GAME_BYTES, g7ash_sound);
    return 1;
missing:
    if (at) GSmemFree(at);
    fclose(f);
    colo_log("Battle Bond: scene unavailable, using the immediate transformation\n");
    return 0;
}
#endif
