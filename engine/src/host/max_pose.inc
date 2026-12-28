/* Use XD's own actor motions at Sword's wind-up and first contact. These cues only
 * change the model animation. The fight sequence still resolves all damage. */
typedef struct { const char *key; int launch, contact[4], giant[4]; } XdMaxPose;
static const XdMaxPose max_pose_table[] = {
#include "max_pose_times.inc"
};
static struct {
    const XdMaxPose* cue;
    u32 category;
    s32 previous;
    f32 actor_height, target_height;
    f32 center[3];
    f32 low;            /* the lowest joint that carries a part of it, then (the floor, if that was under it) */
    gptr root, nodes[512];
    int n,ready,logged;
    f32 moved[3];       /* how far its last drawing was moved back (host/max_points.inc finds its joints by it) */
} max_pose[DX_RUNS];

static void max_pose_start(int r, const char *key)
{
    memset(max_pose+r, 0, sizeof max_pose[r]);
    if (dmh_off("COLO_MAX_POSES") || !gd.user || !gd.move || gd.kind != 1 || !g8d_cut_enabled()) return;
    for (u32 i = 0; i < sizeof max_pose_table / sizeof *max_pose_table; ++i) {
        if (strcmp(key,max_pose_table[i].key)) continue;
        max_pose[r].cue = max_pose_table+i;
        max_pose[r].category = colo_move_category(gd.move,gd.type) & 255;
        max_pose[r].previous = -1;
        break;
    }
}

static void max_pose_anew(int r) { max_pose[r].ready=0; }     /* (it has been turned: its middle is taken again) */
static void max_pose_trigger(gptr out, u32 section, const char *key, int frame)
{
    gptr seq = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (!dxh_model_of_seq(seq)) return;
    gptr motions = rd32(seq + 0x9C);
    if (!motions) return;
    if (!rd32(motions + 0xD0 * section + 4)) {
        if (section > 2 || !rd32(motions + 0xD0 * (3 - section) + 4)) return;
        section = 3 - section;
    }
    Sequence_DoAnimation(seq, section);
    G8D_LOG("Max pose: %s section %u at frame %d\n",key,section,frame);
}

static int mvfx_varied(gptr secs, int which, u32 nat);      /* (host/moves_fx.inc: of two attacks, the one that looks at the target) */
static int max_pose_attack(gptr user, int physical)
{
    const gptr seq = user ? fightOutPokemon_GetSequencePtr(user) : 0, motions = dxh_model_of_seq(seq) ? rd32(seq + 0x9C) : 0;
    return !motions || dmh_off("COLO_MOVES_FX_PICKS") ? physical ? 2 : 1 : mvfx_varied(motions, physical ? 0 : 1, 0);
}

static void max_pose_update(int r, gptr user, gptr target, int frame)
{
    const XdMaxPose* cue = max_pose[r].cue;
    if (!cue) return;
    int prev = max_pose[r].previous;
    if (frame <= prev) return;
    const int *hit = target && g8d_active(target) ? cue->giant : cue->contact;
    if (prev < cue->launch && frame >= cue->launch)
        max_pose_trigger(user, max_pose_attack(user, max_pose[r].category == PHYSICAL), cue->key,frame);
    /* Buffets in Flutterby, Quake-like follow-throughs, and the second
     * impact of One Blow can be widely spaced. Coalesce a skipped interval
     * to a single reaction on this retrace, independent of damage rolls. */
    if (target && target != user) for (int n = 0; n < 4 && hit[n]; ++n) {
        if (prev < hit[n] && frame >= hit[n]) {
            max_pose_trigger(target,8,cue->key,frame);
            break;
        }
    }
    max_pose[r].previous = frame;
}

/* XD's melee animations may carry a fighter all the way across the field.
 * That root displacement scales with the giant, missing the shot entirely
 * on some models. Constrain just this draw's translation from the actor's
 * original centroid and retain the local rotations, stretch and footwork.
 * Avoid forcing idle transforms, rebinding a skeleton, or changing targets. */
enum { MAX_POSE_JOINTS=512 };
static int max_pose_tree(gptr ptr,gptr *nodes,int n,int depth)
{
    if (depth>80) return -1;
    while (ptr) {
        if (n<0 || n>=MAX_POSE_JOINTS) return -1;
        nodes[n++]=ptr;
        if (rd32(ptr+0x10)) n=max_pose_tree(rd32(ptr+0x10),nodes,n,depth+1);
        if (n<0) return -1;
        ptr=rd32(ptr+8);
    }
    return n;
}
extern void __real_HSD_JObjDispAll(void* jobj,void* view,u32 flags,u32 mode);
/* How far a body is off the ground: its lowest joint that carries a part of it, over where that was as the move began, and no more than its middle has risen.
 * The middle by itself rises and sinks too with a body that rears up or crouches on its feet, and the drawing went the other way: a giant sank into the floor
 * (Centiskorch by 11 % of its height, which cut it open for four pictures of G-Max Centiferno; Machamp 16, Orbeetle 24, a Camerupt that strikes 68) or hung over it
 * (Meowth 14). COLO_MAX_POSE_FLOOR=0: as it was. */
static f32 max_pose_aloft(int r,gptr model,f32 middle)
{
    f32 low;
    if(dmh_off("COLO_MAX_POSE_FLOOR"))return middle;
    if(!isfinite(max_pose[r].low) || !colo_model_lowest(model,&low))return 0.f;
    return fmaxf(0.f,fminf(middle,low-max_pose[r].low));
}
static int max_pose_center(void* jobj,void* view,u32 flags,u32 mode)
{
    for(int r=0;r<DX_RUNS;++r) {
        DxhRun *x=dxr+r;
        if(!x->on || x->mode!=3 || !max_pose[r].cue || !x->m || x->m->out!=x->out)continue;
        gptr model=g8d_model_of(x->out);
        if(!model)continue;
        gptr root=rd32(model+((rd32(model)&0x80u)?0x14:0xc));
        if (!root || root!=(gptr)(uintptr_t)jobj || max_pose[r].actor_height<1.f)continue;
        if(!max_pose[r].n || max_pose[r].root!=root){
            max_pose[r].n=max_pose_tree(root,max_pose[r].nodes,0,0);
            max_pose[r].root=root;
            max_pose[r].ready=0;
        }
        int n=max_pose[r].n;
        if(n<4)continue;
        f32 c[3]={0,0,0},off[3];
        for(int i=0;i<n;i++)for(int k=0;k<3;k++)c[k]+=rdf32(max_pose[r].nodes[i]+0x50+16*k);
        for(int k=0;k<3;k++)c[k]/=(float)n;
        if(!isfinite(c[0]+c[1]+c[2]))continue;
        if(!max_pose[r].ready){
            memcpy(max_pose[r].center,c,sizeof c);
            max_pose[r].low=colo_model_lowest(model,&max_pose[r].low) ? fmaxf(max_pose[r].low,rdf32(model+0x1c)) : NAN;
            max_pose[r].ready=1;
            return 0;
        }
        f32 length=0;
        for(int k=0;k<3;k++){
            off[k]=c[k]-max_pose[r].center[k];
            if(k==1)off[k]=max_pose_aloft(r,model,off[k]);
            length+=off[k]*off[k];
        }
        const f32 limit=max_pose[r].actor_height*.105f;
        memset(max_pose[r].moved,0,sizeof max_pose[r].moved);
        if(length<limit*limit || !isfinite(length))return 0;
        length=sqrtf(length);
        f32 over=length-limit;
        f32 factor=over*over/((over+.045f*max_pose[r].actor_height)*length);
        if(!max_pose[r].logged && factor>.08f){
            G8D_LOG("Max anchor: %s drift %.2f at tick %d, preserving %.2f\n",
                    max_pose[r].cue->key,(double)length,max_pose[r].previous,(double)(length*(1.f-factor)));
            max_pose[r].logged=1;
        }
        for(int k=0;k<3;k++)max_pose[r].moved[k]=factor*off[k];
        u32 xyz[MAX_POSE_JOINTS][3];
        for(int i=0;i<n;i++)for(int k=0;k<3;k++){
            gptr p=max_pose[r].nodes[i]+0x50+16*k;
            xyz[i][k]=rd32(p);wrf32(p,rdf32(p)-factor*off[k]);
        }
        __real_HSD_JObjDispAll(jobj,view,flags,mode);
        for(int i=0;i<n;i++)for(int k=0;k<3;k++)
            wr32(max_pose[r].nodes[i]+0x50+16*k,xyz[i][k]);
        return 1;
    }
    return 0;
}
