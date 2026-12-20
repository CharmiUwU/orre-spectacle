/* Pikachu's four partner attacks use the standard hit scripts built in
 * g6_build_scripts(). The Gen 7 data supplies Zippy Zap's forced critical,
 * Splishy Splash's paralysis and Floaty Fall's flinch. g7_power() handles
 * both partners' friendship moves at damage time. */
static void sp11_pika_build(u32 n)
{
    ws_jump(g6_scripts[n - G6_FIRST_MOVE]);
}

/* The common dispatcher reserves a command range for each family.
 * These moves need no additional bytecode. */
static void sp11_pika_cmd(u32 pc, u32 op, gptr attacker, gptr defender)
{
    (void)op; (void)attacker; (void)defender;
    pc_set(pc + 3);
}
