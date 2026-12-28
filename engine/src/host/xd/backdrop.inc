/* The stage while a move plays (port_src/xd/backdrop.inc): the switch, and who belongs to the stage. */
s32 colo_backdrop_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_BACKDROP"); on = !(e && *e == '0'); }
    return on;
}
/* the Dynamax entrance plays from a file of its own (xd_throw.inc): its script's stage colour and strength (eg_ball01's c333) stand
 * there picture by picture; i: red, green, blue, strength */
f32 colo_backdrop_entrance(u32 i)
{
    if (!xdm.active || !xdm.rig || xdm.frame < 0 || xdm.frame >= 1036 || !xdmax_polish()) return 0.0f;
    return xdm.cameras[0][xdm.frame].back[i & 3];
}
/* a trainer's model (the battle grid: 4 rows of {trainer, Pokemon, Pokemon, -}): darkened and coloured with the stage of a move, and
 * gone when it goes; a Pokemon never is */
s32 colo_backdrop_trainer(gptr model)
{
    for (int row = 0; row < 4; row++)
        if (model && dxh_model_of_seq(rd32(0x80478170u + 16 * row)) == model) return 1;
    return 0;
}
