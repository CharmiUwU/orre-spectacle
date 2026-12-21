"""Bind the 11g players to Colosseum's sequence owners, views and effect waits."""
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent


def span(t, start, end, replacement):
    i = t.index(start)
    j = t.index(end, i + len(start))
    return t[:i] + replacement + t[j:]


def native(t):
    # Different GSmodel layout, 0xd4-byte action rows on the native owner.
    t = t.replace('fightOutPokemon_GetSequencePtr(', 'story_owner(')
    t = t.replace('Sequence_SetVisibility(', 'wazaSequenceOwnerSetVisibility(')
    t = t.replace('GSthreadSwitch();', '_threadSwitch();')
    t = re.sub(r'rd8\((seq|a->seq|zd\.shown\[i\]|zd\.trainer|zfx\.seq\[i\])\s*\+\s*6\)', r'wazaSequenceOwnerIsVisible(\1)', t)
    t = re.sub(r'rd32\(seq\s*\+\s*8\)\s*(==|!=)\s*1', lambda m: ('!' if m[1]=='!=' else '')+'story_model(seq)', t)
    t = re.sub(r'rd32\(seq\s*\+\s*0x9[cC]\)', 'rd32(seq+0x2c)', t)
    t = re.sub(r'0x[dD]0\s*\*', '0xd4 *', t)
    t = t.replace('0x80)?0x14:0xc','0x80)?0xc:0x8').replace('0x80u)?0x14:0xc','0x80u)?0xc:0x8')
    t = t.replace('rd32(0x80478170u + 16 * r)', 'story_grid(3*r)')
    t = t.replace('rd32(0x80478170u + 16 * (k / 3) + 4 * (k % 3))','story_grid(k)')
    t = t.replace('rd32(0x80478170u+16*(i/3)+4*(i%3))','story_grid(i)')
    t = t.replace('rd32(0x80478170u+16*(k/3))','story_grid(k)')
    t = t.replace('GSmemGetLargestFree()', 'story_room()').replace('GSmemAllocAlign(', 'story_alloc(').replace('GSmemFree(', 'story_free(')
    t = t.replace('rd8(seq + 0x52)','rd16(seq + 0x32)').replace('rd8(seq + 0x53)','rd16(seq + 0x34)')
    t = t.replace('seq + 0x54','seq + 0x18')
    return t


def player(src):
    base = src/'port_src'
    t = (base/'xd/dmxfx.c').read_text()
    t = t.replace('static inline void GXEnd(void) {}','')
    t = t.replace('../../host/', '../host/')
    t = t.replace('#include "dmx', '#include "xd/dmx').replace('#include "max_contact.inc"', '#include "xd/max_contact.inc"').replace('#include "xd_prop_draw.inc"', '#include "xd/xd_prop_draw.inc"')
    t = span(t, 'extern u8 colo_mega_camera_scripted;', '#define DJ_NEXT', (HERE/'player.inc').read_text())
    t = t.replace('0x80) ? 0x14 : 0x0C','0x80) ? 0x0C : 0x08').replace('GSmodelUpdate(', 'GSmodelForceAnimTransformUpdate(')
    t = span(t, '    {\n        /* Match colo_model_joint_height', '    return what ? hi : lo;', '')
    t += '\nf32 colo_model_joint_height(void* model) { return colo_model_joint_span(model,1)-colo_model_joint_span(model,0); }\n'
    (base/'storyfx.c').write_text(t)


def install(src):
    h=src/'host'
    player(src)
    # Reserve room for reusable texture pages before Metal starts allocating.
    p=h/'colo.h'
    p.write_text(p.read_text().replace('COLO_LOW_BASE 0x70000000u','COLO_LOW_BASE 0x60000000u'))
    p=src/'tools/link.py'
    mark="WRAP += ',--wrap=fightOutPokemonMaxHpWaruValue'"
    p.write_text(p.read_text().replace(mark,mark+"\nWRAP += ',--wrap=HSD_JObjDispAll,--wrap=fightWazaDoEffectFunc,--wrap=wazaSequenceSysIsAllEnd'"))
    p=h/'gen4.c'
    t=p.read_text().replace('#if COLO_XD\nstatic void mvfx_new_use', '#if 1\nstatic void mvfx_new_use').replace('#if COLO_XD\n    mvfx_new_use();','#if 1\n    mvfx_new_use();')
    t=t.replace('#include "gen8_dynamax.inc"', '#include "story_actors.inc"\n#include "gen8_dynamax.inc"')
    t=t.replace('#include "story_zfx.inc"', '#include "story_zfx.inc"\n#include "story_moves.inc"')
    p.write_text(t)
    (h/'story_actors.inc').write_text((HERE/'fx.inc').read_text())
    (h/'story_moves.inc').write_text((HERE/'move-hooks.inc').read_text())
    p=h/'gen8_dynamax.inc'
    t=p.read_text()
    for s in ['extern f32 colo_model_joint_height','    f32 h = model','static void xdmax_release','    return g8_cut_wanted;',
              '    gptr seq = fightOutPokemon_GetSequencePtr(out);','    if (!g8_giants) return;', '    /* Let the preceding move', '    /* Let XD slide', '    /* Reopen once, even if',
              '    /* Retain the original Guard check']:
        t=t.replace('#if COLO_XD\n'+s, '#if 1\n'+s)
    # The US disc's Protect script uses the Colosseum opcodes for consume
    # PP, Protect, effect, wait and message. Preserve its own failure branch.
    for i,xd,colo in [(2,'04','03'),(3,'79','77'),(4,'0a','09'),(5,'0b','0a'),(7,'14','13')]:
        old=f'rd8(guard + {i}) == 0x{xd}'
        if t.count(old)!=1:
            raise ValueError('Unrecognized 11g Guard sequence')
        t=t.replace(old,f'rd8(guard + {i}) == 0x{colo}')
    t=span(t, '    int other = 0;', 'static int g8_cut_wanted', '    (void)seq;\n}\n')
    t=t.replace('colo_xd_mega_camera(0);','colo_dmxfx_camera();')
    t=t.replace('static void xdmax_release(void);','extern void colo_dmxfx_camera(void);\nstatic void xdmax_release(void);')
    t=t.replace('if (p) pokemonPlayVoice(p);','if (p) story_cry(m->out);')
    t=span(t,'        extern gptr windowSearchID(s32 id);','        dxh_hud_closed = 1;', '')
    p.write_text(native(t))
    p=h/'gen8_dmxfx.inc'
    t=p.read_text().replace('#if COLO_XD','#if 1',1)
    t=span(t,'extern gptr GSmemAllocAlign','extern void colo_dmxfx_step','')
    t=span(t,'static u32 dxh_heap_free(void)\n{','static u32 dmh_heap_free(void) {','static u32 dxh_heap_free(void) {return story_room();}\n')
    t=span(t,'static gptr dxh_trainer_seq(gptr out)','/* each Dynamaxed Pokemon', '''static gptr dxh_trainer_seq(gptr out) {
    gptr trainer=out ? fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0,out) : 0;
    return trainer ? fightTrainerGetStatus(trainer,0,0x4c,0) : 0;
}
static gptr dxh_model_of_seq(gptr seq) { return story_model(seq); }
''')
    cut='if (trainer_shot || dxh_camera_at(x, f, eye, at, &fov, ot, feet)) {'
    if t.count(cut)!=1: raise ValueError('Missing 11g entrance camera')
    t=t.replace(cut,cut+'\n'+(HERE/'entrance.inc').read_text())
    t=t.replace('dxh_others(seq, x->mode == 2 ? 0 : tseq, 0)', 'dxh_others(seq, x->mode == 2 || f >= 438 ? 0 : tseq, 0)')
    t=t.replace('extern u16 fightFloor_GetFightFloorDataId(gptr floor);','extern u16 story_camera_room(gptr floor);\n#define fightFloor_GetFightFloorDataId story_camera_room')
    p.write_text(native(t))
    for name in ('moves_fx','move_motion','max_pose','xd_throw','xd_wideuse','xd_zdance','move_camera','gmm_director','max_probe'):
        p=h/(name+'.inc')
        t=p.read_text()
        if name=='moves_fx':
            t=t.replace('#if COLO_XD','#if 1',1).replace('gz.move == waza','g6_national(gz.move) + 20 == waza')
        p.write_text(native(t))
    t=(h/'xd_zfx.inc').read_text().replace('rd32(zfx.seq[0]+0x34)','0')
    t=t.replace('if (p) pokemonPlayVoice(p);','if (p) story_cry(zfx.out[0]);')
    (h/'story_zfx.inc').write_text(native(t))
    (h/'story_max.cpp').write_text('#include "xd/max_draw.cpp"\n')
    p=h/'moves_fx.inc'
    t=p.read_text().replace('colo_move_category(base, wazaDB_GetZokuseiDataId((u16)base))','colo_move_category(base-17, wazaGetStatus(0, base-17, 3, 0))')
    p.write_text(t)
    p=h/'gen8_dmxfx.inc'
    p.write_text(p.read_text().replace('colo_GXGetCPUFifo(), colo_GXGetGPFifo()', '0u, 0u'))
    p=h/'xd_throw.inc'
    t=p.read_text().replace('HSD_LObjSetupInit(', 'HSD_LObjSetup(')
    # Colosseum takes over the perspective after the final authored frame.
    t=t.replace('        fadeSetToBlackInIfBlack(reset ? .02f : .30f);','')
    t=t.replace('        fadeSetToBlackOutIfNotBlack((1036-f)/60.f);','')
    p.write_text(t)
    p=h/'xd_zbody.inc'
    p.write_text(native(p.read_text()))
    # Wes has 62 matching joints in Colosseum. The last, extra child of
    # the root in the XD clip is a prop socket. Keep the 63-matrix stride.
    p=h/'xd_zdance.inc'
    t=p.read_text().replace('if(zdance_bind(zd.root,r,-1,0)==(int)r->joints)', '''const int bound=zdance_bind(zd.root,r,-1,0);
        if(bound==(int)r->joints || (bound==62 && r->joints==63 && r->parents[62]==0))''')
    t=t.replace('const gptr j=zd.joints[i];','const gptr j=zd.joints[i]; if (!j) continue;')
    p.write_text(t)
    p=h/'xd_throw.inc'
    t=p.read_text().replace('if(n==(int)xdm.rigs[i].n &&','if((n==(int)xdm.rigs[i].n || (n==62 && xdm.rigs[i].n==63 && !xdm.rigs[i].parent[62])) &&')
    t=t.replace('int n=xdmax_tree(root,parents,-1,0);','memset(xdm.nodes,0,sizeof xdm.nodes);\n        int n=xdmax_tree(root,parents,-1,0);')
    t=t.replace('gptr j=xdm.nodes[i];','gptr j=xdm.nodes[i]; if (!j) continue;')
    p.write_text(t)
    (h/'story_arenas.c').write_text((HERE/'arenas.inc').read_text())
    p=src/'tools/link.py'
    p.write_text(p.read_text().replace(mark,mark+"\nWRAP += ',--wrap=fightEncountDataBiosGetFightFloorDataId,--wrap=HSD_ArchiveParse'"))
