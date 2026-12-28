/* ---- Sword's own animation of an ordinary move in place of XD's stand-in ("mode 4") ----
 * Included by host/gen8_dynamax.inc right after gen8_dmxfx.inc (it uses that file's player, file and runs).
 *
 * The expansion's later moves play a related XD move's animation (a stand-in: host/xd/packs.c sync_moves copies the
 * plays-as move's function row). With COLO_MOVES_FX set to a table ('MVFX'), a move that has a row
 * there plays Sword's script instead: the key move-<national> of the particle file (COLO_DYNAMAX_PTCL: Sword's sets,
 * placements, camera shots) and of the sound file (COLO_DYNAMAX_FX: Sword's mix, the user's side). The game's own battle
 * script runs as before; only two of its commands are met here (series-xd 911-xd-moves-fx.patch):
 *   WS_WAZA_EFFECT  colo_moves_fx_start: the key starts instead of XD's .wzx (XD's own when it says no)
 *   WS_EFFECT_WAIT  colo_moves_fx_wait: the script waits for the key's hit frame (impact 0..3) or its end (impact 4),
 *                   then XD's damage, HP bar and messages run as after its own animation's impact.
 * Not for a Dynamaxed user (its Max Moves have keys of their own), nor with the battle's animations off (XD's own path).
 *
 * The player (port_src/xd/dmxfx.c) is not changed: the run is the host's mode 4 (gen8_dmxfx.inc: no Max-Move logic) and
 * the player is told mode 3 (a move: user and target frames). What differs from a Max Move is worked out here each
 * step (mvfx_frame, called from dxh_update for mode 4 runs):
 * - the unit: Sword's ordinary moves are drawn at one size for every Pokemon in a field whose two Pokemon stand about
 *   1,400 apart; here the field's own: the user-target distance / 1,400 (DX_W_UG), places on a Pokemon by its height;
 * - the shots: the key's c50 camera keys (each in its own Pokemon's frame) in that unit, pulled back for a Pokemon
 *   taller than Sword's 120 (Rayquaza x1.82, Wailord), the eye held over the floor;
 * - XD's own motions: the user's attack section (physical, special or status by the move's category) at the script's
 *   first user motion, the target's damage section at the hit; a model without the section plays its idle
 *   (ModelSequence::DoModelAnimation's own fallback);
 * - the user / target hidden and shown as Sword's c14 (COLO_MOVES_FX_HIDE=0: never).
 *
 * Switches: COLO_MOVES_FX (the table; unset or 0: all of this off, XD as before), COLO_MOVES_FX_CAM=0 (XD's battle
 * camera), COLO_MOVES_FX_MOTIONS=0 (no XD motions played), COLO_MOVES_FX_SECTIONS="phys,spec,status,damage" (the
 * model sections), COLO_MOVES_FX_GAIN (the mix's gain in thousandths, 1000), COLO_MOVES_FX_ONLY=n,n.. (only these
 * national numbers), COLO_MOVES_FX_LOG=1 (each run's steps), 2 (+ XD's own animations' sections, a probe),
 * COLO_MOVES_FX_HITS=0 (no sound of the blow's damage: move_hits.inc). */
#if COLO_XD
/* XD's Pokemon model sections played for the user's attack and the target's damage (COLO_MOVES_FX_SECTIONS) */
enum { MVFX_SEC_PHYS = 2, MVFX_SEC_SPEC = 1, MVFX_SEC_STATUS = 1, MVFX_SEC_DAMAGE = 8 };   /* (probed: XD's own Mist Ball plays user 1, Superpower user 2, both target 8) */
#include <time.h>
static struct { int tried; u8* rows; u32 n, hides; u8* hide; } mvt;
static struct {
    int r;                     /* the dxh run playing a move key, -1 none */
    gptr user, tgt;
    u16 nat, frames, hit, ufr, tfr, flags;
    u32 hit_index;
    u8 source;
    u8 ukind, tkind, user_done, tgt_done, cam;
    u8 mine;                   /* the move whose script runs now is ours (its waits are ours) */
    u32 waits, started;
    gptr hidden[2];
    double fps_t0, fps_w0; u32 fps_n, fps_wn; f32 fps_worst; u8 fps_done;   /* the run's frame rate (host clock) */
    f32 ug;                    /* the sets' unit, taken on the run's first frame (a motion stretches the height) */
    /* the probe (COLO_MOVES_FX_LOG=2): XD's own animation's sections */
    u32 probe_t0; gptr probe_u, probe_t; u8 probe_su, probe_st; u16 probe_move;
} mv = { .r = -1 };
/* A spread attack reaches each confirmed target in a separate XD script
 * pass, often after the camera and sound have already been released.
 * Keep only the caster identity until the next real move begins. */
static gptr mvfx_cast;
static void classic_new_use(void), classic_lasting_steps(void);
static void mvd_forget(void);      /* (host/move_doubles.inc) */
static void mvd_show_all(void);
static void mvb_let_go(const char *why), mvb_asks(void);     /* (host/move_blows.inc: moves that strike several times) */
static void mvhit_new_use(void);   /* (host/move_hits.inc: the sound of a blow's damage) */
static u32 mvfx_opened;      /* the tick at which the battle opened its last move (host/move_fell.inc) */
static gptr mvfx_about;      /* whom a row at a turn's end is about (host/moves_classic.inc, mvfx_turn_row); 0: a move in its own turn */
static u32 mvo_since;        /* when the bar of a status move's own user came (mvfx_own_hp); 0: not in this move */
static void mvfx_new_use(void) { mvfx_opened=g8d_now(); mvb_let_go("another use"); mvfx_cast=0; mv.mine=0; mvfx_about=0; mvo_since=0; classic_new_use(); mvd_forget(); mvhit_new_use(); }
static void mvl_next(gptr out);     /* (below) a further target's turn */
static int mvfx_log(void) { const char* e = getenv("COLO_MOVES_FX_LOG"); return e && *e ? atoi(e) : 0; }
static int mvfx_load(void)
{
    if (mvt.tried) return mvt.rows != 0;
    mvt.tried = 1;
    const char* path = getenv("COLO_MOVES_FX");
    if (!path || !*path || !strcmp(path, "0")) return 0;
    FILE* f = fopen(path, "rb");
    u8 h[16];
    if (!f) { colo_log("moves fx: %s not read: XD's own animations\n", path); return 0; }
    if (fread(h, 1, 16, f) != 16 || memcmp(h, "MVFX", 4) || dxh_be32(h + 4) < 1 || dxh_be32(h + 4) > 2 || dxh_be32(h + 8) > 2000) {
        fclose(f); colo_log("moves fx: %s is no move table: XD's own animations\n", path); return 0;
    }
    mvt.n = dxh_be32(h + 8);
    mvt.rows = malloc((size_t)mvt.n * 0x20 + 1);
    if (!mvt.rows || fread(mvt.rows, 0x20, mvt.n, f) != mvt.n) { fclose(f); free(mvt.rows); mvt.rows = 0; return 0; }
    {   /* version 2: then u32 count, hide entries (8: u16 national, s16 from, u8 who, u8 shown, u16 0) */
        u8 c[4];
        if (dxh_be32(h + 4) >= 2 && fread(c, 1, 4, f) == 4) {
            const u32 n = dxh_be32(c);
            mvt.hide = n && n < 100000 ? malloc((size_t)n * 8) : 0;
            if (mvt.hide && fread(mvt.hide, 8, n, f) == n) mvt.hides = n; else { free(mvt.hide); mvt.hide = 0; }
        }
    }
    fclose(f);
    classic_lasting_steps();
    colo_log("moves fx: %s: %u ordinary animations, %u hide steps\n", path, mvt.n, mvt.hides);
    return 1;
}
static const u8* mvfx_row(u32 nat)
{
    for (u32 i = 0; i < mvt.n; i++) if (dxh_be16(mvt.rows + 0x20 * i) == nat) return mvt.rows + 0x20 * i;
    return 0;
}
static int mvfx_only(u32 nat)
{
    const char* e = getenv("COLO_MOVES_FX_ONLY");
    if (!e || !*e) return 1;
    for (const char* p = e; *p;) {
        char* end;
        const long v = strtol(p, &end, 10);
        if (end == p) break;
        if ((u32)v == nat) return 1;
        p = *end ? end + 1 : end;
    }
    return 0;
}
static int mvfx_section(int which)
{
    static int sec[4] = { -1, -1, -1, -1 };
    if (sec[0] < 0) {
        const char* e = getenv("COLO_MOVES_FX_SECTIONS");
        sec[0] = MVFX_SEC_PHYS; sec[1] = MVFX_SEC_SPEC; sec[2] = MVFX_SEC_STATUS; sec[3] = MVFX_SEC_DAMAGE;
        if (e && *e) sscanf(e, "%d,%d,%d,%d", &sec[0], &sec[1], &sec[2], &sec[3]);
    }
    return sec[which & 3];
}
/* whose motions these are */
static gptr mvfx_model_of(gptr secs)
{
    for (int i = 0; i < SLOTS; i++) {
        const gptr seq = g4.b[i].out ? fightOutPokemon_GetSequencePtr(g4.b[i].out) : 0;
        if (seq && rd32(seq + 0x9C) == secs) return dxh_model_of_seq(seq);
    }
    return 0;
}
/* A model may carry a second physical (3) or special (12) attack and a roar (14). Of its two attacks a move takes the one its game
 * shows it with, or the one that looks at the target where the other turns away from it (host/xd/modelattacks.inc); where either will do,
 * the move's own number picks, so a move always looks the same. Status moves use the roar. A model without them has
 * the first attack or the idle there: the section is used only if its motion is a different, filled one.
 * COLO_MOVES_FX_VARIETY=0: the first attack for every move; COLO_MOVES_FX_PICKS=0: by the move's number alone, as before. */
static int mvfx_varied(gptr secs, int which, u32 nat)
{
    static const u8 alt[3] = { 3, 12, 14 };
    extern int colo_model_attack(gptr model, int shot, u32 nat);
    const int sec = mvfx_section(which);
    if (!secs || which < 0 || which > 2 || dmh_off("COLO_MOVES_FX_VARIETY")) return sec;
    if (sec < 1 || sec > 16) return sec;
    const gptr s = secs + 0xD0 * (u32)alt[which];
    if (!rd32(s + 4)) return sec;
    const u32 motion = rd32(s + 0x90);   /* (0x8C: how it plays, 0x90: the motion) */
    if (motion == rd32(secs + 0x90) || motion == rd32(secs + 0xD0 * (u32)sec + 0x90)) return sec;
    if (which < 2) {
        const int own = dmh_off("COLO_MOVES_FX_PICKS") ? -1 : colo_model_attack(mvfx_model_of(secs), which, nat);
        if (own < 0 ? !((nat ^ nat >> 2 ^ nat >> 5) & 1) : !own) return sec;
    }
    return alt[which];
}
static void mvflinch_new(gptr seq, int section);        /* (host/move_motion.inc: a blow is felt once) */
static void mvfx_motion(gptr out, int section, const char* what)
{
    const gptr seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (!seq || rd32(seq + 8) != 1 || section <= 0 || section > 16) return;
    const gptr secs = rd32(seq + 0x9C);
    const u32 n = secs ? rd32(secs + 0xD0 * (u32)section + 4) : 0;
    Sequence_DoAnimation(seq, section);
    if (section == mvfx_section(3)) mvflinch_new(seq, section);
    if (mvfx_log()) colo_log("moves fx: %s %08x section %d (%u motions) at frame %d\n", what, out, section, n, (int)(g8d_now() - mv.started));
}
#include "moves_classic.inc"
static int mvsent_script(void), mvsent_stays(gptr seq);     /* (host/move_motion.inc: Roar's script, that sends one off) */
static void mvfx_show_all(void)
{
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    for (int w = 0; w < 2; w++) {
        if (!mv.hidden[w]) continue;
        const gptr out = w ? mv.tgt : mv.user;
        if (out && fightOutPokemon_GetSequencePtr(out) == mv.hidden[w] && !(w ? mvsent_stays(mv.hidden[1]) : classic_stays_away())) Sequence_SetVisibility(mv.hidden[w], 1);
        mv.hidden[w] = 0;
    }
    mvd_show_all();
}
#include "move_motion.inc"
#include "move_points.inc"
#include "move_doubles.inc"       /* a battle of two against two */
#include "max_points.inc"
static void mvfx_end(void)
{
    mvfx_show_all();
    mvpose_end();
    classic_ended();
    if (mv.r >= 0) dxh_others(0,0,1);
    mvd_over();
    mv.r = -1; mv.user = mv.tgt = 0;
}

/* Ultra Sun rows resolve into the combined ZFX archive, using ordinary
 * timing and voice keys. The regular Z player lives later in this unit. */
enum { MVFX_USUM = -2 };
static int mvfx_usum_begin(void);
static void mvfx_usum_stop(void);
static int mvfx_usum_tick(void);
/* (host/move_timing.inc: when the move strikes, when it is over, and what else it asks of the actors) */
static void mvtime_new(void);
static int mvtime_hit(void), mvtime_over(s32 f), mvtime_later(u32 hit_index);
static void mvtime_waited(void);
static void mvf_dark(s32 f);      /* (host/move_fell.inc) */
static void mvcry_new(void);   /* (host/move_cries.inc) */
/* (host/move_blows.inc: a move that strikes several times plays its script, or a part of it, for each hit, and keeps the picture until the next) */
static int mvb_next(gptr attacker, u32 nat, u32 hit_index), mvb_holds(void);
static void mvb_new(u32 hit_index, int again), mvb_started(int r);
static u32 mvb_sound(u32 end);
static f32 mvb_radius(int w, gptr out, f32 r);
static int mvb_push(int push), mvb_from(void);
static int mvfx_live(int r)
{
    return mv.r == r && (!mvtime_over((s32)(g8d_now()-mv.started)) || mvb_holds());
}
static void mvfx_released(int r)
{
    if (mv.r != r) return;
    if (mvfx_log()) colo_log("moves fx: move-%u ends at frame %u (source %u)\n", mv.nat, g8d_now()-mv.started, mv.source);
    mvfx_end();
}

/* Use XD's animation turn, which charge scripts explicitly set to 1
 * before the strike, including Power Herb. Independent hit counters
 * select any authored follow-up hits. Leave the actual move ID untouched
 * for accuracy, damage, messages, and the original fallback animation. */
u32 colo_moves_fx_key(u32 waza, u32 phase, u32 hit_index)
{
    mvb_asks();
    mv.mine = 0;  /* also detach the previous waits on a miss */
    if (classic_is(waza)) return classic_key(waza, phase, hit_index);
    if (waza < 375 || waza >= 10000 || !mvfx_load()) return waza;
    const u32 nat=waza-20;
    if (mvfx_row(10000+nat)) return phase ? waza : waza+10000;
    if (hit_index && nat!=906 && nat!=873 && nat!=904 && nat!=913) {
        const u32 rank=hit_index>=5 ? 6 : hit_index+1;
        for (u32 i=rank;i>=2;--i)
            if (mvfx_row(i*10000+nat)) return waza+i*10000;
    }
    return waza;
}
/* Five coincident camera plates otherwise draw 150 overexposed orbs
 * above the defender. Thin the sparks and the black underlay in this
 * run's copy of the MPTC while retaining the original slashes. */
static void mvfx_rend_sparks(int r)
{
    const gptr b=dxh_rw(r,DX_W_BLOB);
    if (!b || rd32(b)!=0x4d505443 || rd32(b+4)!=2) return;
    const u32 ns=rd32(b+8), so=rd32(b+12), nr=rd32(b+16), ro=rd32(b+20);
    const u32 stride=rd32(b+40), cap=dxh.blob_cap;
    if (so>cap || ns>(cap-so)/64 || stride<0x2c4 || ro>cap || nr>(cap-ro)/stride) return;
    for (u32 i=0;i<ns;i++) {
        const gptr set=b+so+64*i;
        if (strncmp((const char*)G(set),"ew460_slash_",12)) continue;
        const u32 first=rd16(set+48), count=rd16(set+50);
        if (first>nr || count>nr-first) continue;
        for (u32 j=first;j<first+count;j++) {
            const gptr rec=b+ro+stride*j;
            const char* name=(const char*)G(rec);
            if (!strncmp(name,"circle",32)) {
                wrf32(rec+0x16c,8.f);
                for (int k=0;k<3;k++) wrf32(rec+0x248+4*k,4.f);
                wrf32(rec+0x1bc,.38f);
            } else if (!strncmp(name,"bl",2)) {
                wrf32(rec+0x248,18.f);
                wrf32(rec+0x1bc,.38f);
            } else if (!strncmp(name,"main",4)) {
                wrf32(rec+0x248,3.f);
            }
        }
    }
}

/* In these two Sword sequences c95 starts an emitter on one tick.
 * The converted placement's exclusive end equals its start, so the
 * particle player frees it before its first step. Restore c96 and the
 * ten-tick fade in the loaded DMPL. Leave explicit spans alone. */
static void mvfx_sword_bursts(int r, u32 nat)
{
    if (nat!=460 && nat!=680 && nat!=383 && nat!=457 && nat!=479) return;
    if (nat==460) mvfx_rend_sparks(r);
    const gptr key = dxh_rw(r,DX_W_PLACE);
    const u32 n = rd32(key+0x20), off = rd32(key+0x24), bytes = dxh.place_size;
    if (off>bytes || n>(bytes-off)/0x50) return;
    for (u32 i=0;i<n;i++) {
        const gptr e = dxh.place+off+0x50*i;
        if (nat==383 || nat==457 || nat==479) {
            const char* name=(const char*)G(e);
            const u32 sc=rd32(e+0x40);
            f32 size=0;
            if (nat==383) {
                if (!strncmp(name,"ew383_jump",48)) size=.36f;
                if (!strncmp(name,"cmn_land_smoke_s",48)) size=.55f;
                if (!strncmp(name,"ew383_at_light",48)) size=1.05f;
            }
            if (nat==457 && !strncmp(name,"ew457_df_hitend",48)) size=1.23f;
            if (nat==479 && !strncmp(name,"ew479_at_rock",48)) size=2.45f;
            if (size>0 && rd8(e+0x39)==1 && sc<=bytes-20)
                for (int k=0;k<3;k++) wrf32(dxh.place+sc+4+4*k,size);
            continue;
        }
        const u16 start = rd16(e+0x30);
        if (start!=rd16(e+0x32)) continue;
        const char* name = (const char*)G(e);
        if (nat==680) {
            /* Fire Lash. The single whip mesh has a 34-tick life. */
            if (start==22 && !strncmp(name,"ew680_muti",48)) wr16(e+0x32,56);
            continue;
        }
        /* Spacial Rend. Keep each of the five camera-space cuts and
         * stagger the two fans of light. Use a thinner core for 4:3. */
        if (strncmp(name,"ew460_",6)) continue;
        const u16 group = rd16(e+0x3a);
        u16 stop;
        f32 scale = 0;
        int body = -1;
        switch (group) {
        case 1: stop=90; body=0; break;
        case 2: stop=130; body=0; scale=1.3f; break;
        case 3: case 4: case 5: case 6:
            stop=215; scale=.46f; break;
        case 8: case 9: case 10: case 11:
            stop=219; scale=.46f; break;
        case 12: stop=195; body=1; scale=1.15f; break;
        case 14: stop=262; body=1; scale=.74f; break;
        case 15: stop=226; body=1; scale=.57f; break;
        case 17: stop=258; body=1; scale=1.65f; break;
        default: continue;
        }
        if (start>=stop) continue;
        wr16(e+0x32,stop+10);
        wr16(e+0x34,stop);
        const u32 tr = rd32(e+0x3c), sc = rd32(e+0x40);
        if (body>=0 && rd8(e+0x38)==1 && tr<=bytes-28) {
            /* The closing ring follows the initial caster set. Its
             * c103 reference otherwise falls back to the target floor. */
            wr8(dxh.place+tr+4,5);
            wr8(dxh.place+tr+6,body);
            wr8(dxh.place+tr+7,5);
        }
        if (scale>0 && rd8(e+0x39)==1 && sc<=bytes-20)
            for (int j=0;j<3;j++) wrf32(dxh.place+sc+4+4*j,scale);
    }
}

/* Older Scarlet and Z-A conversions tagged every placement with the
 * normal target size, despite having just one effect for both sizes.
 * If the complete key has this legacy layout, relax only its loaded
 * placement masks. Keep the giant's real camera, pose and stage size.
 * Mixed-size keys, including all explicit giant branches, stay intact. */
static void mvfx_shared_placements(int r)
{
    const gptr key=dxh_rw(r,DX_W_PLACE);
    if (!key || dxh_rw(r,DX_W_TSIZE)!=62) return;
    const u32 n=rd32(key+0x20), off=rd32(key+0x24), bytes=dxh.place_size;
    if (!n || off>bytes || n>(bytes-off)/0x50) return;
    const gptr first=dxh.place+off;
    for (u32 i=0;i<n;i++) if (rd8(first+0x50*i+0x36)!=63) return;
    for (u32 i=0;i<n;i++) wr8(first+0x50*i+0x36,0);
}

/* WS_WAZA_EFFECT: 1 = the move's key plays (XD's .wzx is not started), 0 = XD's own animation */
int colo_moves_fx_start(u32 waza, gptr attacker, gptr defender, u32 hit_index)
{
    mv.mine = 0;
    mvl_next(0);
    const int old = classic_is(waza);   /* one of the game's own 354 (host/moves_classic.inc) */
    if ((waza < 375 && !old) || !attacker || !mvfx_load()) return 0;
    /* Z-Shed Tail has no replacement attack. Its Z opening and stat
     * reset finish before the ordinary command plays the tail transfer.
     * Keep the fallback for a pending opening and every damaging Z. */
    if (gz.user == attacker && !(waza == 880 + 20 && gz.move == waza &&
        gz.kind == 1 && !gz.power && !gz.status_pending && !gz.power_pending && !gz.in_announce)) return 0;
    /* Both support moves can arrive here as field scripts with the
     * user still in the target slot. Bind only to a live, fielded partner.
     * The second Dragon Cheer voice, camera and response belong together.
     * Leave the actual script target and the battle's move ID untouched. */
    if (waza==811+20 || waza==913+20) {
        const gptr ally = g6_is_doubles() ? g6_partner(attacker) : 0;
        if (waza==913+20) {
            if (ally && mvfx_row(40913)) waza=40913+20;
            else defender=attacker;
        }
        if (waza!=913+20) defender=ally ? ally : attacker;
    }
    /* Form variants use XD's expansion species rows, independent of
     * temporary type changes. Only choose a variant the pack supplies. */
    if (waza==906+20 && g9f_stellar(attacker) && mvfx_row(30906)) waza+=30000;
    if (waza==873+20 || waza==904+20) {
        const u32 species=figthOutPokemonGetPokemonDataId(attacker)&0xffff;
        u32 variant=0;
        if (waza==873+20) {
            /* Raging Bull: Paldean Tauros, Aqua / Blaze / Combat Breed. */
            variant=species==1120 ? 30873 : species==1121 ? 20873 : species==1122 ? 40873 : 0;
        } else {
            /* Ivy Cudgel: Teal / Cornerstone / Hearthflame / Wellspring. */
            variant=species==1099 ? 40904 : species==1161 ? 50904 :
                    species==1162 ? 20904 : species==1163 ? 30904 : 0;
        }
        if (variant && mvfx_row(variant)) waza=variant+20;
    }
    const u32 nat = old ? classic_row(waza) : waza - 20, base = waza % 10000, number = old ? base : base - 20;
    const u8* row = mvfx_row(nat);
    if (!row || (base < 375 && !old) || (!mvfx_only(nat) && !mvfx_only(number)) || mvfx_kept(number)) return 0;
    const u16 flags = dxh_be16(row+2), frames = dxh_be16(row+20);
    const u8 source = row[27];
    if (!frames || frames > 3600 || dxh_be16(row+22) > frames || row[26] > 3 || row[30] > 1 ||
        source < 1 || source > 7) return 0;
    char key[24];
    snprintf(key,sizeof key,"move-%u",nat);
    if (strncmp((const char*)row+4,key,16)) return 0;
    /* Aromatic Mist's field script selects the living partner before
     * playback but only promotes it to the battle target afterwards.
     * Bind its visual anchor to that partner for this run only. */
    if (source==1 && nat==597 && (!defender || defender==attacker) && g6_is_doubles()) {
        const gptr ally = g6_partner(attacker);
        if (ally) defender=ally;
    }
    if (!defender || (flags & 2u)) defender=attacker;
    if (g8d_active(attacker) && !mvfx_hurt_row) return 0;   /* (a Dynamaxed user's moves are Max Moves, with keys of their own. What its G-Max move left on the field hurts beside it) */
    if (mvfx_cast==attacker && mv.nat==nat && mvsent_script()) {     /* (Dragon Tail and Circle Throw: the target has been struck, and goes now) */
        if (mvfx_log()) colo_log("moves fx: move-%u: its target is sent off, and the picture is not played again\n",nat);
        mv.mine=1;
        return 1;
    }
    const int blow = mvb_next(attacker, nat, hit_index);     /* (the next strike: a run of its own, in the place of the last one's) */
    if (old && !blow) {
        const int part = classic_part(waza, nat, attacker, defender, hit_index);
        if (part >= 0) return part;
    }
    /* The part of a script that comes back to the user, or goes on to the target, after the one timeline had both (Bouncy
     * Bubble's returning water, Horn Leech, Switcheroo): only its cue is consumed, the script's HP change stays. */
    if (!old && !blow && mvfx_cast==attacker && mv.nat==nat && !(mv.flags & 5u) && classic_way_back(base, hit_index)) {
        if (mvfx_log()) colo_log("moves fx: move-%u part %u: its one timeline had it\n",nat,hit_index);
        mv.mine=1;
        return 1;
    }
    /* Flags 1 and 4 mean one timeline per use (spread, or a single
     * authored sequence containing all strikes). A single visual strike
     * such as Water Shuriken still gets its own playback for every hit. */
    /* (or the use's run is over before the length it was authored with, and the script never waited for its end) */
    const int later = !blow && mvfx_cast==attacker && mv.nat==nat && mv.r==-1 ? mvtime_later(hit_index) : 0;
    if (!blow && mvfx_cast==attacker && mv.nat==nat && ((mv.flags & 5u) || later) && mv.r==-1) {
        if (((mv.flags&1u) || later>1) && mv.tkind && mv.ukind!=3 && defender!=attacker && !dmh_off("COLO_MOVES_FX_MOTIONS") && !mvd_felt(defender)) {
            const int section=mvfx_section(3);
            const gptr seq=fightOutPokemon_GetSequencePtr(defender);
            const gptr secs=seq && rd32(seq+8)==1 ? rd32(seq+0x9c) : 0;
            if (secs && section>0 && section<=16 && rd32(secs+0xd0*(u32)section+4))
                mvfx_motion(defender,section,"spread");
        }
        if (mvfx_log()) colo_log("moves fx: move-%u additional hit %u target %08x after full timeline\n",nat,hit_index,defender);
        mvl_next(defender);
        mv.mine=1;
        return 1;
    }
    if (!blow && mvfx_cast==attacker && (mv.r == MVFX_USUM || (mv.r >= 0 && dxr[mv.r].on && dxr[mv.r].mode == 4)) && mv.user == attacker && mv.nat == nat && g8d_now() - mv.started < 2u * mv.frames + 60u) {
        if (mvfx_log()) colo_log("moves fx: move-%u again (hit %u, target %08x): the key that plays goes on\n", nat, hit_index, defender);
        if (mv.r >= 0) mvfx_target_added(defender, hit_index);
        mvl_next(defender);
        mv.mine = 1;
        return 1;   /* (a spread move's next target, a later hit: one run, as Sword's) */
    }
    if (mv.r == MVFX_USUM) mvfx_usum_stop();
    if (mv.r >= 0) mvfx_end();
    int r = MVFX_USUM;
    if (source != 3) {
        if (!dxh_open()) return 0;
        G8DMon* m = g8d_mon(attacker);
        if (!m) return 0;
        r = dxh_start(m, key, 4, defender);
        if (r < 0) { colo_log("moves fx: %s did not start: XD's own animation\n", key); return 0; }
        if (source==1 && !(rd32(dxh_rw(r,DX_W_BLOB)+0x2c)&0x100u)) mvfx_sword_bursts(r,nat);   /* (0x100: baked again, the scripts' own numbers) */
        if (source==4 || source==5) mvfx_shared_placements(r);
        /* Mode 4 owns the field and timings, with the player's regular
         * move pass for every XD draw. Keep camera-only keys alive. */
        dxh_w(r, DX_W_MODE, 3);
        dxh_w(r, DX_W_HDR, (dxh_rw(r, DX_W_HDR) & ~(1u << 31)) | 1u << 26 | 1u << 27 | 1u << 30 | (dmh_off("COLO_GMAXMOVES_FADE") ? 1u << 31 : 0u));
        if (dmh.on) dmh_w(r, DMH_UNITMODE, 1);
    }
    mv.source = source; mv.flags = flags; mv.hit_index = hit_index;
    mv.r = r; mv.user = attacker; mv.tgt = defender ? defender : attacker; mv.nat = (u16)nat;
    mv.frames = dxh_be16(row + 20); mv.hit = dxh_be16(row + 22); mv.ufr = dxh_be16(row + 24); mv.ukind = row[26];
    mv.tfr = dxh_be16(row + 28); mv.tkind = row[30];
    /* (Fire Blast, Gigaton Hammer: at this tick their scripts have shown the user again, put both home and let go of the camera. What is left
     * of their data is empty: the battle's own view comes here, not a last shot of three or seven pictures) */
    if (source==1 && nat==126 && mv.frames>200) mv.frames = 200;
    if (source==4 && nat==893 && mv.frames>225) mv.frames = 225;
    mv.user_done = mv.tgt_done = mv.cam = 0; mv.waits = 0; mv.started = g8d_now(); mv.hidden[0] = mv.hidden[1] = 0; mv.ug = 0.0f;
    mv.fps_t0 = mv.fps_w0 = 0.0; mv.fps_n = mv.fps_wn = 0; mv.fps_worst = 1e9f; mv.fps_done = 0;
    if (!mv.ukind) {   /* the move's category: XD's attack section by it */
        extern u32 colo_move_category(u32 move, u32 type);
        extern u32 wazaDB_GetZokuseiDataId(u16 id);
        const u32 c = colo_move_category(base, wazaDB_GetZokuseiDataId((u16)base)) & 0xFF;
        mv.ukind = c == 1 ? 1 : c == 2 ? 2 : 3;
    }
    mvb_new(hit_index, blow);
    mvtime_new();
    mvb_started(r);
    mvd_new(r, base);           /* (a battle of two against two: who else is meant, and where everything goes then) */
    if (mvd.on && source==1 && nat==607 && mv.frames>206) { mv.frames = 206; if (mv.hit>205) mv.hit = 205; }     /* (Hold Hands: the script takes backdrop and hands away together) */
    mvcry_new();
    classic_started(waza);
    if (mvfx_hurt_row && defender != attacker) {     /* the picture is the hurt one's. Who made the field stands opposite, mostly still as a giant: between two of them there is no room for the lens */
        extern void Sequence_SetVisibility(gptr seq, u32 visible);
        const gptr seq = fightOutPokemon_GetSequencePtr(attacker);
        dc_aside_back();
        if (seq && rd32(seq + 8) == 1 && rd8(seq + 6)) { Sequence_SetVisibility(seq, 0); mv.hidden[0] = seq; }
    }
    if (source == 3 && !mvfx_usum_begin()) {
        if (mvfx_log()) colo_log("moves fx: %s: unavailable Ultra Sun timeline, preserving XD animation\n",key);
        classic_refused();
        mvfx_end();
        return 0;
    }
    mvfx_cast=attacker;
    mv.mine = 1;
    g8s_next_gain = dxh_env("COLO_MOVES_FX_GAIN", 1000.0f) / 1000.0f;
    /* (the sound rings out by itself, as a Max Move's does: cut at the picture's end 47 moves lost a part one hears, Stealth Rock
     * its last fall. The next sound, or the battle's end, still ends it) */
    g8s_play(key, side_of_out(attacker) == 0 ? 0 : 1, (u32)mvb_from(), mvb_sound(dmh_off("COLO_MOVES_FX_RING") ? (u32)frames : 100000u), 2);
    if (source != 3) dxh_update(0);
    {
        extern u32 colo_retrace_count(void);
        colo_log("moves fx: move %s starts at retrace %u: user %08x target %08x, %u frames, hit %u, %s\n", key, colo_retrace_count(), attacker,
                 mv.tgt, mv.frames, mv.hit, mv.ukind == 1 ? "physical" : mv.ukind == 2 ? "special" : "status");
    }
    return 1;
}
/* The blow is struck: the battle's next picture is of whom it struck, as after XD's own (host/battlespeed.c). Not of one the move sends
 * off (Whirlwind, Roar: out of sight to the end) */
static void mvfx_struck(void)
{
    extern void colo_result_shot(gptr out, int away);
    /* ("X foresaw an attack!", "X chose DOOM DESIRE as its destiny!": the first turn of the two strikes nobody, and the battle's last shot is of X) */
    if (!mvfx_about && (mv.nat == 10248 || mv.nat == 10353) && !dmh_off("COLO_TURN_VIEWS")) return;
    /* (at a turn's end the script's target is still that of the turn's last move) */
    const gptr out = mvfx_about ? mvfx_about : fightTargetGetPtrAsNowFightType(0x12, 0), seq = out && (mvfx_about || out != mv.user) ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (!seq) return;
    for (u32 i = mvt.hides; i-- > 0;) {
        const u8* h = mvt.hide + 8 * i;
        if (dxh_be16(h) != mv.nat || h[4] != 1) continue;
        if (!h[5]) return;
        break;
    }
    colo_result_shot(out, (mv.hidden[1] == seq || mvd_ours(seq)) | (mvfx_about ? 2 : 0));
}
/* A further target of a move on several. His turn in the script comes when the one timeline is about to end, or over (Discharge on three), and nothing
 * was waited for then: he was struck in two ticks, over the picture of the one before. The picture is his first, with his bar as it is (as the
 * script lets go of the camera, but not later than MVL_MOST), and MVL_LEAD ticks after that comes the blow. COLO_HP_FALL=0: as before */
enum { MVL_LEAD = 6, MVL_MOST = 40 };
static struct { gptr out; int shown; u32 asked, since; } mvl;
static void mvl_next(gptr out)
{
    memset(&mvl, 0, sizeof mvl);
    if (out && out != mv.user && out != mv.tgt) mvl.out = out;
}
static int mvl_waits(void)
{
    extern int colo_hp_falls(void);
    extern void colo_result_bar(gptr out, int quick);
    extern void colo_result_bar_next(gptr out);
    extern u8 colo_mega_camera_scripted;
    const u32 now = g8d_now();
    if (!mvl.out) return 0;
    if (mvl.out != fightTargetGetPtrAsNowFightType(0x12, 0) || !colo_hp_falls()) { mvl.out = 0; return 0; }
    if (!mvl.shown) {
        mvl.shown = 1; mvl.asked = mvl.since = now;
        mvfx_struck();
        if (colo_mega_camera_scripted) colo_result_bar_next(mvl.out); else colo_result_bar(mvl.out, 0);     /* (the bar of the one before goes, not two ticks after the cut) */
        return 1;
    }
    if (colo_mega_camera_scripted && now - mvl.asked < MVL_MOST) { mvl.since = now; return 1; }
    colo_result_bar(mvl.out, 0);
    if (now - mvl.since < MVL_LEAD) return 1;
    mvl.out = 0;
    return 0;
}
/* The HP of `out` is about to change (colo_gen4_hp_set, WS_HP_DEC; flags: 0x20 at a turn's end, 0x100000 not by a hit): its bar opens now, so that
 * it falls (host/battlespeed.c) */
static void mvfx_bar(gptr out, u32 flags)
{
    extern void colo_result_bar(gptr out, int quick);
    colo_result_bar(out, mv.mine && !(flags & 0x20) && (!(flags & 0x100000) || out == mv.user));
}
/* its user's own HP change by it (recoil, a drain): and of the user, over whose bar it is. A status move that changes the target's after them (Pain Split): his bar
 * ran over the user. The user stands with his own for MVO_SEEN ticks, and then the picture is the target's, as his bar is (COLO_TURN_VIEWS=0: as before) */
enum { MVO_SEEN = 40 };
static void mvfx_own_hp(gptr out)
{
    extern void colo_result_shot(gptr out, int away);
    extern u32 colo_retrace_count(void);
    extern void GSthreadSwitch(void);
    extern void colo_battle_anim(u32 what);
    if (!mv.mine) return;
    if (out == fightTargetGetPtrAsNowFightType(0x11, 0)) { colo_result_shot(out, 0); mvo_since = mv.ukind == 3 ? colo_retrace_count() : 0; return; }
    if (!mvo_since || dmh_off("COLO_TURN_VIEWS")) return;
    while (colo_retrace_count() - mvo_since < MVO_SEEN) { colo_battle_anim(2); GSthreadSwitch(); }     /* (2: a bar moves, for the player's faster battles) */
    mvo_since = 0;
    colo_result_shot(out, 0);
}
static gptr mvfx_fed;      /* whose bar has come at the second picture of Leech Seed's end of a turn */
static int mvc_turn_view(u32 move);                              /* (host/move_camera_play.inc) */
/* WS_EFFECT_WAIT: -1 = not ours (XD's own wait), 1 = wait on, 0 = go on */
int colo_moves_fx_wait(u32 impact)
{
    if (!mv.mine) return -1;
    if (!mv.waits) mvfx_fed = 0;
    if (impact == 0xFF) {           /* XD channel 7: no wait. But Curse by one that is no Ghost: its three texts come after its picture, as in Sword (common_fx.inc: cmfx_unlit) */
        if (mv.nat != 174 || dmh_off("COLO_COMMON_FX_VALUES")) return 0;
        impact = 4;
    }
    if (impact < 4 && mvl_waits()) return 1;
    if (mv.r == -1) { if (impact >= 4) mvtime_waited(); return 0; }
    s32 f;
    if (mv.r == MVFX_USUM) {
        f = mvfx_usum_tick();
        if (f < 0) { mvfx_end(); return 0; }
    } else {
        const DxhRun* x = &dxr[mv.r];
        if (!x->on || x->mode != 4 || x->out != mv.user) {
            mvfx_end();
            return 0;
        }
        f = (s32)(g8d_now() - x->t0);
    }
    if (mv.nat == 50073 && (mvd.on || mvc_turn_view(50073)) && f >= 112 && mvfx_fed != mv.user) {     /* (Leech Seed: the picture goes to the one it feeds, xd_move_doubles_cam.inc) */
        extern void colo_result_bar(gptr out, int quick);
        mvfx_fed = mv.user;
        colo_result_bar(mv.user, 0);
    }
    if (impact >= 4) mvf_dark(f);
    if ((impact >= 4 ? mvtime_over(f) : f >= mvtime_hit()) || ++mv.waits > 4000u) {
        if (mvfx_log()) colo_log("moves fx: impact %u at frame %d (%s)\n", impact, f, mv.waits > 4000u ? "waited too long" : impact >= 4 ? "the key's end" : "the hit");
        mv.waits = 0;
        if (impact < 4) mvfx_struck();
        if (impact >= 4) {
            mvtime_waited();
            if (mv.r == MVFX_USUM) mvfx_usum_stop();   /* (its player only knows the authored length) */
        }
        return 0;
    }
    return 1;
}
/* (COLO_MOVES_FX_LOG=2: XD's own animation's sections of its user and target, each change, from WS_WAZA_EFFECT on) */
void colo_moves_fx_probe(u32 waza, gptr attacker, gptr defender, int start)
{
    if (start) face_own_next(waza, attacker, defender);      /* (host/face_turn.inc) */
    if (start && mvfx_log() >= 1) {   /* (a test's mark: XD's own animation of this move starts) */
        extern u32 colo_retrace_count(void);
        const u32 nat = waza >= 375 ? waza - 20 : waza;
        colo_log("moves fx: move xd-%u starts at retrace %u: user %08x target %08x\n", nat, colo_retrace_count(), attacker, defender);
    }
    if (mvfx_log() < 2) return;
    if (start) {
        mv.probe_t0 = g8d_now(); mv.probe_u = attacker; mv.probe_t = defender; mv.probe_su = mv.probe_st = 0xFF; mv.probe_move = (u16)waza;
        for (int w = 0; w < 2; w++) {
            const gptr seq = (w ? defender : attacker) ? fightOutPokemon_GetSequencePtr(w ? defender : attacker) : 0;
            const gptr secs = seq && rd32(seq + 8) == 1 ? rd32(seq + 0x9C) : 0;
            if (!secs) continue;
            char line[400];
            int len = snprintf(line, sizeof line, "moves fx probe: move %u %s %08x sections:", waza, w ? "target" : "user", w ? defender : attacker);
            for (int s = 0; s < 17 && len < 380; s++) {
                const u32 n = rd32(secs + 0xD0 * s + 4);
                len += snprintf(line + len, sizeof line - len, " %d:%u", s, n);
                if (n) len += snprintf(line + len, sizeof line - len, "(%u)", rd32(secs + 0xD0 * s + 0x8C));
            }
            colo_log("%s\n", line);
        }
    }
    for (int w = 0; w < 2; w++) {
        const gptr out = w ? mv.probe_t : mv.probe_u;
        const gptr seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
        if (!seq || rd32(seq + 8) != 1) continue;
        const u8 s = rd8(seq + 0x52);
        u8* was = w ? &mv.probe_st : &mv.probe_su;
        if (s != *was) {
            colo_log("moves fx probe: move %u %s section %u step %u at %u frames\n", mv.probe_move, w ? "target" : "user", s, rd8(seq + 0x53), g8d_now() - mv.probe_t0);
            *was = s;
        }
    }
}

#include "move_camera.inc"
#include "move_timing.inc"
#include "move_blows.inc"
#include "move_cries.inc"
#include "move_hits.inc"
#include "move_halves.inc"
#include "move_fell.inc"
/* a Pokemon's body reach round its feet (its joints' radius; 0.4 x its height without a model) */
static f32 model_reach_of(gptr out, f32 h)
{
    const gptr model = out ? g8d_model_of(out) : 0;
    const f32 r = model ? colo_model_joint_radius(G(model)) : 0.0f;
    return r > 1.0f ? r : 0.4f * h;
}
/* each step of a mode 4 run (dxh_update, after the stage's common words, before the player's step) */
static void mvfx_frame(int r, DxhRun* x, s32 f, const f32* feet, f32 hnow)
{
    if (r!=mv.r || mv.r<0 || x->mode!=4) {
        dxh_w(r,DX_W_STOP,1);
        return;
    }
    if(!mvp.alive){mvpose_begin(x,feet,hnow);mvb_begun();mvtime_plan(r,x,feet);}
    f=mvb_clock(mvtime_hurry(f));
    mvpose_step(f);
    mvtime_step(f);
    mvcry_step(f);
    const int self=mvp.self;
    /* Court Change, Tidy Up and the five Torque moves use the field
     * for scale. A tall receiver would inflate the burst past the frame. */
    const f32 uf=mvp.unit;
    const int field=(mv.source==1 && mv.nat==756) ||
        (mv.source==4 && ((self && mv.nat==882) || (mv.nat>=896 && mv.nat<=900)));
    const f32 ug=field ? uf : mv.ug;
    const MvActor *user=mvp.a, *other=mvp.a+(self?0:1);
    f32 tf[3];memcpy(tf,other->feet,sizeof tf);
    hnow=user->height;
    f32 th=other->height;
    /* (two against two, a move on several: the field's own axes, though the user is turned to the middle of the others) */
    const f32 lane[3]={-mvp.fz[0],0.f,-mvp.fz[2]}, *ez=mvd.wide ? lane : user->front;
    f32 ex[3]={ez[2],0.f,-ez[0]};
    dxh_v(r,DX_W_EX,ex);dxh_v(r,DX_W_EZ,ez);
    dxh_v(r,DX_W_FEET,user->feet);dxh_v(r,DX_W_OG,user->feet);
    dxh_v(r,DX_W_TFEET,tf);dxh_v(r,DX_W_TEZ,other->front);
    dxh_f(r,DX_W_THEIGHT,th);dxh_f(r,DX_W_UG,ug);
    dxh_f(r,DX_W_HNOW,hnow);dxh_f(r,DX_W_HFULL,hnow);
    dxh_w(r,DX_W_TSIZE,!self && mv.tgt && g8d_active(mv.tgt)?62:63);
    (void)self;
    {   /* the run's frame rate on the host clock (a real-clock run; deterministic runs are paced by the recorder) */
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        const double now = (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
        if (!mv.fps_n) mv.fps_t0 = mv.fps_w0 = now;
        mv.fps_n++; mv.fps_wn++;
        if (now - mv.fps_w0 >= 0.5) { const f32 w = (f32)((double)mv.fps_wn / (now - mv.fps_w0)); if (w < mv.fps_worst) mv.fps_worst = w; mv.fps_w0 = now; mv.fps_wn = 0; }
        if (!mv.fps_done && f >= (s32)mv.frames && mv.fps_n > 30 && now > mv.fps_t0) {
            mv.fps_done = 1;
            colo_log("moves fx: move-%u run: %u frames in %.2f s: %.1f a second, the worst half second %.1f\n", mv.nat, mv.fps_n,
                     now - mv.fps_t0, (double)mv.fps_n / (now - mv.fps_t0), (double)(mv.fps_worst > 1e8f ? 0.0f : mv.fps_worst));
        }
    }
    if (f >= (s32)mv.frames) mvfx_show_all();
    if (mvd.on) mvd_others(x->cam,f);           /* (two against two: the camera knows who is there) */
    /* Sword's shots */
    if (dxh_env("COLO_MOVES_FX_CAM", 1.0f) > 0.5f && f < (s32)mv.frames) {
        f32 eye[3], at[3], fov;
        if (mvfx_camera(x, f, feet, hnow, tf, th, uf, eye, at, &fov)) {
            mvh_hold(f, eye, at, &fov);
            dxh_v(r, DX_W_CAM_EYE, eye); dxh_v(r, DX_W_CAM_AT, at); dxh_f(r, DX_W_CAM_FOV, fov);
            dxh_w(r, DX_W_CAM_ON, 1);
            if (mvfx_log() && (!x->cam || (f % 60) == 0))
                colo_log("moves fx: frame %d: camera (%.1f %.1f %.1f) -> (%.1f %.1f %.1f) fov %.1f; user (%.1f %.1f %.1f) %.1f high, target (%.1f %.1f %.1f) %.1f high, unit %.4f\n",
                         f, (double)eye[0], (double)eye[1], (double)eye[2], (double)at[0], (double)at[1], (double)at[2], (double)fov,
                         (double)feet[0], (double)feet[1], (double)feet[2], (double)hnow, (double)tf[0], (double)tf[1], (double)tf[2], (double)th, (double)uf);
            x->cam = 1;
        } else if (x->cam) { dxh_w(r, DX_W_CAM_ON, 2); x->cam = 0; }
    } else if (x->cam) { dxh_w(r, DX_W_CAM_ON, 2); x->cam = 0; }
    if (mvd.on) mvd_others(x->cam,f);
    else if (x->cam && mxp_giant_aside(f)) {}   /* (host/max_points.inc) */
    else if (x->cam && mvpose_alone(f))
        dxh_others(mvp.a[0].seq,mvp.a[1].seq,0);
    else if (x->cam) mvpose_trainers();
    else dxh_others(0,0,1);
    if (mvfx_log() && (f % 60) == 0)
        colo_log("moves fx: frame %d: %u particles, %u sets, unit %.4f (field %.4f)\n", f, dxh_rw(r, DX_W_LIVE), dxh_rw(r, DX_W_SETS), (double)ug, (double)uf);
}
/* A dimming plane must remain behind the animated actor. The guest has
 * its original feet and height. Return the extra view-space depth after
 * applying the same pose as the draw, including the rotated height axis. */
f32 colo_move_depth_shift(u32 r,u32 who,f32 vx,f32 vy,f32 vz,f32 h)
{
#if MVFX_POSE_OFFSET
    if (!mvp.alive || !mvp.enabled || mv.r<0 || (u32)mv.r!=r || who>1 || dxr[r].mode!=4) return 0;
    MvActor *a=&mvp.a[mvp.self ? 0 : who];
    f32 mat[3][3], d[3], size=1;
    mvpose_matrix(a,mat);
    for (int k=0;k<3;k++) {
        d[k]=a->delta[k]+.5f*h*(mat[k][1]-(k==1));
        size=fmaxf(size,fabsf(a->scale[k]));
    }
    const f32 farther=.75f*h*(size-1)-(vx*d[0]+vy*d[1]+vz*d[2]);
    return isfinite(farther) && farther>0 ? farther : 0;
#else
    (void)r;(void)who;(void)vx;(void)vy;(void)vz;(void)h;
    return 0;
#endif
}
/* the battle ends: nothing of a move is left */
static void mvfx_reset(void)
{
    if (mv.r == MVFX_USUM) mvfx_usum_stop();
    if (mv.r >= 0 || mv.user) mvfx_end();
    mvfx_new_use();
}
#else
int colo_moves_fx_start(u32 waza, gptr attacker, gptr defender, u32 hit_index) { (void)waza; (void)attacker; (void)defender; (void)hit_index; return 0; }
int colo_moves_fx_wait(u32 impact) { (void)impact; return -1; }
void colo_moves_fx_probe(u32 waza, gptr attacker, gptr defender, int start) { (void)waza; (void)attacker; (void)defender; (void)start; }
#endif
