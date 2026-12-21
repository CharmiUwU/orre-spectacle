extern u32 colo_retrace_count(void);
/* Native Colosseum actors used by the shared Ultra Sun timeline. */
extern void GSmodelGetPosition(gptr,gptr);
extern void GSmodelSetPosition(gptr,gptr);
extern void GSmodelGetRotation(gptr,gptr);
extern void GSmodelSetRotation(gptr,gptr);
extern u32 wazaSequenceOwnerIsVisible(gptr);
extern f32 story_span(void*,u32);
static gptr story_owner(gptr out) { return out ? pokemonGetStatus(out,0,0xEE,0) : 0; }
static gptr dxh_model_of_seq(gptr seq) { return seq ? wazaSequenceOwnerGetModel(seq) : 0; }
static void Sequence_GetRotation(gptr seq,gptr p) { GSmodelGetRotation(dxh_model_of_seq(seq),p); }
static void Sequence_SetRotation(gptr seq,gptr p) { GSmodelSetRotation(dxh_model_of_seq(seq),p); }
static void Sequence_GetPosition(gptr seq,gptr p) { GSmodelGetPosition(dxh_model_of_seq(seq),p); }
static void Sequence_SetPosition(gptr seq,gptr p) { GSmodelSetPosition(dxh_model_of_seq(seq),p); }
static int dmh_off(const char* key) { const char* e=getenv(key); return e && !strcmp(e,"0"); }
enum { STORY_CLIP_BYTES = 18*1024*1024 };
static gptr story_clip(u32 bytes) {
    static gptr buffer;
    if (bytes>STORY_CLIP_BYTES) return 0;
    if (!buffer) buffer=colo_low_alloc(STORY_CLIP_BYTES);
    return buffer;
}
static struct { gptr user,tgt; u32 nat,flags,ukind,hit,frames; } mv;
static int mvfx_log(void) { return !!getenv("COLO_MOVES_FX_LOG"); }
static int mvfx_section(int section) { static const int motion[4]={2,1,1,8}; return motion[section]; }
