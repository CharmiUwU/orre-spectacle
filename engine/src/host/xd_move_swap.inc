/* Shed Tail (880). Use XD's own Substitute and its replacement prompt. The
 * half-HP payment and the quarter-HP shield both belong to the outgoing
 * Pokemon. Only the shield survives the switch, including damage to it
 * from the existing Pursuit rule. */
enum { SP11_SWAP_CHECK = 176, SP11_SWAP_PAY, SP11_SWAP_LEAVE, SP11_SWAP_PASS };

static void sp11_swap_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    (void)defender;
    if (op == SP11_SWAP_CHECK || op == SP11_SWAP_PAY) {
        Battler a; read_battler(attacker, &a);
        u32 cost = (a.max_hp + 1) / 2;
        if (op == SP11_SWAP_CHECK) {
            x7_branch(pc, a.hp <= cost || substitute(attacker));
            return;
        }
        /* WS_MIGAWARI made and sized the shield, but its ordinary cost
         * is only a quarter. Replace the pending loss before WS_HP_DEC. */
        wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, cost);
        if (logging()) colo_log("gen9: Shed Tail cost %u from %u/%u, shield %d\n",
                                cost, a.hp, a.max_hp, fightOutPokemonGetJoutaiMigawariHp(attacker));
    } else if (op == SP11_SWAP_LEAVE) {
        pc_set(pc + 3);
        g4.pivoted = 1;
        held_item_check(attacker);   /* e.g. Sitrus Berry, before Regenerator */
        went_back_trainer(attacker);
        return;
    } else if (op == SP11_SWAP_PASS) {
        /* WS_APPEAR_EFFECT_INIT saved the outgoing battler. This is the
         * same copy XD reads in fightSeqIrekaeInit for Baton Pass. */
        extern gptr fightTrainer_GetFightoutPokemonBuffPtr(gptr trainer);
        gptr trainer = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, attacker);
        gptr saved = trainer ? fightTrainer_GetFightoutPokemonBuffPtr(trainer) : 0;
        if (saved && fightOutPokemonGetJoutaiMigawariHp(saved) > 0)
            copy_joutai(attacker, saved, 0x14);
        if (logging()) colo_log("gen9: Shed Tail passed shield %d\n",
                                fightOutPokemonGetJoutaiMigawariHp(attacker));
    }
    pc_set(pc + 3);
}

static void sp11_swap_build(u32 n)
{
    enum { PURSUIT = 53, PURSUIT_NEXT };
    (void)n;
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_jump_if_cannot_switch(B_ATTACKER, S_FAILED_AFTER_ANNOUNCING, 0);
    ws_x7(SP11_SWAP_CHECK); ws_to(S_FAILED_AFTER_ANNOUNCING);
    ws_create_substitute();
    ws_jump_if_byte(0, A_RESULT, 1, S_FAILED_AFTER_ANNOUNCING);
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_x7(SP11_SWAP_PAY);
    ws_set_word_bits(A_FLAGS, 0x100120);   /* past the shield, no Bide or hit credit */
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_say(0xE070);
    ws_x7(SP11_SWAP_LEAVE);
    ws_say(M_WENT_BACK);

    /* The existing U-turn switch order, with no damaging-hit callbacks. */
    ws_ext(X_PURSUIT_BEGIN);
    ws_set_byte(A_LOOP, 0);
    ws_set_byte(A_LOOP_END, 8);
    ws_label(PURSUIT);
    ws_check_pursuit_switch(L(PURSUIT_NEXT));
    ws_swap_attacker_and_defender();
    ws_check_destiny_bond();
    ws_call_sequence(S_PURSUIT_HIT);
    ws_swap_attacker_and_defender();
    ws_label(PURSUIT_NEXT);
    ws_add_byte(A_LOOP, 1);
    ws_jump_if_byte(3, A_LOOP, 8, L(PURSUIT));
    ws_ext(X_PURSUIT_END); ws_to(S_MOVE_END);
    ws_select_replacement_battler(B_ATTACKER, S_MOVE_END);
    ws_apply_switch_out_ability(B_ATTACKER);
    ws_compat_wait_state();
    ws_buffer_switch_name(B_ATTACKER, 2);
    ws_return_battler_to_ball(B_ATTACKER);
    ws_load_switched_battler(B_ATTACKER);
    ws_initialize_switched_battler(B_ATTACKER, 0);  /* fresh stages and volatiles */
    ws_x7(SP11_SWAP_PASS);
    ws_buffer_low_hp_message(B_ATTACKER);
    ws_print_message_from_table(T_SWITCH_IN_MESSAGES);
    ws_animate_switch_in(B_ATTACKER, 1);  /* draw XD's doll if the shield survived */
    ws_wait_message(0);
    ws_compat_wait_state();
    ws_apply_switch_in_effects(B_ATTACKER);
    ws_jump(S_MOVE_END);
}
