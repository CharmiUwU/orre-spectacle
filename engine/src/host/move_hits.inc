/* The sound of a blow's damage (included by moves_fx.inc). COLO_MOVES_FX_HITS=0: none.
 *
 * XD's own move sequences hold the thud of the hit. Sword's scripts, Ultra Sun's and Scarlet's do not: there the battle itself
 * plays it as the HP bar begins to fall, one of three by the effectiveness (Sword's events Play_Ba_sys_hit_l, _m and _h in the
 * bank Battle_System_Flow: not very effective, normal, super effective), so a move played from them struck without one. The
 * three are in the sound file as hit-l, hit-m and hit-h, at Sword's own level.
 *
 * One place starts them: the HP bar of whom the move strikes begins to fall (WS_HP_DEC: colo_gen4_hp_set). It comes once for
 * each strike and each target, and never for a miss, a guard, an immune target or a substitute. Not for the damage of a turn's
 * end, recoil or a Pokemon that hits itself (theirs are the common effects), nor for Pain Split (the one status move that
 * lowers its target's HP), nor for a move that plays XD's own sequence. Future Sight and Doom Desire land at a turn's end and
 * are blows all the same (Sword's scripts move the HP bar for them as for any other).
 *
 * They have voices of their own beside the move's sound (port_src/xd/musyx_dsp.c): neither cuts the other, and quick strikes
 * ring on over each other, as every start does in Sword. */
enum { MVHIT_L, MVHIT_M, MVHIT_H, MVHIT_KINDS, MVHIT_VOICES = 6, MVHIT_ASKS = 8 };
static struct { u8 big; u32 landed, at[MVHIT_KINDS]; } mvhit;   /* (big: a Max Move or a Z-Move of ours plays) */
static struct { s16* pcm; u32 n; } mvhit_snd[MVHIT_KINDS];    /* (stereo, 32 kHz; read once, kept) */
static u8 mvhit_ask[MVHIT_ASKS];                              /* the kinds asked for; how many so far */
static u32 mvhit_asked;
static f32 mvhit_gain;
static s32 mvhit_buf[G8S_FRAME * 2];

static void mvhit_big(void) { mvhit.big = 1; }
static void mvhit_new_use(void) { mvhit.big = 0; }
static int mvhit_load(void)
{
    static const char* const key[MVHIT_KINDS] = { "hit-l", "hit-m", "hit-h" };
    static int tried, ok;
    if (tried) return ok;
    tried = 1;
    /* (Sword's own level, and the 8 dB that its moves have in the file) */
    mvhit_gain = dxh_env("COLO_MOVES_FX_HITS_GAIN", 2512.0f) / 1000.0f;
    for (int k = 0; k < MVHIT_KINDS; k++) {
        const u8* e = g8s_entry(key[k], 0);     /* (in the middle in Sword: the same for both sides) */
        const u32 n = e ? g8s_be32(e + 36) : 0;
        if (!e || e[25] != 2 || g8s_be32(e + 28) != 32000 || !n || n > 32000u * 4) {
            colo_log("moves hits: no sound %s in the file: blows without one\n", key[k]);
            return 0;
        }
        u8* raw = malloc((size_t)n * 4);
        s16* pcm = malloc((size_t)n * 4);
        fseek(g8s.f, (long)g8s_be32(e + 32), SEEK_SET);
        if (!raw || !pcm || fread(raw, 4, n, g8s.f) != n) { free(raw); free(pcm); return 0; }
        for (u32 i = 0; i < n * 2; i++) pcm[i] = (s16)(raw[2 * i] | raw[2 * i + 1] << 8);
        free(raw);
        mvhit_snd[k].pcm = pcm; mvhit_snd[k].n = n;
    }
    return ok = 1;
}
/* the HP bar of `target` begins to fall from `hp` to `to`, by what `dealer` did; flags: the battle's (0x20 a turn's end) */
static void mvhit_blow(gptr target, gptr dealer, s32 hp, s32 to, u32 flags)
{
    extern gptr fightOutPokemon_GetFightWazaPtr(gptr out);
    extern u8 fightWazaIsJoutaiDataId(gptr waza, u32 state);
    extern u16 fightOutPokemon_GetUseWazaDataId(gptr out);
    if (to < hp && mv.mine) mvflinch_again(target, dealer, hp, to, flags);      /* (host/move_motion.inc) */
    if (to < hp && mvhit.big) mvflinch_late(target, dealer, hp, to, flags);
    if (to >= hp || !(mv.mine || mvhit.big) || dmh_off("COLO_MOVES_FX_HITS") || !mvfx_load()) return;
    if (dealer != fightTargetGetPtrAsNowFightType(0x11, 0) || target != fightTargetGetPtrAsNowFightType(0x12, 0)) return;
    const int lands = (flags & 0x20) && mv.mine && (mv.nat == 248 || mv.nat == 353) && mvhit.landed != mv.started;
    if ((flags & 0x20) && !lands) return;
    const gptr waza = fightOutPokemon_GetFightWazaPtr(dealer);
    const u32 nat = lands ? mv.nat : g6_national(fightOutPokemon_GetUseWazaDataId(dealer));
    if (!waza || nat == 220 || !mvhit_load()) return;
    /* (what the battle says of this strike on this target; both at once cancel out. For a landing, what it was worked out with) */
    int over = fightWazaIsJoutaiDataId(waza, AISYOU_SUPER) == 1, under = fightWazaIsJoutaiDataId(waza, AISYOU_NOT_VERY) == 1;
    if (lands) { mvhit.landed = mv.started; over = colo_mechanic(M_MOVES) && g4.hit_e > 4; under = colo_mechanic(M_MOVES) && g4.hit_e < 4; }
    const int kind = over == under ? MVHIT_M : over ? MVHIT_H : MVHIT_L;
    const u32 now = g8d_now() + 1;
    const int same = mvhit.at[kind] && now - mvhit.at[kind] < 3;    /* (two targets struck at once: once) */
    if (!same) {
        mvhit.at[kind] = now;
        mvhit_ask[mvhit_asked % MVHIT_ASKS] = (u8)kind;
        __atomic_store_n(&mvhit_asked, mvhit_asked + 1, __ATOMIC_RELEASE);
    }
    if (mvfx_log()) {
        extern u32 colo_retrace_count(void);
        colo_log("moves hits: %s-%u strikes %08x: %d to %d HP, hit-%c%s, tick %d, retrace %u\n", mvhit.big ? "big" : "move", nat, target, hp, to,
                 "lmh"[kind], same ? " (sounds already)" : "", mv.mine ? (int)(g8d_now() - mv.started) : -1, colo_retrace_count());
    }
}
/* each 5 ms, before the mix (the audio thread): the next 160 samples of the blows that sound (0: none does) */
int colo_movehits_sound_frame(void)
{
    extern int colo_volume_group(int music);
    extern int colo_effects_tenths(void);
    static struct { u8 on, kind; double pos; } voice[MVHIT_VOICES];
    static u32 had, next;
    const u32 asked = __atomic_load_n(&mvhit_asked, __ATOMIC_ACQUIRE);
    int any = 0;
    for (; had != asked; had++) {
        voice[next].on = 1; voice[next].kind = mvhit_ask[had % MVHIT_ASKS]; voice[next].pos = 0.0;
        next = (next + 1) % MVHIT_VOICES;
    }
    for (int v = 0; v < MVHIT_VOICES; v++) any |= voice[v].on;
    if (!any) return 0;
    const double step = colo_effects_tenths() / 10.0;       /* (fast-forward's pace, as every sound effect) */
    const float gain = mvhit_gain * (float)colo_volume_group(0) / 256.f;
    memset(mvhit_buf, 0, sizeof mvhit_buf);
    for (int v = 0; v < MVHIT_VOICES; v++) {
        if (!voice[v].on) continue;
        const s16* pcm = mvhit_snd[voice[v].kind].pcm;
        const u32 n = mvhit_snd[voice[v].kind].n;
        for (int i = 0; i < G8S_FRAME; i++, voice[v].pos += step) {
            const u32 k = (u32)voice[v].pos;
            if (k + 1 >= n) { voice[v].on = 0; break; }
            const float t = (float)(voice[v].pos - k);
            for (u32 c = 0; c < 2; c++) mvhit_buf[i * 2 + c] += (s32)((pcm[k * 2 + c] + (pcm[(k + 1) * 2 + c] - pcm[k * 2 + c]) * t) * gain);
        }
    }
    return 1;
}
s32 colo_movehits_sound_bus(int i, int ch) { return i >= 0 && i < G8S_FRAME ? mvhit_buf[i * 2 + (ch & 1)] : 0; }
