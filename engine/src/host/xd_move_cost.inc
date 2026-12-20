/* Four self-targeting moves. The native stat command supplies Contrary, Simple,
 * the per-stat caps, reactions, messages and animations. */
enum {
    SP11_COST_CHEEKS = 112, SP11_COST_RETREAT, SP11_COST_SOUL, SP11_COST_FILLET,
    SP11_COST_EAT, SP11_COST_TRAP, SP11_COST_PAY_THIRD, SP11_COST_PAY_HALF
};
static gptr sp11_cost_ate;

/* Stuff Cheeks and Teatime both eat a held Berry unconditionally. Use the
 * holder's real item and the normal removal notification, including Harvest,
 * Belch, Cheek Pouch, Symbiosis and Pickup. Keep the move user's state across
 * each nested held-item script, as held_item_check does. */
static int sp11_cost_berry(gptr out, int consume)
{
    if (!out || fightOutPokemonCheckFightOut(out) != 1 || !alive(out)) return 0;
    u32 item = held_item(out);
    if (!item || !g6_is_berry(item)) return 0;
    if (!consume) return 1;
    static const u8 kept[] = { 0x36, 0x49, 0x4B, 0x56 };
    gptr saved[sizeof kept], waza = pokemonGetStatus(out, 0, 0xD9, 0);
    u32 damage = waza ? wazaGetStatus(waza, 0, 0x2D, 0) : 0;
    u32 flags = rd32(wsa(A_FLAGS));
    u8 was_feeding = g4.feeding, change = rd8(wsa(A_STAT_CHANGE));
    for (u32 i = 0; i < sizeof kept; i++) {
        saved[i] = fightFloorGetStatus(0, 0, kept[i], 0);
        fightFloorSetStatus(0, 0, kept[i], 0, kept[i] == 0x56 ? item : out);
    }
    wr32(wsa(A_FLAGS), flags | 0x1000020u);
    sp11_cost_eater = out;
    g4.feeding = 1;   /* ignore Unnerve and the usual low-HP thresholds */
    const G4Item* it = g4_item(item);
    int shown = 0;
    if (it && (it->hold == G4_PP_RESTORE || it->hold == G4_PINCH_ACC_UP ||
               it->hold == G6_HOLD_KEE_BERRY || it->hold == G6_HOLD_MARANGA_BERRY)) {
        /* Leppa also at nonzero PP, Micle, Kee and Maranga use the port's
         * forced Berry effects. None of these temporarily replaces the item. */
        u32 field = it->hold == G6_HOLD_KEE_BERRY ? 0xE7 : it->hold == G6_HOLD_MARANGA_BERRY ? 0xE9 : 0;
        int before = field ? g7_stage(out, field) : 0;
        eat(out, item, it->pluck);
        shown = !sp11_cost_eater || it->hold == G4_PINCH_ACC_UP || (field && g7_stage(out, field) != before);
    } else if (it && it->hold == G4_HP_RESTORE_SE) {
        Battler b; read_battler(out, &b);
        if (b.hp < b.max_hp) {
            run_hp_script(out, s_item_heals, -divided((s32)b.base_hp, 4));
            shown = 1;
        }
    } else {
        shown = game_held_item_check(out, 2);
    }
    /* A full-health Oran, a resist Berry, etc. still get eaten. Native item
     * scripts consuming their own item clear the marker in colo_gen6_item_consumed. */
    if (sp11_cost_eater && held_item(out) == item) {
        if (!shown) run(sp11_cost_ate);
        item_gone(out);
    }
    sp11_cost_eater = 0;
    g4.feeding = was_feeding;
    wr8(wsa(A_STAT_CHANGE), change);
    wr32(wsa(A_FLAGS), (rd32(wsa(A_FLAGS)) & ~0x1000020u) | (flags & 0x1000020u));
    if (waza) wazaSetStatus(waza, 0, 0x2D, 0, damage);
    for (u32 i = 0; i < sizeof kept; i++) fightFloorSetStatus(0, 0, kept[i], 0, saved[i]);
    return 1;
}

static u32 sp11_cost_hp(gptr out, int half)
{
    Battler a; read_battler(out, &a);
    return (u32)divided((s32)a.max_hp, half ? 2 : 3);
}

static int sp11_cost_can_pay(gptr out, int half)
{
    Battler a; read_battler(out, &a);
    if (a.hp <= sp11_cost_hp(out, half)) return 0;
    int limit = g6_ability_of(out) == AB6_CONTRARY ? -6 : 6;
    for (u32 f = 0xE6; f <= 0xEA; f++) {
        if (half && (f == 0xE7 || f == 0xE9)) continue;   /* Fillet Away omits both defenses */
        if (g7_stage(out, f) != limit) return 1;
    }
    return 0;
}

static void sp11_cost_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    (void)defender;
    switch (op) {
    case SP11_COST_CHEEKS:
        x7_branch(pc, !sp11_cost_berry(attacker, 0));
        return;
    case SP11_COST_RETREAT: {
        Volatile* v = vol(attacker);
        x7_branch(pc, !v || v->sp11_cost_no_retreat);
        return;
    }
    case SP11_COST_SOUL:
    case SP11_COST_FILLET:
        x7_branch(pc, !sp11_cost_can_pay(attacker, op == SP11_COST_FILLET));
        return;
    case SP11_COST_EAT:
        pc_set(pc + 3);
        sp11_cost_berry(attacker, 1);
        return;
    case SP11_COST_TRAP: {
        Volatile* v = vol(attacker);
        G6Volatile* g = g6vol(attacker);
        G8DMon* d = g8d_on() ? g8d_mon(attacker) : 0;
        /* Mean Look, Thousand Waves and G-Max Terror already supply this
         * lock. Don't make another battler's trap persist after it leaves. */
        int already = (g && g->thousand_waves) || (d && d->terror) || has_joutai(attacker, 0x16);
        if (v && !already) v->sp11_cost_no_retreat = 1;
        x7_branch(pc, !v || already);
        return;
    }
    case SP11_COST_PAY_THIRD:
    case SP11_COST_PAY_HALF:
        wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0,
                      sp11_cost_hp(attacker, op == SP11_COST_PAY_HALF));
        break;
    }
    pc_set(pc + 3);
}

static void sp11_cost_build(u32 n)
{
    enum { DONE = 16 };
    static const u8 order[] = { 1, 2, 4, 5, 3 };
    ws_check_attack_allowed();
    ws_x7(n == 747 ? SP11_COST_CHEEKS : n == 748 ? SP11_COST_RETREAT :
          n == 775 ? SP11_COST_SOUL : SP11_COST_FILLET);
    ws_to(S_FAILED);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    if (n == 747) {
        ws_x7(SP11_COST_EAT);
    } else if (n == 775 || n == 868) {
        ws_x7(n == 775 ? SP11_COST_PAY_THIRD : SP11_COST_PAY_HALF);
        ws_set_word_bits(A_FLAGS, 0x100100);
        ws_apply_damage_and_update_hp(B_ATTACKER);
        ws_wait_hp_animation(B_ATTACKER);
    }
    for (u32 i = 0; i < sizeof order; i++) {
        u32 stat = order[i];
        if (n == 747 && stat != 2) continue;
        if (n == 868 && (stat == 2 || stat == 5)) continue;
        ws_g6_stat(1, stat, (n == 747 || n == 868) ? 2 : 1, L(i * 2 + 1), L(i * 2 + 2));
    }
    if (n == 748) {
        ws_x7(SP11_COST_TRAP); ws_to(L(DONE));
        ws_say(0xE031);
        ws_label(DONE);
    }
    ws_jump(S_MOVE_END);
    if (n == 747) {
        /* Private subscript entered only through the forced eating helper. */
        sp11_cost_ate = ws_area + ws_used;
        build_say(MSG(0xE032));
    }
}
