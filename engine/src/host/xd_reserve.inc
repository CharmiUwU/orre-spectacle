#include "xd_move_pika.inc"
#include "xd_move_eevee.inc"
#include "xd_move_bash.inc"
#include "xd_move_cost.inc"
#include "xd_move_field.inc"
#include "xd_move_target.inc"
#include "xd_move_ally.inc"
#include "xd_move_swap.inc"
#include "xd_move_revive.inc"

/* This order mirrors the effect IDs in the expansion pack, independent of
 * controller move IDs and camera keys. Execute native, Max and Z overrides
 * first. Only ordinary move effects 700 through 738 enter this table. */
static void sp11_build_scripts(void)
{
    static const struct { u16 move; void (*build)(u32); } rows[] = {
        { 729, sp11_pika_build },
        { 730, sp11_pika_build },
        { 731, sp11_pika_build },
        { 732, sp11_pika_build },
        { 733, sp11_eevee_build },
        { 734, sp11_eevee_build },
        { 735, sp11_eevee_build },
        { 736, sp11_eevee_build },
        { 737, sp11_eevee_build },
        { 738, sp11_eevee_build },
        { 739, sp11_eevee_build },
        { 740, sp11_eevee_build },
        { 741, sp11_eevee_build },
        { 742, sp11_bash_build },
        { 747, sp11_cost_build },
        { 748, sp11_cost_build },
        { 750, sp11_target_build },
        { 752, sp11_field_build },
        { 753, sp11_target_build },
        { 756, sp11_field_build },
        { 775, sp11_cost_build },
        { 777, sp11_ally_build },
        { 810, sp11_field_build },
        { 811, sp11_ally_build },
        { 829, sp11_target_build },
        { 858, sp11_target_build },
        { 862, sp11_bash_build },
        { 863, sp11_revive_build },
        { 867, sp11_target_build },
        { 868, sp11_cost_build },
        { 880, sp11_swap_build },
        { 882, sp11_field_build },
        { 896, sp11_bash_build },
        { 897, sp11_bash_build },
        { 898, sp11_bash_build },
        { 899, sp11_bash_build },
        { 900, sp11_bash_build },
        { 912, sp11_bash_build },
        { 913, sp11_ally_build },
    };
    _Static_assert(sizeof rows / sizeof rows[0] == SP11_COUNT, "incomplete move scripts");
    for (u32 i = 0; i < SP11_COUNT; ++i) {
        gptr start = ws_begin();
        rows[i].build(rows[i].move);
        sp11_scripts[i] = ws_end(start);
    }
}

/* Each group owns sixteen subcommands under the existing X7 escape.
 * Older bytecode continues through the ordinary Gen 7 dispatcher. */
static int sp11_command(u32 pc, gptr attacker, gptr defender)
{
    u32 op = rd8(pc + 2);
    switch (op >> 4) {
    case 4: sp11_pika_cmd(pc, op, attacker, defender); return 1;
    case 5: sp11_eevee_cmd(pc, op, attacker, defender); return 1;
    case 6: sp11_bash_cmd(pc, op, attacker, defender); return 1;
    case 7: sp11_cost_cmd(pc, op, attacker, defender); return 1;
    case 8: sp11_field_cmd(pc, op, attacker, defender); return 1;
    case 9: sp11_target_cmd(pc, op, attacker, defender); return 1;
    case 10: sp11_ally_cmd(pc, op, attacker, defender); return 1;
    case 11: sp11_swap_cmd(pc, op, attacker, defender); return 1;
    case 12: sp11_revive_cmd(pc, op, attacker, defender); return 1;
    default: return 0;
    }
}
