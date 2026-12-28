/* ---- under a ceiling ---- (part of gen8_dmxcloud.inc; the battle only)
 * Sword's giants stand in open stadiums: the whirl of the entrance, the red clouds and the storm over a giant have the sky to themselves. These
 * arenas have a ceiling. Battlefield row; how high its lowest part is over the giants' places, and over the whole hall with all that hangs from it
 * (beams, rails, lamps, cloth), in units, measured from the rooms' own triangles (rays straight up, every 4 and every 10 units). A ceiling over 340
 * is none for a giant: in 10591 camera lines of 1319 recorded battles the picture's upper edge reached 308 where the whirl stands, 183 in 99 of 100.
 * The Treasure Eatery (95) has its cloth between 51 and 68; its giants are made to fit under 66 (gen8_dmxwalls.inc).
 * Two things follow from it: the clouds' ring comes down (g8d_under_roof: the storm and the lightning stand in the same ring), and the whirl is laid
 * over the finished arena, before the Pokemon, instead of behind them at the end (host/xd_throw.inc).
 * COLO_DYNAMAX_ROOF=0: as if no arena had one, the way it was before: a ceiling cuts the whirl in a straight line and hides the clouds. */
static const struct { u8 row; u16 over, hall; } g8d_roofs[] = {
    { 8, 182, 182 }, { 9, 199, 194 }, { 11, 181, 181 }, { 12, 169, 158 }, { 15, 223, 223 }, { 16, 227, 227 }, { 18, 189, 189 },
    { 20, 190, 183 }, { 26, 120, 120 }, { 27, 120, 120 }, { 34, 220, 174 }, { 35, 252, 92 }, { 46, 344, 314 }, { 48, 139, 137 },
    { 68, 204, 204 }, { 69, 177, 129 }, { 94, 156, 156 }, { 95, 55, 42 }, { 106, 310, 288 },
};
/* how high the ceiling of this arena is over the giants (hall: the lowest thing that hangs from it anywhere), 0: it has none */
static f32 g8d_roof(int hall)
{
    static u32 was = 0xFFFFFFFFu;
    static f32 roof[2];
    const u32 row = fightFloor_GetFightFloorDataId(0);
    if (row != was) {
        const char* e = getenv("COLO_DYNAMAX_ROOF");
        was = row; roof[0] = roof[1] = 0.0f;
        for (u32 i = 0; i < sizeof g8d_roofs / sizeof *g8d_roofs && !(e && *e == '0'); i++)
            if (g8d_roofs[i].row == row) { roof[0] = g8d_roofs[i].over; roof[1] = g8d_roofs[i].hall; }
        if (roof[0] > 0.0f) G8D_LOG("gen8: dynamax: battlefield row %u has a ceiling: %.0f over the giants, %.0f at its lowest\n", row, (double)roof[0], (double)roof[1]);
    }
    return roof[hall ? 1 : 0];
}
f32 colo_battle_roof(void) { return g8d_roof(1); }          /* (port_src/xd/dmxlayer.inc, dxl_ceiling) */
/* A ring of clouds that would be in the ceiling comes down as far as it must (its puffs reach .375 of its radius over its middle, .42 under it).
 * Where the body then sticks into it, it grows wider, by a third at most, so that the puffs go round the head and not through it. top: the body's */
static void g8d_under_roof(f32* ring, f32 top)
{
    const f32 roof = g8d_roof(0), r = ring[3];
    if (roof <= 0.0f || ring[1] + 0.375f * r + 1.0f <= roof) return;
    const f32 low = roof - 1.0f - 0.8f * r;      /* (their underside then) */
    const f32 in = top > low ? fminf(1.0f, (top - low) / r) : 0.0f;
    ring[3] = r * (1.0f + 0.35f * in);
    ring[1] = roof - 1.0f - 0.375f * ring[3];
}
/* (port_src/xd/dmxlayer.inc) The dark cone under Max Lightning's cloud only as it is seen from beneath or within. 0: from everywhere (COLO_DYNAMAX_HOOD=0) */
u32 colo_dynamax_hood(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_DYNAMAX_HOOD"); on = !(e && *e == '0'); }
    return (u32)on;
}
/* ... and the black hall round its target so wide that its outline stays beside the picture. 0: as in the script (COLO_DYNAMAX_HALL=0) */
u32 colo_dynamax_hall(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_DYNAMAX_HALL"); on = !(e && *e == '0'); }
    return (u32)on;
}
/* (port_src/xd/dmxlayer.inc) The terrains' puffs and flashes end softly where they meet the floor. 0: cut by it, as before (COLO_TERRAIN_PUFF=0) */
u32 colo_terrain_puff(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_TERRAIN_PUFF"); on = !(e && *e == '0'); }
    return (u32)on;
}
/* (port_src/xd/dmxlayer.inc) The terrains' light: two shells that grow over the whole stadium in two seconds and fade as they pass its stands.
 * 0: as the script has it (COLO_TERRAIN_SHELL=0). 1: soft where they meet the room, and gone with the terrain's own text. */
u32 colo_terrain_shell(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_TERRAIN_SHELL"); on = !(e && *e == '0'); }
    return (u32)on;
}
