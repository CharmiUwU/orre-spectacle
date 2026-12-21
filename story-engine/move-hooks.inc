/* Colosseum’s wsCmd09 supplies native move numbers. The move table indexes
 * later moves by national number plus XD's 20 reserved move slots. */
extern void __real_fightWazaDoEffectFunc(u32,gptr,gptr,u32);
extern u8 __real_wazaSequenceSysIsAllEnd(s32);
void __wrap_fightWazaDoEffectFunc(u32 move,gptr a,gptr b,u32 hit) {
    mv.mine=0;
    u32 n=g6_national(move&65535);
    if((move&65535)>=358 && n<10000 && a && !gd.user) {
        const u32 phase=rd8(0x80379F58u+0x16002);
        if(colo_moves_fx_start(colo_moves_fx_key(n+20,phase,hit),a,b,hit)) return;
    }
    __real_fightWazaDoEffectFunc(move,a,b,hit);
}
u8 __wrap_wazaSequenceSysIsAllEnd(s32 index) {
    int waiting=colo_moves_fx_wait(index==7 ? 0xff : index>=4 ? 4 : 0);
    return waiting<0 ? __real_wazaSequenceSysIsAllEnd(index) : !waiting;
}
