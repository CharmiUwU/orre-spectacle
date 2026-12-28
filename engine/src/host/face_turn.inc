/* Two against two: who attacks and whom it is for face one another (included by gen8_dmxfx.inc).
 *
 * XD stands everybody straight over the field, and one of the other lane is up to 37 degrees beside the way they look then. Sword's ordinary moves turn their actors
 * themselves (move_doubles.inc). Here are the others: the Max Moves (dxh_face, gen8_dmxfx.inc), the moves that XD plays itself, and a Z-Move's last view, which is
 * the battle's own (zfx_leave, xd_zfx.inc). Both turn about their own feet at the cut to the attack's first shot and back at the cut after its last one, so that
 * neither turn is seen, and everything that is fixed to a body or goes the way it looks goes with it: XD's shots, blows and light all take their place and
 * their turn from the sequence that is turned here. */
extern void Sequence_GetRotation(gptr seq, gptr rot);
extern void Sequence_SetRotation(gptr seq, gptr rot);
static int mvfx_log(void);      /* (host/moves_fx.inc) */
typedef struct { gptr out[2], seq[2]; f32 was[2][3], set[2]; } FaceTurn;
/* more: the attack strikes this one too, and its user looks between the two. The bits of who has been turned */
static int face_turn(FaceTurn* t, gptr a, gptr b, gptr more)
{
    f32 p[3][3];
    int any = 0;
    memset(t, 0, sizeof *t);
    const gptr seq[2] = { a ? fightOutPokemon_GetSequencePtr(a) : 0, b ? fightOutPokemon_GetSequencePtr(b) : 0 };
    if (a == b || !g6_is_doubles() || !dxh_pos(seq[0], p[0]) || !dxh_pos(seq[1], p[1])) return 0;
    const int two = more && more != a && more != b && dxh_pos(fightOutPokemon_GetSequencePtr(more), p[2]);
    for (int i = 0; i < 2; i++) {
        const int half = two && !i;
        const f32 dx = (half ? 0.5f * (p[1][0] + p[2][0]) : p[!i][0]) - p[i][0], dz = (half ? 0.5f * (p[1][2] + p[2][2]) : p[!i][2]) - p[i][2];
        Sequence_GetRotation(seq[i], dxh.scratch);
        for (int k = 0; k < 3; k++) t->was[i][k] = rdf32(dxh.scratch + 4 * k);
        const f32 by = remainderf(atan2f(dx, dz) - t->was[i][1], 6.2831853f);
        if (dx * dx + dz * dz < 1.0f || !(fabsf(by) > 0.002f)) continue;
        t->out[i] = i ? b : a; t->seq[i] = seq[i]; t->set[i] = t->was[i][1] + by;
        wrf32(dxh.scratch + 4, t->set[i]);
        Sequence_SetRotation(seq[i], dxh.scratch);
        any |= 1 << i;
    }
    return any;
}
/* (by the Pokemon: a change of form in between has put another model there, turned as the first one was) */
static int face_back(FaceTurn* t)
{
    int any = 0;
    for (int i = 0; i < 2; i++) {
        const gptr seq = t->out[i] ? fightOutPokemon_GetSequencePtr(t->out[i]) : 0;
        t->out[i] = 0;
        if (!seq || rd32(seq + 8) != 1) continue;
        Sequence_GetRotation(seq, dxh.scratch);
        if (fabsf(remainderf(rdf32(dxh.scratch + 4) - t->set[i], 6.2831853f)) > 0.01f) continue;      /* (another one has come, or something else has turned it) */
        for (int k = 0; k < 3; k++) wrf32(dxh.scratch + 4 * k, t->was[i][k]);
        Sequence_SetRotation(seq, dxh.scratch);
        any |= 1 << i;
    }
    return any;
}

/* ---- until the battle's next shot ----
 * XD's own animation of a move (Spider Web, Secret Power, the Shadow moves) is a sequence of the user's, kind 1 (3: all of it in one), and then one of each target's,
 * kind 2. Each begins with a shot of its own, and all shots of the battle's camera begin in one place (ClearCameraState, which tells colo_battle_shot). So
 * they turn there: not as the script asks for the animation, up to a few ticks before that, when they still stand in the picture of the shot before. The first
 * shot of anything else turns them back. COLO_MOVE_FACE_OWN=0: straight on, as before.
 * What an attack has done to one of the two is told in the next picture of the same one (kind 4: a condition, a change of its stats), and by chance XD's view for
 * that lies right beside the one before: then he would be seen turning round in a picture that hardly moved, so he goes on facing the other in that one too. */
static struct { FaceTurn t, again; gptr user, tgt, more; int waits, late, same; } face_own;    /* late: a shot has begun, but a script still has the picture; same: 1 + whose next picture it is */
static void face_let(void) { face_own.late = face_own.same = 0; face_back(&face_own.t); }
static void face_hold(gptr a, gptr b) { face_let(); face_turn(&face_own.t, a, b, 0); }
/* by how much this one is turned now */
static f32 face_held(gptr out)
{
    for (int i = 0; i < 2; i++) if (out && face_own.t.out[i] == out) return face_own.t.set[i] - face_own.t.was[i][1];
    return 0.0f;
}
/* this waza's animation, XD's own, is about to start (WS_WAZA_EFFECT) */
static void face_own_next(u32 waza, gptr user, gptr tgt)
{
    gptr foes[2] = { 0, 0 };
    face_own.waits = 0;
    if (!user || !tgt || user == tgt || !g6_is_doubles() || dmh_off("COLO_MOVE_FACE_OWN")) return;
    const u32 range = wazaGetStatus(0, waza, 5, 0) & 0xFFu;      /* (4: both foes, 6: and the partner) */
    const int both = (range == 4 || range == 6) && enemies_of(user, foes) == 2 && (tgt == foes[0] || tgt == foes[1]);
    face_own.user = user; face_own.tgt = tgt; face_own.more = both ? foes[tgt == foes[0]] : 0; face_own.waits = 1;
}
gptr colo_shot_asks;      /* the sequence that is being started with a shot (host/battlespeed.c), 0: none */
void colo_face_shot(void)
{
    extern u8 colo_mega_camera_scripted;
    extern int colo_weather_view(gptr waza);                     /* (host/xd/battleshot.inc: a view of everybody) */
    const gptr seq = colo_shot_asks;
    const u32 kind = seq ? rd8(seq + 0xE) : 0;
    const int own = kind >= 1 && kind <= 3;
    if (own && !face_own.waits) return;                          /* (the target's, after the user's) */
    if (colo_mega_camera_scripted) { face_own.late = 1; return; }
    const gptr of = kind == 4 ? rd32(seq + 0x24) : 0;
    const int same = !of || colo_weather_view(seq) ? 0 : face_own.t.out[0] && face_own.t.seq[0] == of ? 1 : face_own.t.out[1] && face_own.t.seq[1] == of ? 2 : 0;
    if (same) face_own.again = face_own.t;
    face_let();
    face_own.same = same;
    if (!own) return;
    face_own.waits = 0;
    if (face_turn(&face_own.t, face_own.user, face_own.tgt, face_own.more) && mvfx_log())
        colo_log("face: a move of the game's own, sequence %u kind %u: the user turns %.1f degrees, its target %.1f\n", rd16(seq + 0xC), kind,
                 face_own.t.out[0] ? (double)((face_own.t.set[0] - face_own.t.was[0][1]) * 57.29578f) : 0.0,
                 face_own.t.out[1] ? (double)((face_own.t.set[1] - face_own.t.was[1][1]) * 57.29578f) : 0.0);
}
/* the picture is the battle's (colo_battle_hold, each tick that no script has it), seen from here */
void colo_face_shown(gptr eye)
{
    static f32 last[2];
    const f32 now[2] = { rdf32(eye), rdf32(eye + 8) };
    f32 p[3];
    if (face_own.late) face_let();
    if (face_own.same) {      /* (less than 30 degrees round him from where it was seen from) */
        FaceTurn* t = &face_own.again;
        if (dxh_pos(t->seq[face_own.same - 1], p) && fabsf(remainderf(atan2f(now[0] - p[0], now[1] - p[2]) - atan2f(last[0] - p[0], last[1] - p[2]), 6.2831853f)) < 0.52f) {
            for (int i = 0; i < 2; i++) {
                if (!t->out[i] || fightOutPokemon_GetSequencePtr(t->out[i]) != t->seq[i]) { t->out[i] = 0; continue; }
                Sequence_GetRotation(t->seq[i], dxh.scratch);
                wrf32(dxh.scratch + 4, t->set[i]);
                Sequence_SetRotation(t->seq[i], dxh.scratch);
            }
            face_own.t = *t;
        }
        face_own.same = 0;
    }
    last[0] = now[0]; last[1] = now[1];
    for (int i = 0; i < 2; i++) {      /* (Transform: who comes out of the light is another sequence, and looks where the one before did) */
        const gptr seq = face_own.t.out[i] ? fightOutPokemon_GetSequencePtr(face_own.t.out[i]) : 0;
        if (!seq || seq == face_own.t.seq[i] || rd32(seq + 8) != 1) continue;
        face_own.t.seq[i] = seq;
        Sequence_GetRotation(seq, dxh.scratch);
        if (fabsf(remainderf(rdf32(dxh.scratch + 4) - face_own.t.was[i][1], 6.2831853f)) > 0.01f) continue;
        wrf32(dxh.scratch + 4, face_own.t.set[i]);
        Sequence_SetRotation(seq, dxh.scratch);
    }
}
