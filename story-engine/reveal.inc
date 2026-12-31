static s32 reveal_form(void)
{
    const G6Mon* mon = g6m_fx_out ? g6mon(g6m_fx_out) : 0;
    const G6Mega* mega = mon ? g6m_entry(mon->mega) : 0;
    return mega && !mega->primal ? mega->national * 256 + mega->form : 0;
}

/* Hold the successfully swapped sequence only for this evolution. The two
 * engines expand the same PKX action table differently at load time. */
static gptr story_mega_sequence;
static int story_mega_playing;
static gptr story_mega_info;

static void story_mega_motion(u32 what, u32 tick)
{
    extern u32 colo_retrace_count(void);
    extern u32 GSmodelHasAnimationEnded(gptr model);
    extern gptr colo_low_alloc(u32 size);
    extern void GSmodelGetFrameCount(gptr model, gptr count, gptr blend);
    extern void GSmodelSetAnimRate(gptr model, f32 rate);
    extern f32 GSmodelGetAnimRate(gptr model);
    const gptr out = g6m_fx_out, seq = story_mega_sequence;
    if (!seq || !out) return;
    const G6Mon* mon = g6mon(out);
    const G6Mega* mega = mon ? g6m_entry(mon->mega) : 0;
    if (!mega || mega->primal || g9f_is(mon->mega) || mega->national == 800) return;
#if COLO_XD
    extern void Sequence_DoAnimation(gptr seq, s32 index);
    if (seq != fightOutPokemon_GetSequencePtr(out) || rd32(seq+8) != 1) return;
    const gptr model = rd32(seq+0x94), actions = rd32(seq+0x9C);
    const gptr section = actions + 14*0xD0;
    if (!model || !actions || rd32(section+4) != 1 || rd32(section+0x8C) != 1 || rd32(section+0x90) != 5) return;
#else
    extern void wazaSequenceOwnerPlayMotion(gptr owner, u32 index, u32 type);
    extern void wazaSequenceOwnerPlayIdle(gptr owner, s32 type, s32 restart);
    if (seq != pokemonGetStatus(out, 0, 0xEE, 0) || rd16(seq+0x14) <= 14) return;
    const gptr model = rd32(seq+0x24), actions = rd32(seq+0x2C);
    /* Colosseum prepends a default track before the motion track. */
    const gptr section = actions + 14*0xD4;
    if (!model || !actions || rd32(section+4) != 2 || rd32(section+0x94) != 0 || rd32(section+0x98) != 5) return;
#endif
    if (what == 26 && !story_mega_playing) {
#if COLO_XD
        Sequence_DoAnimation(seq, 14);
#else
        wazaSequenceOwnerPlayMotion(seq, rd32(section+0x98), 0);
#endif
        /* The reveal lasts 192 ticks. Leave twelve for settling back to idle.
         * Keep native speed on short clips and fit only the longer ones. */
        if (!story_mega_info) story_mega_info = colo_low_alloc(8);
        if (story_mega_info) {
            GSmodelGetFrameCount(model, story_mega_info, 0);
            const f32 length = rdf32(story_mega_info) - 1.0f;
            if (length > 90.0f && length <= 120.0f)
                GSmodelSetAnimRate(model, GSmodelGetAnimRate(model) * (length / 90.0f));
        }
        story_mega_playing = 1;
        if (logging()) colo_log("Mega reveal: #%u form %u motion 7 at tick %u, retrace %u\n",
                                mega->national, mega->form, tick, colo_retrace_count());
    }
    if (!story_mega_playing) return;
    if (story_mega_info && getenv("ORRE_REVEAL_TRACE")) {
        extern f32 GSmodelGetAnimFrame(gptr model);
        extern void GSmodelGetAnimIndex(gptr model, gptr index, gptr blend);
        const gptr indices = story_mega_info;
        GSmodelGetAnimIndex(model, indices, indices+4);
        colo_log("Mega reveal: #%u tick %u clip %u frame %.2f\n",
                 mega->national, tick, rd32(indices), GSmodelGetAnimFrame(model));
    }
    if (what == 4 || (what == 27 && GSmodelHasAnimationEnded(model))) {
#if COLO_XD
        Sequence_DoAnimation(seq, 0);
#else
        wazaSequenceOwnerPlayIdle(seq, 1, 1);
#endif
        story_mega_playing = 0;
        story_mega_sequence = 0;
        if (logging()) colo_log("Mega reveal: #%u idle at tick %u\n", mega->national, tick);
    }
}
