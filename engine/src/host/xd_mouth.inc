/* The mouth of a converted trainer (COLO_TRAINER_LIST, host/xd/harness.inc), and what else moves in the face when (included by host/xd_blink.inc).
 * These models have a whole mouth, teeth and tongue with it, and joints for the jaw, the lips and their corners, but no motion for it: it was always shut. What this model's own
 * mouth can do lies beside its battle file (lips.bin, made by builders/masters-faces): eight shapes (open, wide, narrow, a smile, corners down, the upper lip raised, lips pressed
 * together, brows up), each a way and a turn for up to 24 joints. How the source games' own trainers move theirs is in one file for all above the folders (mouths.bin,
 * beside hands.bin): tick by tick how strong each shape is, and what the eyes do meanwhile (open without a blink, half shut, shut, startled, laughing).
 *   In a Z-Move dance and the Dynamax throw it is the clip of that dance, at the tick the body has. A throw has its own by the clock of the body's motion, and goes on into the
 * view of the face that follows it. A command is called as the line of the move opens, in one of seven ways and never twice in the same; one is called back with the line that says
 * so; a Mega Evolution begins with a word and ends with a proud smile. After the call a battle opens with comes a greeting, when the camera has come round to the trainer.
 *   A blow that takes two fifths of the HP of one of their Pokemon, or fells it, startles them: their eyes fly open, and they are troubled for a while. One that takes a twelfth is a short
 * word of worry, less than that is nothing to them. When it is one of the other side's they are glad for a moment. The loser is startled, bites their lips and casts their eyes down; the
 * winner laughs in the last view, which is theirs. While a choice is awaited and all stand still a trainer looks aside at one of the others or down at their own Pokemon, behind a blink and not
 * more than once in ten seconds.
 *   One thing goes over into the next within a few ticks. Only the matrices of a draw are changed and put back after it, as in host/sleep_eyes.inc, after whatever else has posed
 * the body; the chances are of a stream of its own, as those of the blinks are, so the battle and its cameras go the same way with it and without. A model without a table keeps its
 * mouth shut, its eyes still go along; without the common file all is as with the switch off.
 * COLO_TRAINER_MOUTHS=0: off, faces as before. COLO_TRAINER_MOUTHS_LOG=1: each of these moments. */
enum { MTH_MOVED = 24, MTH_LIVE = 48, MTH_SHAPES = 8, MTH_ROW = 10, MTH_CLIPS = 128, MTH_ROWS = 60000 };
enum { MTH_OPEN, MTH_WIDE, MTH_NARROW, MTH_SMILE, MTH_FROWN, MTH_TEETH, MTH_PRESSED, MTH_BROWS };
enum { MTH_THROWN = 51, MTH_COMMAND, MTH_THROW, MTH_WIN, MTH_WON, MTH_LOSE, MTH_LOST, MTH_BACK, MTH_START, MTH_JOY, MTH_WORRY, MTH_ENTER, MTH_GIRLS = 28 };      /* the clips after the dances' (0 to 50); a girl's own is so many further on, where there is one */
enum { MTH_ONCE, MTH_LOOP, MTH_INTO, MTH_HOLD };                                          /* the kinds of clip: once; again and again; once and into the next one; its last row for as long as the body holds */
enum { MTH_EYES_OWN, MTH_EYES_OPEN, MTH_EYES_HALF, MTH_EYES_SHUT, MTH_EYES_WIDE, MTH_EYES_GLAD };
enum { MTH_CALM = -1, MTH_TROUBLED = -2, MTH_PLEASED = -3, MTH_PROUD = -4 };              /* (what the mouth does when no clip runs. Proud: the smile alone, the eyes stay resolute) */
enum { MTH_IN = 4, MTH_OUT = 8, MTH_SLOW = 14 };                                         /* the ticks from one thing to the next: into a clip, out of it, from one mood to another */
enum { MTH_CALLS = 7 };
enum { MTH_LIGHT = 1, MTH_HARD, MTH_FELLED };                                             /* how hard a blow was */
static struct { int state, clips; s32 clip[MTH_CLIPS][3]; s8 *rows; } mtf;                /* the common file (1 here, -1 not): each clip's first row, its ticks, its kind */
static struct MthTrainer {
    int joints, moved; s32 joint[MTH_MOVED], up[MTH_MOVED]; f32 to[MTH_SHAPES][MTH_MOVED][6];      /* the table: the model's joints, those that move */
    int n; u32 bound; struct { gptr at, up; s16 over, own; } live[MTH_LIVE];              /* the same in the model as it is now and what hangs on them. over: the one above it in this list, or -1; own: its place in the table, or -1 */
    f32 now[MTH_SHAPES], from[MTH_SHAPES]; int source, any; u32 since; f32 len;           /* how strong each shape is; what it comes from, and since when */
    int clip, girl, says, section, moves, row, eyes, won, ended; u32 begun; f32 frame;
    int mood, asked; u32 mood_until, struck, fell, hands, seed, glance_at; int glance;
} mth[BLK_TRAINERS];
static struct MthTold { int clip, own, other; u32 clip_at, other_at, lost_at; gptr struck; s32 lost; } mth_told[2];      /* what the battle has told each side's trainer */
static u32 mth_busy;                                                                      /* the last tick something happened on the field */

static int zdance_now(gptr root, int *tick);                                              /* (host/xd_zdance.inc) */
static int mth_switch(int which)
{
    static int on[2] = { -1, -1 };
    if (on[which] < 0) { const char *e = getenv(which ? "COLO_TRAINER_MOUTHS_LOG" : "COLO_TRAINER_MOUTHS"); on[which] = e && *e ? *e != '0' : !which; }
    return on[which];
}
/* 1: the mouths move. Without the common file, or with a damaged one, nothing is other than with the switch off */
static int mth_on(void) { return mth_switch(0) && mtf.state >= 0; }
/* which side has won. Until both have a Pokemon on the field the answer would be the one that has */
static int mth_begins = 1;
static int mth_decided(void)
{
    extern int colo_online_decided(void);
    const int won = colo_online_decided();
    if (won < 0) mth_begins = 0;
    return mth_begins ? -1 : won;
}
static u32 mth_chance(struct MthTrainer *m) { m->seed = m->seed * 214013u + 2531011u; return m->seed >> 16; }
/* the file above the trainers' folders. Once there it is there for good; without it every trainer that comes looks again */
static int mth_common(const char *file, int len)
{
    if (mtf.state > 0) return 1;
    char path[1200], magic[4];
    s32 h[3];
    FILE *f = NULL;
    mtf.state = -1;
    for (int up = 0; up < 2 && !f; up++) if (snprintf(path, sizeof path, up ? "%.*s/mouths.bin" : "%.*s/../mouths.bin", len, file) < (int)sizeof path) f = fopen(path, "rb");
    if (!f) { colo_log("trainer's mouth: no mouths.bin above %.*s\n", len, file); return 0; }
    int ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "MTRK", 4) && fread(h, 4, 3, f) == 3 && h[0] == 1 && h[1] > 0 && h[1] <= MTH_CLIPS && h[2] > 0 && h[2] <= MTH_ROWS;
    ok = ok && fread(mtf.clip, 12, (size_t)h[1], f) == (size_t)h[1];
    for (int i = 0; ok && i < h[1]; i++) ok = mtf.clip[i][0] >= 0 && mtf.clip[i][1] >= 0 && mtf.clip[i][1] <= h[2] && mtf.clip[i][0] <= h[2] - mtf.clip[i][1];
    ok = ok && (mtf.rows = malloc((size_t)h[2] * MTH_ROW)) && fread(mtf.rows, MTH_ROW, (size_t)h[2], f) == (size_t)h[2] && fgetc(f) == EOF;
    fclose(f);
    if (ok) { mtf.state = 1; mtf.clips = h[1]; } else { free(mtf.rows); mtf.rows = NULL; }
    colo_log("trainer's mouth: %s %s\n", path, ok ? "has the source trainers' mouths" : "is damaged");
    return ok;
}
static int mth_ticks(int clip) { return mtf.state > 0 && clip >= 0 && clip < mtf.clips ? mtf.clip[clip][1] : 0; }
/* the clip this trainer has for that number (a girl's own, where the source has one; a command as it is called now) */
static int mth_clip(const struct MthTrainer *m, int clip)
{
    static const u8 calls[MTH_CALLS] = { 0, 63, 64, 65, 68, 69, 70 };                     /* (seven of the source's trainers, who call theirs each in another way. Not the roar, 66, nor the scolding one, 67) */
    if (clip == MTH_COMMAND && m->says && mth_ticks(calls[m->says])) return calls[m->says];
    return m->girl && clip >= MTH_THROWN && clip <= MTH_ENTER && mth_ticks(clip + MTH_GIRLS) ? clip + MTH_GIRLS : clip;
}
static const s8 *mth_row(int clip, int row) { return mtf.rows + MTH_ROW * (size_t)(mtf.clip[clip][0] + (row < 0 ? 0 : row >= mtf.clip[clip][1] ? mtf.clip[clip][1] - 1 : row)); }
/* the table of a side's trainer; without one the mouth stays shut */
static void mth_load(struct MthTrainer *m, int side)
{
    extern const char *colo_xd_trainer_file(int side);
    char path[1200], magic[4];
    s32 h[4];
    const char *file = colo_xd_trainer_file(side), *slash = file ? strrchr(file, '/') : NULL;
    memset(m, 0, sizeof *m);
    memset(&mth_told[side], 0, sizeof mth_told[side]);
    m->source = m->clip = MTH_CALM; m->won = -1;
    if (!mth_switch(0) || !slash) return;
    m->seed = 0x85ebca6bu * (u32)(side + 1);
    for (const char *c = file; *c; c++) m->seed = (m->seed ^ (u8)*c) * 16777619u;
    if (!mth_common(file, (int)(slash - file)) || snprintf(path, sizeof path, "%.*s/lips.bin", (int)(slash - file), file) >= (int)sizeof path) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    int ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "MLIP", 4) && fread(h, 4, 4, f) == 4 && h[0] == 1 && h[1] > 2 && h[1] <= 1024 && h[2] > 0 && h[2] <= MTH_MOVED && h[3] == MTH_SHAPES;
    ok = ok && fread(m->joint, 4, (size_t)h[2], f) == (size_t)h[2] && fread(m->up, 4, (size_t)h[2], f) == (size_t)h[2];
    for (int k = 0; ok && k < MTH_SHAPES; k++) ok = fread(m->to[k], 24, (size_t)h[2], f) == (size_t)h[2];
    ok = ok && fgetc(f) == EOF;
    for (int i = 0; ok && i < h[2]; i++) {
        ok = m->joint[i] > 1 && m->joint[i] < h[1] && m->up[i] >= -1 && m->up[i] < i;
        for (int k = 0; ok && k < MTH_SHAPES; k++) for (int x = 0; x < 6; x++) if (!(fabsf(m->to[k][i][x]) < (x < 3 ? 4.f : 2.f))) ok = 0;
    }
    fclose(f);
    m->joints = h[1]; m->moved = ok ? h[2] : 0;
    if (!ok || mth_switch(1)) colo_log("trainer's mouth: side %d, %s%s\n", side, path, ok ? "" : " is damaged");
}
/* the joints of the table in the live model, numbered as its file has them (a joint, what hangs on it, the next beside it), with all that hangs on them; -1: another model */
static int mth_walk(struct MthTrainer *m, gptr j, gptr up, int over, int n, int depth)
{
    for (; j; j = rd32(j + 8)) {
        if (!slp_in(j, 0x88) || depth > 80) return -1;
        if (n >= m->joints) { if (depth != 1 || rd32(j + 0x10)) return -1; continue; }      /* (a point the game hangs on the root) */
        int me = -1, own = -1;
        for (int i = 0; i < m->moved; i++) if (m->joint[i] == n) own = i;
        if (own >= 0 || over >= 0) {
            if (m->n >= MTH_LIVE) return -1;
            me = m->n++;
            m->live[me].at = j; m->live[me].up = up; m->live[me].over = (s16)over; m->live[me].own = (s16)own;
        }
        n = mth_walk(m, rd32(j + 0x10), j, me, n + 1, depth + 1);
        if (n < 0) return -1;
    }
    return n;
}
static void mth_say(const struct BlkTrainer *t, u32 now, const char *what)
{
    if (mth_switch(1)) colo_log("trainer's mouth: tick %u, side %d %s\n", now, t->side, what);
}
/* from here on the mouth's shape comes from something else: it goes there from what it is now */
static void mth_from(struct MthTrainer *m, int source, u32 now, f32 len, int anew)
{
    if (source == m->source && !anew) return;
    memcpy(m->from, m->now, sizeof m->from);
    m->source = source; m->since = now; m->len = len;
}
static void mth_play(struct MthTrainer *m, const struct BlkTrainer *t, int clip, u32 now)
{
    static const char *const name[] = { "calls a command", "throws a ball", "has won and laughs", "has won", "has lost", "has lost and is still", "calls one back", "is startled", "is glad", "is troubled", "comes in" };
    if (clip == MTH_COMMAND) m->says = m->section == 2 ? 0 : (m->says + 1 + (int)(mth_chance(m) * (MTH_CALLS - 1) / 0x10000u)) % MTH_CALLS;      /* (never twice in the same way) */
    m->clip = mth_ticks(mth_clip(m, clip)) ? clip : MTH_CALM; m->begun = now - (clip == MTH_START);      /* (the eyes fly open in the clip's second row) */
    mth_from(m, m->clip, now, MTH_IN, 1);
    if (clip >= MTH_COMMAND && clip <= MTH_ENTER) mth_say(t, now, name[clip - MTH_COMMAND]);
}
/* ---- what the battle tells ---- */
static void mth_tell(gptr out, int clip, u32 later)
{
    const int side = out ? side_of_out(out) : -1;
    if (side >= 0) { mth_told[side].clip = clip; mth_told[side].clip_at = g8d_now() + later; }
}
/* a line of the battle opens (host/xd/harness.inc) */
void colo_trainer_message(u32 message)
{
    enum { USED = 0x4F6D, WITHDREW = 0x4F64, RING = 66 };                                 /* (the ring's own shot has only the Pokemon; the one that begins so many ticks later has both) */
    if (!g4_in_battle || !mth_on()) return;
    const int ring = message == MSG(M6M_REACTING) || message == MSG(M6M_WISH) || message == MSG(M7_ULTRA_LIGHT), evolved = message == MSG(M6M_EVOLVED) || message == MSG(M6M_PRIMAL) || message == MSG(M7_ULTRA_BURST);
    const int clip = message == USED || ring ? MTH_COMMAND : message == WITHDREW ? MTH_BACK : evolved ? MTH_JOY : 0;
    if (clip) mth_tell(evolved && g6m_announced ? g6m_announced : ring || evolved ? fightFloorGetStatus(0, 0, 0x4B, 0) : fightTargetGetPtrAsNowFightType(0x11, 0), clip, ring ? RING : 0);
}
/* a blow takes HP (colo_gen4_hp_set). The strikes of one move count together */
static void mth_blow(gptr target, gptr dealer, s32 hp, s32 to)
{
    extern u32 pokemon_GetMaxHp(gptr pokemon);
    const int side = mth_on() && to < hp ? side_of_out(target) : -1, by = side >= 0 ? side_of_out(dealer) : -1;
    const gptr pokemon = side >= 0 ? fightOutPokemonGetPokemonPtr(target) : 0;
    if (!pokemon) return;
    struct MthTold *s = &mth_told[side];
    const s32 most = (s32)(pokemon_GetMaxHp(pokemon) & 0xffffu);
    const u32 now = g8d_now();
    s->lost = (s->struck == target && now - s->lost_at < 200u ? s->lost : 0) + hp - to;
    s->struck = target; s->lost_at = now;
    const int how = to <= 0 ? MTH_FELLED : 5 * s->lost >= 2 * most ? MTH_HARD : 12 * s->lost >= most ? MTH_LIGHT : 0;      /* (0: hardly felt) */
    if (!how) return;
    if (how != MTH_LIGHT) s->lost = -most;                                                /* (once a move) */
    if (how > s->own) s->own = how;
    if (by >= 0 && by != side && how != MTH_LIGHT) { if (how > mth_told[by].other) mth_told[by].other = how; mth_told[by].other_at = now + 14u; }
}
/* 1: one of this side's Pokemon on the field has no HP left */
static int mth_felled(u32 side)
{
    const gptr s = fightFloorGetValidFightSidePtr(0, side), trainer = s ? fightSideGetValidFightTrainerPtr(s, 0) : 0;
    for (u32 k = 0; trainer && k < 2; k++) {
        const gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, k), pokemon = out ? fightOutPokemonGetPokemonPtr(out) : 0;
        if (pokemon && !(pokemonGetStatus(pokemon, 0, 0x83, 0) & 0xffffu)) return 1;
    }
    return 0;
}
/* whether something goes on on the field, once a picture: all but the time the players choose in */
static void mth_field(u32 now)
{
    extern int colo_harness_waits(void);
    if (!colo_harness_waits() || xdm.active || zdance_bound) mth_busy = now;
}
/* where a trainer looks while they wait: a cell for the side one of the others stands on, or down at their own Pokemon before them; 0: nowhere */
static int mth_aside(struct MthTrainer *m, const struct BlkTrainer *t)
{
    int can[BLK_TRAINERS * 3], n = 0;
    f32 own[12];
    if (!t->table) return 0;
    slp_matrix(t->root, own);
    for (int i = 0; i < BLK_TRAINERS * 3; i++) {
        const gptr seq = rd32(0x80478170u + 4 * i + 4 * (i / 3)), model = seq && seq != t->seq && rd32(seq + 8) == 1 && rd8(seq + 6) ? dxh_model_of_seq(seq) : 0, root = model ? rd32(model + ((rd32(model) & 0x80u) ? 0x14 : 0xc)) : 0;
        if (!root || !slp_in(root, 0x88)) continue;
        f32 at[12], aside = 0.f, before = 0.f;
        slp_matrix(root, at);
        for (int k = 0; k < 3; k++) { aside += (at[4 * k + 3] - own[4 * k + 3]) * own[4 * k]; before += (at[4 * k + 3] - own[4 * k + 3]) * own[4 * k + 2]; }
        if (!(before > 0.f)) continue;
        const int cell = aside < -.16f * before ? BLK_LEFT : aside > .16f * before ? BLK_RIGHT : i / 3 == (int)(t - blk) ? BLK_DOWN : 0;      /* (the picture's left is their own right) */
        if (cell && t->cell[cell] >= 0) can[n++] = cell;
    }
    return n ? can[mth_chance(m) * (u32)n / 0x10000u] : 0;
}
/* one trainer's face at this tick */
static void mth_step(struct MthTrainer *m, struct BlkTrainer *t, u32 now)
{
    extern int colo_online_won(void);
    struct MthTold *told = &mth_told[t->side];
    const int won = mth_decided(), section = rd8(t->seq + 0x52), thrown = xdm.active && xdm.root == t->root && xdm.frame < 450;
    const f32 frame = rdf32(t->model + 0x80), rate = rdf32(t->model + 0x7c);
    int row = 0, tick = 0, clip = zdance_now(t->root, &tick);
    const int anew = section && (frame + 1.5f < m->frame || (section != m->section && frame < 2.f)), acts = clip >= 0 || thrown || section == 1 || section == 2;      /* (a motion itself begins up to seven ticks after the game has asked for it) */
    const int greets = m->section == 2 && !section;                                      /* (a battle's first call is made before the camera has come round to them: they say their word as it does) */
    m->moves = anew || (m->moves && section == m->section);
    m->girl = t->girl; m->eyes = MTH_EYES_OWN; m->section = section; m->frame = frame;
    if (anew && (section == 1 || section == 2)) mth_play(m, t, section == 1 ? MTH_THROW : MTH_COMMAND, now);
    if (m->moves && m->clip == (section == 1 ? MTH_THROW : section == 2 ? MTH_COMMAND : MTH_CALM) && rate > .05f) {      /* (by the body's own clock) */
        const int at = (int)(frame / rate + .5f), off = (int)(now - m->begun) - at;
        if (off > 2 || off < -2) m->begun = now - (u32)at;
    }
    if (greets) mth_play(m, t, MTH_ENTER, now);
    /* what has happened */
    if (anew && section == 4 && won < 0) m->hands = now + 3u;                             /* (the game has them draw their hands up: a blow has told by then how hard it was. What has not is a faint at a turn's end) */
    if (acts) { told->own = told->other = told->clip = 0; m->mood = 0; m->hands = 0; }
    else if (won != m->won) {
        m->ended = 0; told->own = told->other = told->clip = 0;
        if (won >= 0) mth_play(m, t, won == t->side ? MTH_JOY : MTH_START, now);
    } else if (won < 0) {
        if (m->hands && (s32)(now - m->hands) >= 0) { m->hands = 0; if (!told->own && now - m->struck > 60u && (!m->fell || now - m->fell > 600u) && mth_felled((u32)t->side)) told->own = MTH_FELLED; }
        if (told->own) {
            const int how = told->own, soon = m->struck && now - m->struck < 240u;
            told->own = 0; m->struck = now;
            if (how == MTH_FELLED) m->fell = now;
            if (how != MTH_LIGHT) { mth_play(m, t, MTH_START, now); m->mood_until = now + (how == MTH_FELLED ? 260u : 170u); }
            else { if (!soon) mth_play(m, t, MTH_WORRY, now); if (!soon || (s32)(now + 60u - m->mood_until) > 0) m->mood_until = now + 80u; }
            m->mood = MTH_TROUBLED;
        } else if (told->other && (s32)(now - told->other_at) >= 0) {
            mth_play(m, t, MTH_JOY, now); m->mood = MTH_PLEASED; m->mood_until = now + (told->other == MTH_FELLED ? 90u : 60u); told->other = 0;
        } else if (told->clip && (s32)(now - told->clip_at) >= 0) {
            if (told->clip == MTH_JOY) { m->mood = MTH_PROUD; m->mood_until = now + 140u; mth_say(t, now, "is proud"); } else { mth_play(m, t, told->clip, now); m->mood = 0; }
            told->clip = 0;
        }
    }
    if (won >= 0 && !acts && !m->ended && colo_online_won() >= 0) { m->ended = 1; mth_play(m, t, won == t->side ? MTH_WIN : MTH_LOSE, now); }      /* (the view is the winner's now) */
    m->won = won;
    if (m->mood && (s32)(now - m->mood_until) >= 0) m->mood = 0;
    /* what the shape comes from now */
    if (clip < 0 && thrown) { clip = MTH_THROWN; tick = xdm.frame; }
    if (clip >= 0) { m->clip = MTH_CALM; row = tick; if (!mth_ticks(clip)) clip = MTH_CALM; }
    else {
        const int file = mth_clip(m, m->clip), ticks = mth_ticks(file);
        if (m->clip >= 0 && (int)(now - m->begun) >= ticks) {                             /* (over: again, the next one, or the mood) */
            const int kind = ticks ? mtf.clip[file][2] : MTH_ONCE;
            if (kind == MTH_LOOP || (kind == MTH_INTO && mth_ticks(mth_clip(m, m->clip + 1)))) { if (m->source == m->clip) m->source += kind == MTH_INTO; m->clip += kind == MTH_INTO; m->begun += (u32)ticks; }
            else if (won >= 0 && won != t->side && !m->ended) { m->ended = 1; mth_play(m, t, MTH_LOSE, now); }
            else m->clip = MTH_CALM;
        }
        clip = m->clip; row = (int)(now - m->begun);
        if (clip < 0) clip = won >= 0 ? (won == t->side ? MTH_PLEASED : MTH_TROUBLED) : m->mood ? m->mood : MTH_CALM;
    }
    m->row = row;
    mth_from(m, clip, now, clip >= 0 ? MTH_IN : m->source >= 0 ? MTH_OUT : MTH_SLOW, 0);
    f32 to[MTH_SHAPES] = { 0 };
    if (clip >= 0) {
        const s8 *r = mth_row(mth_clip(m, clip), row);
        for (int k = 0; k < MTH_SHAPES; k++) to[k] = fmaxf(0.f, fminf(1.f, r[k] * .01f));
        m->eyes = r[8];
    } else if (clip == MTH_TROUBLED) { to[MTH_FROWN] = .4f; to[MTH_PRESSED] = .25f; }
    else if (clip == MTH_PLEASED || clip == MTH_PROUD) to[MTH_SMILE] = .5f;
    f32 u = ((f32)(s32)(now - m->since) + 1.f) / m->len;
    u = u < 1.f ? u * u * (3.f - 2.f * u) : 1.f;
    m->any = 0;
    for (int k = 0; k < MTH_SHAPES; k++) { m->now[k] = m->from[k] + (to[k] - m->from[k]) * u; if (m->now[k] > .002f) m->any = 1; }
    /* looking about */
    const int waits = won < 0 && !acts && clip == MTH_CALM && !m->mood && now - mth_busy > 90u;
    if (!waits) { m->glance = 0; if ((s32)(m->glance_at - now) < 120) m->glance_at = now + 120u + mth_chance(m) * 480u / 0x10000u; }
    else if ((s32)(now - m->glance_at) >= 0) {
        if (m->glance) { m->glance = 0; m->glance_at = now + 600u + mth_chance(m) * 900u / 0x10000u; }
        else {
            m->glance = mth_aside(m, t);
            m->glance_at = now + (m->glance ? 45u + mth_chance(m) * 50u / 0x10000u : 300u);
            if (m->glance) mth_say(t, now, m->glance == BLK_DOWN ? "looks down" : m->glance == BLK_LEFT ? "looks left" : "looks right");
        }
    }
}
/* 1: they call something out; 2: their face is a dance's or the Dynamax throw's (the camera has cut to them) */
static int mth_calls(const struct BlkTrainer *t)
{
    const struct MthTrainer *m = &mth[t - blk];
    return !mth_on() ? 0 : m->source >= 0 && m->source <= MTH_THROWN ? 2 : m->clip == MTH_COMMAND || m->clip == MTH_THROW || m->clip == MTH_ENTER || m->mood == MTH_PROUD;
}
/* the look all this asks for, out of those their sheet has (blk_wanted). One with shut eyes, as most of the glad and many of the troubled ones have, would not do for longer than a
 * laugh: when to show it is for a clip to say (mth_cell). In its place, or where there is none: soft for glad; angry for troubled, or resolute while the battle goes on; a loser casts their eyes down */
static int mth_look(const struct BlkTrainer *t, int acts)
{
    struct MthTrainer *m = &mth[t - blk];
    const int decided = m->won >= 0;
    int look = decided ? (m->won == t->side ? BLK_GLAD : BLK_SAD) : (acts && m->section != 4) || mth_calls(t) ? BLK_FIRM
        : m->mood == MTH_TROUBLED ? BLK_SAD : m->mood == MTH_PLEASED ? BLK_GLAD : m->clip == MTH_BACK ? BLK_SOFT : m->glance ? m->glance : BLK_CALM;
    m->asked = look;
    while (look != BLK_CALM && (t->cell[look] < 0 || (t->shut >> look & 1)))
        look = look == BLK_GLAD ? BLK_SOFT : look == BLK_SAD ? (decided && t->cell[look] >= 0 ? BLK_DOWN : BLK_ANGRY) : look == BLK_ANGRY ? (decided ? BLK_DOWN : BLK_FIRM) : BLK_CALM;
    return look;
}
/* what the clip that runs says about the eyes: 0 nothing, 1 they are open and do not blink, more: a cell of its own (mth_cell) */
static int mth_eyes(const struct BlkTrainer *t) { return mth_on() ? mth[t - blk].eyes : MTH_EYES_OWN; }
/* that cell, or -1: the look they have. A sheet without startled eyes has them wince */
static int mth_cell(const struct BlkTrainer *t)
{
    const struct MthTrainer *m = &mth[t - blk];
    const int eyes = mth_eyes(t), shut = t->cell[m->asked == BLK_SAD && (t->shut >> BLK_SAD & 1) && blk_switch(1) ? BLK_SAD : BLK_SHUT_CELL];
    if (eyes == MTH_EYES_HALF) return t->cell[BLK_HALF_CELL];
    if (eyes == MTH_EYES_SHUT) return shut;
    if (!blk_switch(1)) return -1;
    if (eyes == MTH_EYES_WIDE) return t->cell[BLK_WIDE] >= 0 ? t->cell[BLK_WIDE] : t->cell[BLK_SAD] >= 0 ? t->cell[BLK_SAD] : m->row < 9 ? shut : -1;
    if (eyes == MTH_EYES_GLAD) return t->cell[BLK_GLAD];
    return eyes && m->clip == MTH_WIN && m->row > 75 ? t->cell[BLK_WINK] : -1;               /* (a few end their laugh with a wink) */
}
/* a trainer's mouth and brows for one draw, on whatever pose the head has. 1: `save` holds what was there (mth_end puts it back) */
typedef struct { int n; gptr at[MTH_LIVE]; u32 was[MTH_LIVE][12]; } MthSave;
static int mth_begin(gptr root, MthSave *save)
{
    struct MthTrainer *m = NULL;
    if (!blk_known || !mth_switch(0)) return 0;
    for (int r = 0; r < BLK_TRAINERS; r++) if (blk[r].root && blk[r].root == root && mth[r].moved && mth[r].any) m = &mth[r];
    if (!m) return 0;
    if (m->bound != blk_picture + 1u) {                                                   /* (looked up anew for each picture) */
        m->n = 0;
        if (mth_walk(m, root, 0, -1, 0, 0) != m->joints) { colo_log("trainer's mouth: another model's table\n"); m->moved = 0; return 0; }
        m->bound = blk_picture + 1u;
    }
    static f32 was[MTH_LIVE][12], now[MTH_LIVE][12];
    for (int i = 0; i < m->n; i++) {
        const gptr j = m->live[i].at;
        const int over = m->live[i].over, own = m->live[i].own;
        f32 up[12], part[12] = { 1.f, 0, 0, 0, 0, 1.f, 0, 0, 0, 0, 1.f, 0 };
        slp_matrix(j, was[i]);
        if (over < 0) slp_matrix(m->live[i].up, up); else memcpy(up, now[over], sizeof up);
        if (own >= 0) {
            f32 to[6] = { 0 };
            for (int k = 0; k < MTH_SHAPES; k++) for (int x = 0; x < 6; x++) to[x] += m->now[k] * m->to[k][own][x];
            const f32 angle = sqrtf(to[3] * to[3] + to[4] * to[4] + to[5] * to[5]);
            if (angle > 1.e-5f) {
                f32 turn[9];
                const f32 axis[3] = { to[3] / angle, to[4] / angle, to[5] / angle };
                md_about(turn, axis, angle);
                for (int x = 0; x < 3; x++) for (int y = 0; y < 3; y++) part[4 * x + y] = turn[3 * y + x];
            }
            for (int x = 0; x < 3; x++) part[4 * x + 3] = rdf32(j + 0x38 + 4 * x) + to[x];
        } else {
            f32 back[12];
            if (!slp_back(was[over], back)) return 0;
            slp_times(back, was[i], part);
        }
        slp_times(up, part, now[i]);
        for (int k = 0; k < 12; k++) if (!isfinite(now[i][k])) return 0;
    }
    save->n = m->n;
    for (int i = 0; i < m->n; i++) {
        const gptr j = save->at[i] = m->live[i].at;
        for (int k = 0; k < 12; k++) { save->was[i][k] = rd32(j + 0x44 + 4 * k); wrf32(j + 0x44 + 4 * k, now[i][k]); }
    }
    return 1;
}
static void mth_end(const MthSave *save)
{
    for (int i = 0; i < save->n; i++) for (int k = 0; k < 12; k++) wr32(save->at[i] + 0x44 + 4 * k, save->was[i][k]);
}
/* every draw of a tree that may be a trainer's, after all that poses it */
static void mth_draw(void *jobj, void *view, u32 flags, u32 mode)
{
    static MthSave save;
    const int moved = mth_begin((gptr)(uintptr_t)jobj, &save);
    __real_HSD_JObjDispAll(jobj, view, flags, mode);
    if (moved) mth_end(&save);
}
