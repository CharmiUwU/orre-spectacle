/* Partner Eevee, Gen 7. The extra commands guard individual follow-ups.
 * XD's standalone Reflect, Light Screen and Leech Seed scripts mark the
 * entire move failed if the condition is already present. For the partner
 * moves the damage still counts, so check eligibility before those commands. */
enum {
    SP11_EEVEE_LIGHT = 80, SP11_EEVEE_REFLECT, SP11_EEVEE_SEED,
    SP11_EEVEE_FROST, SP11_EEVEE_SWIRL, SP11_EEVEE_PARTNER
};

/* The party includes benched members and the current battle copies. Only
 * show the cure message (and run the status reset) when there's a cure. */
static int sp11_eevee_has_status(gptr attacker)
{
    extern u32 pokemonGetJoutaiDataId(gptr pokemon);
    gptr side = fightTargetGetPtrAsNowFightType(2, attacker);
    for (u32 t = 0; side && t < 2; ++t) {
        gptr trainer = fightSideGetValidFightTrainerPtr(side, t);
        if (!trainer) continue;
        for (u32 i = 0; i < 2; ++i) {
            gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, i);
            if (out && fightOutPokemonCheckFightOut(out) == 1 && alive(out) && !fightOutPokemonIsJoutaiNormal(out)) return 1;
        }
        for (u32 i = 0; i < 6; ++i) {
            gptr fp = fightTrainerGetStatus(trainer, 0, 0x45, i);
            if (!fp || !(fightPokemonCheckFightOut(fp) & 0xFF) || fightTrainerCheckFightPokemonFightOut(trainer, fp)) continue;
            gptr p = fightPokemonGetPokemonPtr(fp);
            u32 status = p ? pokemonGetJoutaiDataId(p) & 0xFFFF : 0;
            if (status >= 3 && status <= 8) return 1;
        }
    }
    return 0;
}

static void sp11_eevee_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    if (op == SP11_EEVEE_PARTNER) {
        x7_branch(pc, !g6_is_doubles() || !g6_partner(attacker));
        return;
    }
    if (!landed()) { x7_branch(pc, 1); return; }
    switch (op) {
    case SP11_EEVEE_LIGHT: case SP11_EEVEE_REFLECT: {
        gptr side = fightTargetGetPtrAsNowFightType(2, attacker);
        u32 screen = op == SP11_EEVEE_LIGHT ? J_LIGHT_SCREEN : J_REFLECT;
        x7_branch(pc, !side || fightSideCheckWriteJoutaiDataId(side, screen) != 2);
        return;
    }
    case SP11_EEVEE_SEED: {
        /* A broken substitute still took the hit. A third Grass type
         * acquired through Forest's Curse also prevents Leech Seed. */
        if (!alive(defender) || !physical_taken(defender) || fightOutPokemonCheckWriteJoutaiDataId(defender, 0x1C) != 2) {
            x7_branch(pc, 1);
            return;
        }
        Battler d; read_battler(defender, &d);
        x7_branch(pc, has_type(&d, TYPE_GRASS));
        return;
    }
    case SP11_EEVEE_FROST: x7_branch(pc, !special_taken(defender)); return;
    case SP11_EEVEE_SWIRL: x7_branch(pc, !sp11_eevee_has_status(attacker)); return;
    default: x7_branch(pc, 1); return;
    }
}

static void sp11_eevee_light(void)
{
    ws_x7(SP11_EEVEE_LIGHT); ws_to(L(40));
    ws_set_light_screen();  /* includes Light Clay */
    ws_say(0xE010);
    ws_label(40);
}

static void sp11_eevee_reflect(void)
{
    ws_x7(SP11_EEVEE_REFLECT); ws_to(L(40));
    ws_set_reflect();
    ws_say(0xE011);
    ws_label(40);
}

static void sp11_eevee_seed(void)
{
    ws_x7(SP11_EEVEE_SEED); ws_to(L(40));
    ws_set_leech_seed();   /* includes the source slot for the residual heal */
    ws_say(0xE012);
    ws_label(40);
}

static void sp11_eevee_frost(void)
{
    ws_x7(SP11_EEVEE_FROST); ws_to(L(40));
    ws_reset_all_stat_stages();   /* all active battlers, keep Focus Energy */
    ws_print_message(GM_HAZE);
    ws_wait_message(0x40);
    ws_label(40);
}

static void sp11_eevee_swirl(void)
{
    ws_x7(SP11_EEVEE_SWIRL); ws_to(L(40));
    /* XD WazaSequenceTbl[0xAF] = WS_IYASHINOSUZU. Only Heal Bell uses its
     * sound check. The Aromatherapy branch handles transformed copies,
     * active allies and the bench and appoints the partner (target 0x19). */
    ws_b(0xAF);
    ws_refresh_status_icon(B_ATTACKER);
    ws_x7(SP11_EEVEE_PARTNER); ws_to(L(41));
    ws_refresh_status_icon(0x19);
    ws_label(41);
    ws_say(0xE013);
    ws_label(40);
}

static void sp11_eevee_build(u32 n)
{
    switch (n) {
    case 733: ws_jump(game_scripts[GAME_EFFECT_DRAIN]); break; /* half damage, Big Root, Liquid Ooze */
    case 734: case 735: ws_jump(g6_scripts[n - G6_FIRST_MOVE]); break; /* guaranteed status rolls */
    case 736: ws_hit(sp11_eevee_light); break;
    case 737: ws_hit(sp11_eevee_reflect); break;
    case 738: ws_hit(sp11_eevee_seed); break;
    case 739: ws_hit(sp11_eevee_frost); break;
    case 740: ws_hit(sp11_eevee_swirl); break;
    case 741: ws_hit(NULL); break;  /* friendship power shared with Pika Papow */
    }
}
