/* Palafin's, Cramorant's, Eiscue's and Morpeko's in-battle forms (forms job 2, 2026-12-14: host/gen9_battleforms.inc):
 * their National numbers, the moves that matter, the forms' numbers (the 3DS games' form numbers, the pack's FORM
 * entries), and the names the harness's bridge gives the forms (MSG(0xC40 + n)), the battle showing the plain name */
enum { N9B_CRAMORANT = 845, N9B_EISCUE = 875, N9B_MORPEKO = 877, N9B_PALAFIN = 964, N9B_SURF = 57, N9B_DIVE = 291, N9B_AURA_WHEEL = 783 };
enum { G9B_HERO = 1, G9B_GULPING = 1, G9B_GORGING = 2, G9B_NOICE = 1, G9B_HANGRY = 1 };
/* the names the bridge gives the forms (the battle's own is the species' plain name) */
enum { M9B_FIRST = 0xC40, M9B_BRIDGE_HERO = M9B_FIRST, M9B_BRIDGE_GULPING, M9B_BRIDGE_GORGING, M9B_BRIDGE_NOICE, M9B_BRIDGE_HANGRY, M9B_LAST };
#define G9B_TEXTS \
    { M9B_BRIDGE_HERO, "PALAFIN-HERO" }, \
    { M9B_BRIDGE_GULPING, "CRAMORANT-GULPING" }, \
    { M9B_BRIDGE_GORGING, "CRAMORANT-GORGING" }, \
    { M9B_BRIDGE_NOICE, "EISCUE-NOICE" }, \
    { M9B_BRIDGE_HANGRY, "MORPEKO-HANGRY" },

