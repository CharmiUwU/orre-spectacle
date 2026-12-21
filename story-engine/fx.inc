/* The Colosseum script stores its actors on sequence owners. Resolve the
 * current party every time: switches and form changes replace those owners. */
extern u32 colo_retrace_count(void);
extern u32 wazaSequenceOwnerIsVisible(gptr);
extern void wazaSequenceOwnerSetVisibility(gptr,u32);
extern void GSmodelGetPosition(gptr,gptr);
extern void GSmodelSetPosition(gptr,gptr);
extern void GSmodelGetRotation(gptr,gptr);
extern void GSmodelSetRotation(gptr,gptr);
extern void wazaSequenceOwnerPlayMotion(gptr,u32,u32);
extern void wazaSequenceOwnerPlayIdle(gptr,int,int);
extern u32 fightOutPokemonGetVoiceSndId(gptr);
extern u32 soundStart(u32,u32,u32,u32);
extern void colo_gx_invalidate(gptr,u32);
static gptr story_owner(gptr out) { return out ? pokemonGetStatus(out,0,0xee,0) : 0; }
static gptr story_model(gptr seq) { return seq ? wazaSequenceOwnerGetModel(seq) : 0; }
static gptr story_grid(int i) {
    if (i<0 || i>=12) return 0;
    gptr side=fightFloorGetValidFightSidePtr(0,i/6);
    gptr trainer=side ? fightSideGetValidFightTrainerPtr(side,(i/3)%2) : 0;
    if (!trainer) return 0;
    if (i%3==0) return fightTrainerGetStatus(trainer,0,0x4c,0);
    return story_owner(fightTrainerGetValidFightOutPokemonPtr(trainer,i%3-1));
}
static void story_cry(gptr out) {
    if (out) soundStart((u16)fightOutPokemonGetVoiceSndId(out),0,255,0);
}
void Sequence_GetRotation(gptr seq,gptr v) { if(story_model(seq)) GSmodelGetRotation(story_model(seq),v); }
void Sequence_SetRotation(gptr seq,gptr v) { if(story_model(seq)) GSmodelSetRotation(story_model(seq),v); }
void Sequence_GetPosition(gptr seq,gptr v) { if(story_model(seq)) GSmodelGetPosition(story_model(seq),v); }
void Sequence_SetPosition(gptr seq,gptr v) { if(story_model(seq)) GSmodelSetPosition(story_model(seq),v); }
void Sequence_DoAnimation(gptr seq,int section) {
    if(!story_model(seq) || section<0 || section>16) return;
    gptr actions=rd32(seq+0x2c);
    if(!actions) return;
    if(!section) { wazaSequenceOwnerPlayIdle(seq,1,0);return; }
    gptr row=actions+0xd4*section;
    u32 count=rd32(row+4);
    for(u32 k=0;k<count && k<8;k++) {
        if(rd32(row+0x8c+8*k)) continue;
        wazaSequenceOwnerPlayMotion(seq,rd32(row+0x90+8*k),0);
        return;
    }
}
/* GX texture pages and model scratch stay outside the moving handle heap.
 * The same pool serves ordinary, Z, Max, and simultaneous return animations. */
enum { STORY_ARENA=96<<20, STORY_BLOCKS=32 };
static struct {gptr base,ptr[STORY_BLOCKS];u32 size[STORY_BLOCKS];} story_mem;
static u32 story_room(void) {
    u32 used=0;
    for(int i=0;i<STORY_BLOCKS;i++) used+=story_mem.size[i];
    return STORY_ARENA-used;
}
static gptr story_alloc(u32 bytes,u16 alignment) {
    if (!bytes || bytes>STORY_ARENA || alignment>32) return 0;
    if(!story_mem.base) story_mem.base=colo_low_alloc(STORY_ARENA);
    bytes=(bytes+31)&~31u;
    int slot=-1;
    gptr p=story_mem.base;
    for(;;) {
        gptr next=p;
        if(p+bytes>story_mem.base+STORY_ARENA) return 0;
        for(int i=0;i<STORY_BLOCKS;i++) {
            gptr q=story_mem.ptr[i];
            if(!q) { slot=i;continue; }
            if(q<p+bytes && q+story_mem.size[i]>p && next<q+story_mem.size[i]) next=q+story_mem.size[i];
        }
        if(next==p) break;
        p=next;
    }
    if(slot<0) return 0;
    story_mem.ptr[slot]=p;story_mem.size[slot]=bytes;
    colo_gx_invalidate(p,bytes);
    return p;
}
static void story_free(gptr block) {
    for(int i=0;block && i<STORY_BLOCKS;i++) if(story_mem.ptr[i]==block) {
        story_mem.ptr[i]=0; story_mem.size[i]=0;
        return;
    }
}
extern u32 _fightMenuAllFightOutPokemonOpenStatusMenuSub__FPvUsPv(gptr,u32,gptr);
void fightMenuAllFightOutPokemonOpenStatusMenu(u8 show) {
    if(!show) return;
    for(int i=0;i<4;i++) {
        gptr side=fightFloorGetValidFightSidePtr(0,i/2);
        gptr t=side ? fightSideGetValidFightTrainerPtr(side,i%2) : 0;
        for(int k=0;t && k<2;k++) {
            gptr out=fightTrainerGetValidFightOutPokemonPtr(t,k);
            if(out && alive(out)) _fightMenuAllFightOutPokemonOpenStatusMenuSub__FPvUsPv(out,i/2,0);
        }
    }
}
