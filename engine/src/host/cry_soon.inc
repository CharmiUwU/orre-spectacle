/* cry_soon.inc: a cry from the drawing side of a frame: Mega Evolution, Dynamax, Z-Moves, the moves table.
 *
 * XD streams its cries, and a stream's start waits until the archive it is read from is free (_sndPlaySTREAM: GSfsysWait). It
 * gives way to the game's other threads meanwhile, which is right in a thread of the game, as the battle's script is one.
 * What draws a frame is in none: nobody else gets to read on there, the wait never ends, and the game stands still for good.
 * An archive is in use as long as a cry of it sounds, and 3 or 4 retraces more at each end. Retail's cries have one each;
 * the roster packs' are all in one (host/xd/cries.c), 19 to 212 retraces long: a second one from the drawing side within
 * that time was enough, whichever Pokemon's.
 *
 * Here nobody waits. The archive free: the cry starts at once, as pokemonPlayVoice would have it. In use: it is asked again
 * at each step, so it follows the one before it, as the game's own start would have it; and it is left out if that takes
 * more than CRY_SOON_LIMIT retraces. Anything else that plays a stream from a frame gets no sound instead of a standstill
 * (patches/series-xd/918: _sndPlaySTREAM refuses where it could only wait for ever). */
#if COLO_XD
extern u32 colo_snd_waits(u32 sound);   /* series-xd 918: a play of it from here, now, would have to wait */
#else
static u32 colo_snd_waits(u32 sound) { (void)sound; return 0; }   /* (Colosseum's cries are no streams) */
#endif
extern u8 GSsndPlayVolume(u32 sound, s32 time, u8 volume, u32 flag);
extern u16 pokemonDataBiosGetVoice(gptr data);
extern u16 pokemonBiosGetPokemonDataId(gptr pokemon);
extern u32 colo_retrace_count(void);
enum { CRY_SOON_LIMIT = 90, CRY_SOON_MOST = 4 };
static struct { u32 on, sound, volume, since; void (*begins)(void); } cry_soon[CRY_SOON_MOST];
static void cry_soon_begin(u32 sound, u32 volume, void (*begins)(void))
{
    if (begins) begins();
    GSsndPlayVolume(sound, 0, (u8)volume, 0);
}
/* 1: it has begun; 0: it will, or be left out. begins: told when it does */
int colo_cry_soon_sound(u32 sound, u32 volume, void (*begins)(void))
{
    if (!colo_snd_waits(sound)) { cry_soon_begin(sound, volume, begins); return 1; }
    for (int i = 0; i < CRY_SOON_MOST; i++) {
        if (cry_soon[i].on) continue;
        cry_soon[i].on = 1; cry_soon[i].sound = sound; cry_soon[i].volume = volume;
        cry_soon[i].since = colo_retrace_count(); cry_soon[i].begins = begins;
        return 0;
    }
    return 0;
}
/* pokemonPlayVoice, from anywhere */
int colo_cry_soon(gptr pokemon, void (*begins)(void))
{
    const gptr data = pokemon ? pokemonDataBiosGetPtr(pokemonBiosGetPokemonDataId(pokemon)) : 0;
    return data ? colo_cry_soon_sound(pokemonDataBiosGetVoice(data), 0x7F, begins) : 0;
}
/* each step of a battle's effects (colo_dynamax_update). The age is in retraces: one left from a battle that is over is too old */
static void cry_soon_step(void)
{
    for (int i = 0; i < CRY_SOON_MOST; i++) {
        if (!cry_soon[i].on) continue;
        const u32 sound = cry_soon[i].sound, late = colo_retrace_count() - cry_soon[i].since;
        const int over = late > CRY_SOON_LIMIT;
        if (!over && colo_snd_waits(sound)) continue;
        cry_soon[i].on = 0;
        if (over) colo_log("cries: sound %u left out: its archive was not free within %u retraces\n", sound, late);
        else {
            colo_log("cries: sound %u starts %u retraces late: its archive was in use\n", sound, late);
            cry_soon_begin(sound, cry_soon[i].volume, cry_soon[i].begins);
        }
    }
}
