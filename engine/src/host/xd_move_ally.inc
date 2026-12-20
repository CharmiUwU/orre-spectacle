/* Decorate has a chosen target. Coaching and Dragon Cheer are ally-only,
 * represented by XD's no-choice aim, as for Aromatic Mist. Leave that aim
 * intact for the announcement, PP use and playback; the normal field-boost
 * iterator supplies the partner to the stat/message commands, then restores it. */
enum {
    SP11_ALLY_DECORATE = 160, SP11_ALLY_COACH, SP11_ALLY_CHEER, SP11_ALLY_FOCUS
};

static void sp11_ally_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    if (op == SP11_ALLY_FOCUS) {
        Battler target;
        read_battler(defender, &target);
        u32 stages = has_type(&target, TYPE_DRAGON) ? 2 : 1;
        sp11_ally_set_focus(defender, stages);
        if (logging()) colo_log("gen9: Dragon Cheer target %08x, critical stages +%u\n",
                                defender, sp11_ally_focus_stages(defender));
        x7_branch(pc, stages == 2);
        return;
    }

    const int chosen = op == SP11_ALLY_DECORATE;
    gptr target = chosen ? defender : (g6_is_doubles() ? g6_partner(attacker) : 0);
    int failed = !target || target == attacker || !alive(target) || fightOutPokemonCheckFightOut(target) != 1;
    if (!failed && op == SP11_ALLY_CHEER)
        failed = has_joutai(target, J_FOCUS_ENERGY);
    if (!failed && op != SP11_ALLY_CHEER) {
        /* A partial raise still works. Let the game's stat commands handle
         * Simple, Contrary, ability suppression, caps and reactive effects. */
        int contrary = g6_ability_of(target) == AB6_CONTRARY && !breaks_mold(g6_ability_of(attacker));
        int cap = contrary ? -6 : 6;
        failed = g7_stage(target, 0xE6) == cap && g7_stage(target, chosen ? 0xE8 : 0xE7) == cap;
    }
    if (!failed && !chosen) {
        fb.defender = defender;
        fb.at = 0;
        fb.n = 1;
        fb.list[0] = target;
    }
    if (failed) wr8(wsa(A_RESULT_MESSAGE), 0);
    x7_branch(pc, failed);
}

static void sp11_ally_build(u32 n)
{
    enum { DRAGON = 12, SAID, DONE };
    ws_check_attack_allowed();
    if (n == 777) {
        ws_sub_blocked(S_FAILED);
        ws_check_accuracy(S_HIT_MISS, 0);
    }
    ws_x7(n == 777 ? SP11_ALLY_DECORATE : n == 811 ? SP11_ALLY_COACH : SP11_ALLY_CHEER);
    ws_to(S_FAILED);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    if (n != 777) { ws_ext(X6_FIELD_BOOST_NEXT); ws_to(L(DONE)); }
    if (n == 913) {
        ws_x7(SP11_ALLY_FOCUS); ws_to(L(DRAGON));
        ws_say(0xE060);
        ws_jump(L(SAID));
        ws_label(DRAGON);
        ws_say(0xE061);
        ws_label(SAID);
        ws_wait_animation(6);
    } else {
        /* Coaching bypasses a substitute. Decorate already checked one
         * above, including Infiltrator. Neither move is blocked by Protect. */
        ws_g6_stat_flags(0x21, 1, n == 777 ? 2 : 1, L(2), L(3));
        ws_g6_stat_flags(0x21, n == 777 ? 4 : 2, n == 777 ? 2 : 1, L(4), L(5));
    }
    if (n != 777) { ws_ext(X6_FIELD_BOOST_NEXT); ws_to(L(DONE)); }
    ws_label(DONE);
    ws_jump(S_MOVE_END);
}
