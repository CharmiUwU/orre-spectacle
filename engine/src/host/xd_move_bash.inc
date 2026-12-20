/* XD reserve attacks. The row supplies accuracy, effect chance and flags. */
enum { SP11_BASH_RUSH = 96 };

/* Keep XD's double-strike protocol (effects 44/29): one accuracy roll and
 * one PP, but a fresh critical, damage, effect and contact pass per hit.
 * The ordinary player consumes the second animation cue in the same use.
 * Roll flinch inside the loop, not once after the two hits as Twineedle
 * rolls its poison. No additional hit for Skill Link or Parental Bond. */
static void sp11_bash_double(void)
{
    enum { TOP = 1, STRIKE, BETWEEN, AVOID, RESULT, FINISH,
           HIT_COUNT = A_WKC - 1, GM_HITS = 0x4E3A, SLEEP_TALK = 214 };
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_choose_multi_hit_count(2);
    ws_reset_multi_hit_message();
    ws_label(TOP);
    ws_get_status_halfword(7, 0, 0, 0x38, 0, A_HALF);
    ws_jump_if_halfword(0, A_HALF, SLEEP_TALK, L(STRIKE));
    ws_jump_if_condition(B_ATTACKER, J_SLEEP, L(RESULT));
    ws_label(STRIKE);
    ws_reset_move_state();
    ws_set_byte(EFFECT_BYTE, 0);
    ws_calculate_critical();
    ws_calculate_damage();
    ws_calculate_type_effectiveness();
    ws_get_status_byte(7, 0, 0, 0x3D, 0, A_BYTE);
    ws_jump_if_byte(0, A_BYTE, 0, L(AVOID));
    ws_adjust_damage();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_compat_effectiveness_sound();
    ws_animate_damage(B_DEFENDER);
    ws_compat_wait_state();
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_critical_message();
    ws_wait_message(0x40);
    ws_added(ME_FLINCH);
    ws_add_byte(HIT_COUNT, 1);
    ws_set_byte(A_BYTE + 1, 0x46);
    ws_get_status_byte(7, 0, 0, 0x3B, A_BYTE + 1, A_BYTE);
    ws_jump_if_byte(0, A_BYTE, 1, L(RESULT));
    ws_jump_if_fainted(B_DEFENDER, L(RESULT));
    ws_repeat_multi_hit(L(BETWEEN));
    ws_jump(L(RESULT));
    ws_label(BETWEEN);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_set_byte(A_WKC, 0);
    ws_finish_move_effects(2, 0x10);
    ws_jump_if_fainted(B_ATTACKER, L(AVOID));
    ws_jump(L(TOP));
    ws_label(AVOID);
    ws_play_animation(B_DEFENDER, 0x17, 0);
    ws_label(RESULT);
    ws_print_result_message();
    ws_wait_message(0x50);
    ws_get_status_byte(7, 0, 0, 0x3D, 0, A_BYTE);
    ws_jump_if_byte(0, A_BYTE, 0, L(FINISH));
    ws_set_status_byte(7, 0, 0, 0x5E, 0, HIT_COUNT);
    ws_print_message(GM_HITS);
    ws_wait_message(0x40);
    ws_label(FINISH);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_set_byte(A_WKC, 0);
    ws_finish_move_effects(2, 0x10);
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    ws_set_byte(A_WKC, 2);
    ws_finish_move_effects(1, 0);
    ws_set_byte(A_WKC, 4);
    ws_finish_move_effects(0, 0);
    ws_end_move();
}

static void sp11_bash_after_rush(void) { ws_x7(SP11_BASH_RUSH); }

static void sp11_bash_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    (void)defender;
    if (op == SP11_BASH_RUSH && attacker && landed() && alive(attacker)) {
        Volatile* v = vol(attacker);
        if (v) {
            v->sp11_bash_rush = 2;   /* clears at next action or the following turn's end */
            if (logging()) colo_log("gen9: Glaive Rush exposed %08x\n", attacker);
        }
    }
    pc_set(pc + 3);
}

static void sp11_bash_build(u32 n)
{
    if (n == 742) { sp11_bash_double(); return; }
    if (n == 862) { ws_hit(sp11_bash_after_rush); return; }
    if (n >= 896 && n <= 900) {
        /* Native status roll: burn, sleep, poison, paralysis, confusion.
         * Shield Dust, Covert Cloak, Sheer Force, Serene Grace and substitute
         * all use the same checks as other attacks with a secondary effect. */
        static const u8 effect[] = { ME_BURN, 1, 2, ME_PARALYSIS, 7 };
        ws_set_byte(EFFECT_BYTE, effect[n - 896]);
    }
    ws_jump(S_HIT);   /* includes 912, whose power is computed on each hit */
}
