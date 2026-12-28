/* A look's own attack motions: which of its two blows, or of its two shots, a move is shown with, and how far its body is turned while a motion holds the
 * face aside of its heading (included by pokemonscale.c; asked by host/moves_fx.inc and by modelUpdateTransform).
 *
 * The models have the motions of the games they come from, and those are not alike: one of two blows may be a bite that goes straight ahead, and the other a
 * whirl that strikes with the tail and shows the target the back. The games' own scripts say for a move whether it is struck with the body, a fist, a leg, the
 * tail or the teeth, and the models' own controllers which blow that is for them. So:
 *   - a blow with the tail or a leg is the one the game takes, even where it turns the back to the target: that is how it strikes;
 *   - for every other move, where one of the two turns the face away from the target as it lands (by over 45 degrees, and by 30 more than the other does), it
 *     is the other one. A shot that leaves a hand, a tail or a hose stretched out to the target is as good as straight, up to the same 45 degrees;
 *   - else the one the game takes for that part of the body, or the shot it holds for a ray; and where the game names nothing in particular, either will do.
 * Measured off the packs' models, over all looks and all moves: the face is over 45 degrees aside in 5 of 100 blows (15 by the move's number alone), over 90 in
 * 2 (6), and over 45 in 1 of 200 shots (6). Most looks of Legends: Z-A have one blow; a pack may bring their game's rush at the target as the second one:
 * their rows name for it the moves of the whole body, or those of body, fist, leg and teeth. Those whose first blow is as good have the rush for the moves
 * that the game itself shows with it (PICK_RUSH), and the first one for all others. Where there is no second one, nobody asks. */
typedef struct { u16 species, form, blows, shots; } AttackRow;       /* a bit for each part of the body that the second one is for, */
enum { PICK_RUSH = 0x0800, PICK_UNTOLD = 0x1000, PICK_FIRST = 0x2000, PICK_SECOND = 0x4000, PICK_SWORD = 0x8000 };   /* (no controller of its own; the other one turns away; a bit for each of Sword's numbers) */
static const AttackRow attack_rows[] = {
#include "attackpicks.inc"
};
/* what a move is struck with: low four bits by Scarlet's scripts (1 a blow, 2 the second one, 5 body, 6 fist or claw, 7 leg, 8 tail, 9 teeth, horn or beak; 3 a
 * shot, 10 one that is held, 4 a roar), high four bits by Sword's, from 30 on (32 body, 33 fist, 34 leg, 35 tail, 36 teeth, 37 horn; 38 a ray, 39 the voice, 40 powder, 41 a shot) */
static const u8 attack_kinds[] = {
#include "attackkinds.inc"
};
/* The moves that Legends: Z-A shows with the rush, by its own scripts: 1 those that play it whoever uses them (Take Down, Double-Edge, Flare Blitz), 0 those of the body
 * (Tackle, Quick Attack, Body Slam), for which each look's controller has the rush or the first blow (bit 5 of its row). COLO_ATTACK_RUSH=0: the first blow for all */
static const struct { u16 move; u8 always; } attack_rushes[] = {
#include "attackrushes.inc"
};
static int rushes(u32 row, u32 nat)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_ATTACK_RUSH"); on = !(e && *e == '0'); }
    for (size_t i = 0; on && i < sizeof attack_rushes / sizeof *attack_rushes; i++)
        if (attack_rushes[i].move == nat) return attack_rushes[i].always || row >> 5 & 1;
    return 0;
}
/* The shots whose mouth, wing or whole body goes past the target together with the face, for as long as they last: from which frame of the motion the body
 * turns, is turned, turns back and is back. Those that sweep across the target, whirl, or aim with an arm, a hose or a flower are right as they are */
static const struct { u16 species, form; u8 section; s8 left; u8 at[4]; } attack_turns[] = {
#include "attackturns.inc"
};
/* The looks that wait with the face aside of their heading, by 20 degrees and more, as in the games they come from (Mawile, Toxtricity, Mega Sceptile): the
 * heading is on the target all the same, and in most of their attacks the face comes round to it */
static const struct { u16 species, form; s16 left; } attack_rests[] = {
#include "attackrests.inc"
};
/* a look's row in one of them + 1, -1 none (a model's own is 0 until somebody asks) */
#define LOOK_ROW(rows, pkx) look_row((const u8*)(rows), sizeof *(rows), sizeof (rows) / sizeof *(rows), pkx)
static s16 look_row(const u8* rows, size_t each, size_t n, u32 pkx)
{
    const int form = pkx >= FORM_ALIAS && pkx < MODEL_ALIAS;
    if (!pkx || pkx >= MODEL_ALIAS) return -1;
    for (size_t i = 0; i < n; i++) {
        const u16* r = (const u16*)(rows + i * each);           /* (species and form come first in all) */
        if (form ? r[1] && colo_pack_looks_form(r[0], r[1]) == pkx - FORM_ALIAS + 1 : !r[1] && species_model(r[0]) == pkx) return (s16)(i + 1);
    }
    return -1;
}
static Model* look_model(gptr model)
{
    for (int i = 0; model && i < MAX_MODELS; i++) if (models[i].model == model) return models + i;
    return NULL;
}
/* 0: its first one, 1: its second, -1: either. nat: the move's national number, 0 where it has none (a Z-Move, a Max Move) */
int colo_model_attack(gptr model, int shot, u32 nat)
{
    Model* m = look_model(model);
    if (m && !m->attack) m->attack = LOOK_ROW(attack_rows, m->pkx);
    const u32 row = !m || m->attack < 0 ? 0 : shot ? attack_rows[m->attack - 1].shots : attack_rows[m->attack - 1].blows;
    if (!shot && row & PICK_RUSH) return rushes(row, nat);
    const u32 kind = nat < sizeof attack_kinds ? attack_kinds[nat] : 0, scarlet = kind & 15, sword = kind >> 4;
    const int by_sword = (row & PICK_SWORD) != 0, behind = !shot && (by_sword ? sword == 5 || sword == 6 : scarlet == 7 || scarlet == 8);
    const int faces = row & PICK_SECOND ? 1 : row & PICK_FIRST ? 0 : -1;
    int named = -1;
    if (by_sword) { if (shot ? sword >= 9 && sword <= 13 : sword >= 3 && sword <= 8) named = row >> (sword - 1) & 1; }
    else if (shot) { if (scarlet == 10) named = 1; }
    else if (scarlet == 2) named = 1;
    else if (scarlet >= 5 && scarlet <= 9 && row && !(row & PICK_UNTOLD)) named = row >> scarlet & 1;
    return named >= 0 && (faces < 0 || behind) ? named : faces;
}
/* How far a battle model is turned to its left now, past its heading, in radians; its heading itself is not touched. A motion that is cut short leaves the
 * body to come back by eight degrees a tick, a little over the quickest of the turns. COLO_ATTACK_TURNS=0: as the motion has it */
extern f32 GSmodelGetAnimFrame(gptr model);
f32 colo_model_turn(gptr model)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_ATTACK_TURNS"); on = !(e && *e == '0'); }
    Model* m = on ? look_model(model) : NULL;
    if (m && !m->turn) m->turn = LOOK_ROW(attack_turns, m->pkx);
    if (!m || m->turn < 0) return 0.0f;
    const gptr seq = pose_sequence(model);
    const u8* at = attack_turns[m->turn - 1].at;
    f32 u = 0.0f;
    if (seq && rd8(seq + 0x52) == attack_turns[m->turn - 1].section) {
        const f32 f = GSmodelGetAnimFrame(model);
        u = fmaxf(0.0f, fminf(1.0f, f < at[1] ? (f - at[0]) / (f32)(at[1] - at[0]) : (at[3] - f) / (f32)(at[3] - at[2])));
    }
    const u32 now = colo_retrace_count();
    const f32 want = (f32)attack_turns[m->turn - 1].left * u * u * (3.0f - 2.0f * u), most = 8.0f * (f32)(now - m->turned_at < 10 ? now - m->turned_at : 10);
    m->turned = fmaxf(m->turned - most, fminf(m->turned + most, want));
    m->turned_at = now;
    return 0.0174532925f * m->turned;
}
/* How far to its left of its heading the face of a battle model stands while it waits, in radians. Whoever tells by a head's pose at rest where it looks later
 * (host/move_points.inc, mvpt_rests) took it to look at the target then: with Mega Sceptile, side on at rest, every shot that goes straight ahead was one whose
 * face turns away, and the light at its mouth stayed behind. COLO_ATTACK_RESTS=0: as if all looked ahead */
f32 colo_model_rest(gptr model)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_ATTACK_RESTS"); on = !(e && *e == '0'); }
    Model* m = on ? look_model(model) : NULL;
    if (m && !m->rest) m->rest = LOOK_ROW(attack_rests, m->pkx);
    return m && m->rest > 0 ? 0.0174532925f * attack_rests[m->rest - 1].left : 0.0f;
}
