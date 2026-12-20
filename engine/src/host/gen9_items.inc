/* Generations 8 and 9's held items (host/gen9_items.h), as Showdown's generation 9 has them, by the hooks generations 6
 * and 7's items use. Included at the end of host/gen4.c, after host/gen9_abilities.inc. With the items mechanic only
 * (g6_holds). What differs from Showdown is said at each. */

static int g9i_holds(gptr out, u32 hold) { if (!out) return 0; Battler b; read_battler(out, &b); return g6_holds(&b, hold); }
/* the item's hold effect by the held item itself, not through read_battler (for colo_gen4_ability, which read_battler
 * asks): Klutz, Embargo and Magic Room aren't seen here */
static u32 g9i_raw_hold(gptr out)
{
    const G4Item* it = out && colo_mechanic(M_ITEMS) ? g4_item(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) : 0;
    return it ? it->hold : 0;
}
static struct {
    gptr acc_attacker; u32 acc_rate;   /* (the move's hit rate, as colo_gen4_accuracy last worked it out: Blunder Policy) */
    u8 room_was;   /* (Trick Room before this move: Room Service) */
    struct { gptr out; u8 stat; s8 by; } herb[8]; u8 nherb;   /* (Mirror Herb's copies, at the move's end) */
    gptr eject[SLOTS]; u8 neject;   /* (Eject Pack's holders whose stats fell) */
} g9i;
static void g9i_battle_start(void) { memset(&g9i, 0, sizeof g9i); }
/* an item's raise of `by` stages, said as the game's items' are (one stage's message), the item used up */
static void g9i_raise(gptr out, u32 stat, int by)
{
    u32 item = held_item(out);
    int done = g6_change_stage(out, stat, by);
    if (done) {
        build_scripts();
        fightFloorSetStatus(0, 0, 0x56, 0, item);
        fightFloorSetStatus(0, 0, 0x4B, 0, out);
        wr8(wsa(A_STAT_CHANGE), (u8)((done >= 2 ? 0x20 : 0x10) | stat));
        run(s6i_raised[stat - 1]);
    }
    item_gone(out);
}

/* Heavy-Duty Boots: no entry hazard (entry_hazards) */
static int g9i_boots(gptr out) { return g9i_holds(out, G9_HOLD_HEAVY_DUTY_BOOTS); }
/* Booster Energy: Protosynthesis or Quark Drive without the sun or the terrain (g9_paradox_check), used up */
static int g9i_booster(gptr out)
{
    if (!g9i_holds(out, G9_HOLD_BOOSTER_ENERGY)) return 0;
    item_gone(out);
    return 1;
}
/* Covert Cloak: no added effect of another's move at it (colo_gen6_sheer_force_drops; its user's own added effects are
 * dropped too, where Showdown keeps them: Flame Charge's Speed) */
static int g9i_cloaked(gptr attacker)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    return defender && attacker && defender != attacker && g9i_holds(defender, G9_HOLD_COVERT_CLOAK);
}
/* Loaded Dice: a move of 2 to 5 hits hits 4 or 5 times (colo_gen6_multi_hit) */
static u32 g9i_loaded_dice(void)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    return attacker && g9i_holds(attacker, G9_HOLD_LOADED_DICE) ? 4 + (GSrand() & 1) : 0;
}
/* Punching Glove: punching moves a tenth stronger, and they make no contact */
static int g9i_punch(u32 move) { return (move_flags(move) & FLAG_PUNCH) || (g6_any_flags(move) & G6O_PUNCH); }
static u32 g9i_power(const Battler* a, u32 move) { return g6_holds(a, G9_HOLD_PUNCHING_GLOVE) && g9i_punch(move) ? 4506 : 4096; }
static int g9i_glove(gptr attacker) { return attacker && g9i_holds(attacker, G9_HOLD_PUNCHING_GLOVE) && g9i_punch(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF); }
/* Utility Umbrella: the sun's and the rain's damage changes don't reach a holder that is hit, and its Chlorophyll and
 * Swift Swim don't see them (Showdown's effectiveWeather; not its other weather abilities) */
static int g9i_umbrella(gptr out) { return out && g9i_holds(out, G9_HOLD_UTILITY_UMBRELLA); }
/* Ability Shield: its holder's ability isn't ignored (ignorable) nor suppressed by Gastro Acid (colo_gen4_ability), nor
 * changed by Mummy (not Skill Swap, Worry Seed, Simple Beam or Entrainment) */
static int g9i_shielded(gptr out) { return g9i_raw_hold(out) == G9_HOLD_ABILITY_SHIELD; }

/* Clear Amulet: no stat drop another makes (colo_gen6_stat_delta: 1, it doesn't happen); Eject Pack: a holder whose
 * stat fell is noted for the move's end; Mirror Herb: a foe's rise is noted, to copy then */
static int g9i_stat_delta(gptr target, gptr source, int delta, u32 stat, int own)
{
    if (delta < 0 && !own && source != target && g9i_holds(target, G9_HOLD_CLEAR_AMULET)) return 1;
    if (delta < 0 && g9i_holds(target, G9_HOLD_EJECT_PACK) && g9i.neject < SLOTS) {
        int seen = 0;
        for (int i = 0; i < g9i.neject; i++) if (g9i.eject[i] == target) seen = 1;
        if (!seen) g9i.eject[g9i.neject++] = target;
    }
    if (delta > 0 && stat >= 1 && stat <= 7)
        for (int i = 0; i < SLOTS; i++) {
            gptr o = g4.b[i].out;
            if (!o || o == target || side_of_out(o) == side_of_out(target) || !alive(o) || fightOutPokemonCheckFightOut(o) != 1) continue;
            if (!g9i_holds(o, G9_HOLD_MIRROR_HERB) || g9i.nherb >= sizeof g9i.herb / sizeof g9i.herb[0]) continue;
            g9i.herb[g9i.nherb].out = o; g9i.herb[g9i.nherb].stat = (u8)stat; g9i.herb[g9i.nherb++].by = (s8)delta;
        }
    return 0;
}
/* the hit rate of the move (colo_gen4_accuracy) */
static void g9i_accuracy(gptr attacker, u32 rate) { g9i.acc_attacker = attacker; g9i.acc_rate = rate; }

/* Room Service: as Trick Room starts, or a holder comes out in it, its Speed down one, used up */
static void g9i_room_service(gptr out)
{
    if (!g4.trick_room || !alive(out) || !g9i_holds(out, G9_HOLD_ROOM_SERVICE)) return;
    u32 item = held_item(out);
    if (g6_change_stage(out, 3, -1)) {
        build_scripts();
        fightFloorSetStatus(0, 0, 0x56, 0, item);
        fightFloorSetStatus(0, 0, 0x4B, 0, out);
        wr8(wsa(A_STAT_CHANGE), 0x80 | 0x10 | 3);
        g6a_say(out, M6A_FELL + 2);
    }
    item_gone(out);
}
static void g9i_appear(gptr* order, int n) { for (int i = 0; i < n; i++) g9i_room_service(order[i]); }

/* the move is over (g6i_move_ends): Throat Spray (the user's sound move: Sp. Atk up one), Blunder Policy (its move that
 * could miss didn't land, not stopped by protection: Speed up two; Showdown's is a miss by accuracy alone), Mirror
 * Herb's copies, Room Service, Eject Pack (the first holder that can go, used up) */
static void g9i_move_ends(gptr attacker)
{
    u32 move = attacker ? fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF : 0;
    if (attacker && move && alive(attacker)) {
        if (landed() && (g6_any_flags(move) & G6O_SOUND) && g9i_holds(attacker, G9_HOLD_THROAT_SPRAY)) g9i_raise(attacker, 4, 1);
        gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
        if (!landed() && g9i.acc_attacker == attacker && g9i.acc_rate < 100 && defender && defender != attacker &&
            !has_joutai(defender, J_PROTECT) && g9i_holds(attacker, G9_HOLD_BLUNDER_POLICY)) g9i_raise(attacker, 3, 2);
    }
    g9i.acc_attacker = 0;
    int nh = g9i.nherb;
    g9i.nherb = 0;
    gptr herbed[8]; int nhd = 0;
    for (int i = 0; i < nh; i++) {
        gptr o = g9i.herb[i].out;
        if (!alive(o) || !g9i_holds(o, G9_HOLD_MIRROR_HERB)) continue;
        int done = g6_change_stage(o, g9i.herb[i].stat, g9i.herb[i].by);
        if (done) {
            build_scripts();
            fightFloorSetStatus(0, 0, 0x56, 0, held_item(o));
            fightFloorSetStatus(0, 0, 0x4B, 0, o);
            wr8(wsa(A_STAT_CHANGE), (u8)((done >= 2 ? 0x20 : 0x10) | g9i.herb[i].stat));
            run(s6i_raised[g9i.herb[i].stat - 1]);
        }
        int seen = 0;
        for (int k = 0; k < nhd; k++) if (herbed[k] == o) seen = 1;
        if (!seen && nhd < 8) herbed[nhd++] = o;
    }
    for (int k = 0; k < nhd; k++) item_gone(herbed[k]);
    if (g4.trick_room && !g9i.room_was)
        for (int i = 0; i < SLOTS; i++) { gptr o = g4.b[i].out; if (o && fightOutPokemonCheckFightOut(o) == 1) g9i_room_service(o); }
    g9i.room_was = g4.trick_room ? 1 : 0;
    int ne = g9i.neject;
    g9i.neject = 0;
    for (int i = 0; i < ne; i++) {
        gptr o = g9i.eject[i];
        if (!o || !alive(o) || fightOutPokemonCheckFightOut(o) != 1 || !g9i_holds(o, G9_HOLD_EJECT_PACK) || !g6_can_switch_out(o) || g6_sky_dropped(o)) continue;
        build_scripts();
        fightFloorSetStatus(0, 0, 0x56, 0, held_item(o));
        item_gone(o);
        gptr was_d = fightFloorGetStatus(0, 0, 0x42, 0);
        fightFloorSetStatus(0, 0, 0x42, 0, o);   /* (the script sends back its defender) */
        went_back_trainer(o);
        run(s6i_eject);
        fightFloorSetStatus(0, 0, 0x42, 0, was_d);
        if (logging()) colo_log("gen9: %08x's Eject Pack\n", o);
        break;
    }
}
