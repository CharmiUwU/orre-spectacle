"""Apply the campaign adapters to a clean local Spectacle checkout."""
from pathlib import Path

HERE = Path(__file__).resolve().parent


def change(text, a, b, count=1):
    if text.count(a) != count:
        raise ValueError(f'Unexpected 11g code near {a[:70]!r}. Use the full 11g Preview 2 kit.')
    return text.replace(a, b)


def controls(src):
    # A Pokémon has at most one of these switches. Respect the current move
    # window and its own cancel / focus handling, including the second battler.
    decl = """extern int colo_gen8_dynamax_possible(gptr out);
extern int colo_gen8_dynamax_armed(gptr out, int on);
extern u32 story_max_label(int on);
static int story_special(gptr out)
{
    if (!out) return 0;
    if (colo_gen6_mega_possible(out)) return 1;
    if (colo_gen6_z_possible(out)) return 2;
    return colo_gen8_dynamax_possible(out) ? 3 : 0;
}
static int story_switch(gptr out, int kind, int on)
{
    if (kind == 3) return colo_gen8_dynamax_armed(out, on);
    if (kind == 2) return colo_gen6_z_armed(out, on);
    return kind == 1 ? colo_gen6_mega_armed(out, on) : 0;
}
"""
    p = src/'host/quickmoves.c'
    t = change(p.read_text(), 'extern gptr colo_gen6_ui_picture(u32 i);', decl+'extern gptr colo_gen6_ui_picture(u32 i);')
    start = t.index('    int z = !colo_gen6_mega_possible(out);')
    end = t.index('    menuPlaySe(id, on ?',start)
    t = t[:start]+"""    const int kind = story_special(out);
    if (!kind) return 0;
    int on = !story_switch(out, kind, -1);
    story_switch(out, kind, on);
"""+t[end:]
    t = change(t, 'z ? "z-move" : "mega evolution"', 'kind == 3 ? "dynamax" : kind == 2 ? "z-move" : "mega evolution"')
    t = change(t, 'out && (colo_gen6_mega_possible(out) || colo_gen6_z_possible(out))', 'story_special(out)')
    p.write_text(t)
    p = src/'host/movecategory.c'
    t = p.read_text()
    start = t.index('static int special_of(gptr out)')
    end = t.index('\n',start)
    t = t[:start]+decl+t[end:]
    t = t.replace('special_of(out)', 'story_special(out)')
    t = change(t,'z ? colo_gen6_z_armed(out, -1) : colo_gen6_mega_armed(out, -1)', 'story_switch(out, story_special(out), -1)',2)
    t = change(t,'u32 key = z ? colo_gen6_z_message(on |','u32 key = story_special(out) == 3 ? story_max_label(on | (button ? 0 : 2)) : z ? colo_gen6_z_message(on |')
    t = change(t,'u32 key = z ? colo_gen6_z_message(on) :','u32 key = story_special(out) == 3 ? story_max_label(on) : z ? colo_gen6_z_message(on) :')
    t = change(t,'const int z = story_special(out) == 2;', 'const int z = story_special(out) == 2;\n    const int max = story_special(out) == 3;')
    t = change(t,'const u32 glow = z ?', 'const u32 glow = max ? 0xFF1658u : z ?')
    p.write_text(t)
    p = src/'host/gen4.c'
    p.write_text(p.read_text()+"""
#include "story_trainers.h"
void story_power(gptr out, int cpu)
{
    if (!cpu || !out || !g8d_can(out)) return;
    gptr p = fightOutPokemonGetPokemonPtr(out);
    if (!p) return;
    const u32 species = figthOutPokemonGetPokemonDataId(out) & 65535;
    const u32 lv = figthOutPokemonGetLevel(out) & 255;
    const u32 first = pokemonGetStatus(p, 0, 0x7F, 0) & 65535;
    for (unsigned i = 0; i < sizeof(story_max_users)/sizeof(*story_max_users); ++i) {
        const unsigned short *r = story_max_users[i];
        if (species == r[0] && lv == r[1] && first == r[2]) {
            colo_gen8_dynamax_want(out);
            return;
        }
    }
}
u32 story_max_label(int on)
{
    return MSG((on & 2) ? ((on & 1) ? M8D_PILL_R_ON : M8D_PILL_R) :
                           (on & 1) ? M8D_PILL_ON : M8D_PILL);
}
""")
    p = src/'host/online.c'
    t = change(p.read_text(),'extern void colo_gen6_mega_chosen(', 'extern void colo_gen8_dynamax_chosen(gptr, int);\nextern void colo_gen6_mega_chosen(')
    for k in '10':
        a = '    colo_gen6_mega_chosen(pokemon, '+k+','
        t = change(t,a,'    colo_gen8_dynamax_chosen(pokemon, '+k+');\n'+a)
    p.write_text(t)
    for file, battler in [('online.c', 'pokemon'), ('xd/online.c', 'fop')]:
        p = src/'host'/file
        a = '    colo_gen8_dynamax_chosen('+battler+', 1);'
        p.write_text(change(p.read_text(), a, a+'\n    extern void story_power(gptr,int);\n    story_power('+battler+', mega_auto('+battler+'));'))


def colosseum(src):
    p = src/'tools/link.py'
    t = change(p.read_text(), " + [P + '/host/orre11_menu.m']", "")
    t = change(t, 'if game.XD: WRAP += \',--wrap=fightOutPokemonMaxHpWaruValue', 'WRAP += \',--wrap=fightOutPokemonMaxHpWaruValue')
    t = change(t, 'if game.XD: WRAP += \',--wrap=fightOutPokemonKizetuEffect', 'WRAP += \',--wrap=fightOutPokemonKizetuEffect')
    p.write_text(t)
    # Colosseum accesses the defender via the floor's status field 0x42,
    # and the battler's original party pointer through field 0xd5.
    p = src/'host/gen8_dynamax.inc'
    t = p.read_text()
    t = change(t, 'static void g8d_cut_camera(', 'extern void GSthreadSwitch(void);\nextern void colo_xd_mega_camera(gptr seq);\nstatic void g8d_cut_camera(')
    t = change(t, 'out ? fightOutPokemon_GetMotoFightPokemonPtr(out) : 0;', 'out ? pokemonGetStatus(out, 0, 0xD5, 0) : 0;')
    t = change(t, 'fightOutPokemonCheckWriteJoutaiDataId', 'fightPokemonCheckWriteJoutaiDataId',2)
    t = change(t, 'fightFloor_SetDefensePokemonPtr(0, ', 'fightFloorSetStatus(0, 0, 0x42, 0, ',4)
    start = t.index('static gptr g8d_model_of(gptr out)\n{')
    pos = t.index('    (void)out; return 0;',start)
    t = t[:pos]+'''    gptr seq = out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;
    return seq ? wazaSequenceOwnerGetModel(seq) : 0;
'''+t[t.index('#endif',pos):]
    start=t.index('static int g8d_remake(gptr out)\n{')
    pos=t.index('    (void)out; return 0;',start)
    t=t[:pos]+'''    gptr before = g8d_model_of(out);
    if (!before) return 0;
    colo_gen6_remake_model(out);
    return g8d_model_of(out) != before;
'''+t[t.index('#endif',pos):]
    t=t.replace('GSthreadSwitch();','_threadSwitch();')
    start=t.index('static void g8d_down_play(G8DMon* m)')
    pos=t.index('if (p) pokemonPlayVoice(p);',start)
    t=t[:pos]+'''if (p) {
                extern u32 fightOutPokemonGetVoiceSndId(gptr);
                extern u32 soundStart(u32,u32,u32,u32);
                soundStart((u16)fightOutPokemonGetVoiceSndId(out),0,255,0);
            }'''+t[pos+len('if (p) pokemonPlayVoice(p);'):]
    p.write_text(t)
    p=src/'host/gen6_mega.inc'
    p.write_text(change(p.read_text(), 'else if (p) pokemonPlayVoice(p);', """else if (p && g6m_fx_out) {
            extern u32 fightOutPokemonGetVoiceSndId(gptr);
            extern u32 soundStart(u32,u32,u32,u32);
            soundStart((u16)fightOutPokemonGetVoiceSndId(g6m_fx_out),0,255,0);
        }"""))
    p = src/'host/pokemonpacks.c'
    t = p.read_text()
    addon=(src/'host/xd/packs.c').read_text()
    start=addon.index('static void read_addon(void)')
    addon=addon[start:addon.index('\n}',start)+3].replace('align4(at + size)','align(at + size, 4)')
    t=change(t, 'static int read_file(const char* path)',addon+'\nstatic int read_file(const char* path)')
    mark='    if (looks && !colo_pack_looks_read'
    pos=t.index('\n',t.index(mark))
    t=t[:pos]+'\n    read_addon();'+t[pos:]
    p.write_text(t)
    p = src/'host/xd/ash_music.c'
    a=change(p.read_text(),'    colo_harness_ash_music(on,reason);','')
    (src/'host/ash_theme.c').write_text(a)
    p=src/'port_src/megafx.c'
    p.write_text(change(p.read_text(),'mfx_update(steps);','extern void colo_dynamax_update(u32); mfx_update(steps); colo_dynamax_update(steps);'))


def adapt(src, game):
    controls(src)
    if game=='colosseum':
        colosseum(src)
        scene(src)
        bond(src)
        zpower(src)
    else:
        venues(src)
    p=src/'host/main.c'
    t=change(p.read_text(), '    extern int orre11_menu(void);\n    if (!orre11_menu()) return 0;', '')
    p.write_text(t)
    p=src/'host/orre11.inc'
    t=p.read_text()
    t=change(t,'%s/.orre-spectacle-11g','%s/.orre-shadow-stones-'+game)
    t=t.replace('Orre XD 11g','Shadow Stones').replace('battle packs ready.', 'story and battle packs ready.')
    p.write_text(t)


def scene(src):
    p=src/'host/gen6_mega.inc'
    t=p.read_text()
    t=change(t, """        wazaSequenceOwnerFree(old);
        /* (made hidden""","""        extern void colo_megafx_model(void*, void*);
        colo_megafx_model(G(wazaSequenceOwnerGetModel(old)), G(wazaSequenceOwnerGetModel(made)));
        wazaSequenceOwnerFree(old);
        /* (made hidden""")
    p.write_text(t)
    p=src/'port_src/megafx.c'
    t=p.read_text()
    t=t[:t.index('/* (version 5')]+(HERE/'camera.inc').read_text()+t[t.index('static void* mfx_camera_now'):]
    p.write_text(t)
    p=src/'tools/link.py'
    hook='_cameraLoadCameraMatrix__FP9_GScamera12GSgfxLayerID'
    a="WRAP += ',--wrap=fightOutPokemonMaxHpWaruValue'"
    p.write_text(change(p.read_text(),a,a+"\nWRAP += ',--wrap="+hook+"'"))
    (src/'host/story_camera.c').write_text(f"""
extern void story_camera_matrix(void);
extern void __real_{hook}(void);
void __wrap_{hook}(void)
{{
    story_camera_matrix();
    __real_{hook}();
}}
""")


def bond(src):
    p = src/'host/gen7_battle_bond.inc'
    t = change(p.read_text(), '#if COLO_XD\n', 'extern gptr wazaSequenceOwnerGetModel(gptr); extern gptr colo_low_alloc(u32);\n')
    t = t[:t.rindex('#endif')]
    t = change(t, 'out ? fightOutPokemon_GetSequencePtr(out) : 0;', 'out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;')
    t = change(t, 'rd32(seq + 8) != 1 || !rd32(seq + 0x94)', '!wazaSequenceOwnerGetModel(seq)')
    a=t.index('    if (GSmemGetLargestFree()')
    t=t[:a]+'''    static gptr storage;
    if (!storage) storage = colo_low_alloc(GAME_BYTES);
    at = storage;
'''+t[t.index('    if (!at ||',a):]
    p.write_text(change(t,'    if (at) GSmemFree(at);\n',''))
    p = src/'host/gen7_abilities.inc'
    t = change(p.read_text(), '#if COLO_XD\n    if (pokemon &&', '    if (pokemon &&')
    t = change(t,'#endif\n    return 0;\n}\n/* Only this party','    return 0;\n}\n/* Only this party')
    t = change(t, '#if COLO_XD\n    if (!g6vol(out)', '    if (!g6vol(out)')
    t = change(t, '#else\n    g6_set_form(out, 1, M7_BOND);\n#endif\n', '')
    t = change(t,'        GSmemFree(block);','        (void)block;')
    p.write_text(t)
    p = src/'host/gen6_mega.inc'
    t = change(p.read_text(), '#if COLO_XD\n    if (what == 3 && a == 3 && g7ash_file) g7ash_reveal(g6m_fx_out);',
               '    if (what == 3 && a == 3 && g7ash_file) g7ash_reveal(g6m_fx_out);\n#if COLO_XD')
    start = t.index('#if COLO_XD\n    {\n        /* Source frames 54')
    end = t.index('#endif', start)
    t = t[:start]+t[start+len('#if COLO_XD\n'):end]+t[end+len('#endif'):]
    start = t.index('static void cmd6_mega_swap(u32 pc)\n{')
    pos = t.index('    gptr made = old ?', t.index('#else',start))
    field = t[t.index('    G6Volatile* bond =',start):t.index('    gptr made = old ?',start)]
    t = t[:pos]+field+t[pos:]
    pos = t.index('    if (made) {',pos)
    t = t[:pos]+'    if (bond && !made) bond->form_shown = last_form;\n'+t[pos:]
    p.write_text(t)
    p = src/'port_src/musyx_dsp.c'
    t = change(p.read_text(), 'static s32 mixL[FRAME]', '''extern int colo_ash_theme_frame(void);
extern int colo_ash_bgm_gain(void);
extern s32 colo_ash_theme_sample(int i,int ch);
extern int colo_megafx_sound_frame(void);
extern s32 colo_megafx_sound_bus(int i, int ch);
extern int colo_dynamax_sound_frame(void);
extern s32 colo_dynamax_sound_bus(int i, int ch);
static s32 mixL[FRAME]''')
    t = change(t, '    return colo_volume_group(voice_music(v) == 1);',
               '    return voice_music(v) == 1 ? colo_volume_group(1) * colo_ash_bgm_gain() / 256 : colo_volume_group(0);')
    a = '    for (i = 0; i < FRAME; i++) mixL[i] = mixR[i] = 0;'
    t = change(t,a,'    const int ash = colo_ash_theme_frame();\n'+a)
    t = change(t,'    if (music) for (i = 0; i < FRAME; i++) { mixL[i] += colo_music_bus(i, 0); mixR[i] += colo_music_bus(i, 1); }','''    const int mega = colo_megafx_sound_frame(), max = colo_dynamax_sound_frame();
    for (i = 0; i < FRAME; ++i) {
        if (music) {
            mixL[i] += colo_music_bus(i, 0) * colo_ash_bgm_gain() / 256;
            mixR[i] += colo_music_bus(i, 1) * colo_ash_bgm_gain() / 256;
        }
        if (ash) { mixL[i] += colo_ash_theme_sample(i,0); mixR[i] += colo_ash_theme_sample(i,1); }
        if (mega) { mixL[i] += colo_megafx_sound_bus(i,0); mixR[i] += colo_megafx_sound_bus(i,1); }
        if (max) { mixL[i] += colo_dynamax_sound_bus(i,0); mixR[i] += colo_dynamax_sound_bus(i,1); }
    }''')
    p.write_text(t)


def zpower(src):
    # Compile the same MGFX player and indices as the XD build. Colosseum
    # stores each actor on a sequence owner with a different model layout.
    for file in ['host/gen4.c','host/gen6_moves.inc','host/gen6_zmove.inc']:
        p=src/file
        t=p.read_text()
        if p.name=='gen4.c':
            t=change(t,'#if COLO_XD\n#include "xd_zfx.inc"', '#include "story_zfx.inc"\n#if COLO_XD')
        for a in ('static void zfx_', '    if (ws_instead_of_move_animation == zfx_', '        [X6_Z_FX', '    if (zfx_enabled()', '        if (zfx_enabled()', '        ws_instead_of_move_animation = 0;', '    /* Only the new status rows'):
            t=t.replace('#if COLO_XD\n'+a,'#if 1\n'+a)
        if p.name=='gen6_zmove.inc':
            t=change(t, '#if COLO_XD\nstatic int zfx_enabled', '#if 1\nstatic int zfx_enabled')
        p.write_text(t)
    p=src/'port_src/megafx.c'
    t=change(p.read_text(),'#include "megafx_core.inc"','#define MFX_Z 1\n#include "megafx_core.inc"')
    player=(src/'port_src/xd/zfx.inc').read_text()
    player=player.replace('if (mfx_held) cameraMoveStop();','').replace('if (mfx_held) mfx_camera','if (scene.on) mfx_camera')
    t=change(t,'void colo_megafx_update(u32 steps)',player+"""
f32 story_span(void* model,u32 field)
{
    f32 lo[3],hi[3];
    u32 n=0;
    if (!model) return 0;
    mfx_model_matrices(model);
    mfx_joints(mfx_model_jobj(model),lo,hi,&n);
    if (!n) return 0;
    if (field==2) return (hi[0]-lo[0]+hi[2]-lo[2])*.25f;
    return field ? hi[1] : lo[1];
}
extern void colo_zfx_clock(u32);
void colo_megafx_update(u32 steps)""")
    t=change(t,'mfx_update(steps);','mfx_update(steps); colo_zfx_clock(steps);')
    t=change(t,'return mfx_any();','return mfx_any() || zfx_run.on;')
    t=change(t,'if (link == 0) mfx_draw(HSD_CObjGetCurrent(), NULL);','if (link == 0) { mfx_draw(HSD_CObjGetCurrent(), NULL); zfx_draw(HSD_CObjGetCurrent(), NULL); }')
    p.write_text(t)
    t=(src/'host/xd_zfx.inc').read_text()
    t=t.replace('extern void Sequence_GetRotation(gptr seq, gptr rot);','').replace('extern void Sequence_SetRotation(gptr seq, gptr rot);','')
    common=(src/'host/gen8_dmxfx.inc').read_text()
    t='\n'.join(l for l in common.splitlines() if l.startswith(('static u32 dxh_be32(', 'static u16 dxh_be16(', 'static f32 dxh_bef(')))+'\n'+(HERE/'fx.inc').read_text()+t
    t=t.replace('#if __has_include("xd_zdance.inc")','#if 0')
    t=t.replace('fightOutPokemon_GetSequencePtr(', 'story_owner(').replace('Sequence_SetVisibility(', 'wazaSequenceOwnerSetVisibility(')
    t=t.replace('!!rd8(seq+6)','!!wazaSequenceOwnerIsVisible(seq)').replace('!!rd8(zfx.seq[i]+6)','!!wazaSequenceOwnerIsVisible(zfx.seq[i])')
    t=t.replace('colo_model_joint_span(','story_span(').replace('colo_model_joint_radius(G(model))','story_span(G(model),2)')
    t=t.replace('GSthreadSwitch();','_threadSwitch();').replace('rd32(zfx.seq[0]+0x34)','0')
    t=t.replace('if (p) pokemonPlayVoice(p);','''if (p) {
            extern u32 fightOutPokemonGetVoiceSndId(gptr);
            extern u32 soundStart(u32,u32,u32,u32);
            soundStart((u16)fightOutPokemonGetVoiceSndId(zfx.out[0]),0,255,0);
        }''')
    t=t.replace('dxh_heap_free()','STORY_CLIP_BYTES')
    t=t.replace('GSmemAllocAlign(row->bytes,32)','story_clip(row->bytes)')
    t='\n'.join(l for l in t.splitlines() if not any(s in l for s in ('dxh_others(', 'dxh_hud', 'gmm_keep_drawn(', 'GSmemGetLargestFree()', 'GSmemFree(zfx.block)', 'dxh_trainer_seq(', 'mv.r==MVFX_USUM','Sequence_DoAnimation(')))+'\n'
    t=change(t,'    if (zfx.on || !(ordinary ?', '    if (dance) return 0;\n    if (zfx.on || !(ordinary ?')
    t=t.replace("    const u16* room=gmm_room();","")
    i=t.index("    if (!gmm_clear(room,eye,floor")
    t=t[:i]+t[t.index("    zfx_view(eye,at,fov);",i):]
    (src/'host/story_zfx.inc').write_text(t)


def venues(src):
    p=src/'host/xd/stages.c'
    p.write_text(p.read_text()+(HERE/'venues.inc').read_text())
    p=src/'tools/link.py'
    a="WRAP += ',--wrap=fightMenuYesNo,--wrap=fightMenuWazaWasure'"
    p.write_text(change(p.read_text(),a,a+"\nWRAP += ',--wrap=fightEncountDataBiosGetFightFloorDataId'"))
