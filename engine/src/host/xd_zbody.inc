/* The ZBP1 table holds one 30 Hz attack per matching battle skeleton.
 * Validate the live HSD parent list before binding each clip. A missing
 * file, a different form or a replacement model keeps XD's own motion.
 * Local poses use XD decimetres. The live model root owns actor scale,
 * facing, terrain and the SE's world travel. Override only at draw time. */
enum { ZBODY_JOINTS=256, ZBODY_ENTRIES=64 };
typedef struct { u32 id, joints, length, parent, pose, dex, flags, reserved; } ZBodyClip;
static struct {
    FILE *file;
    int tried;
    u32 count;
    ZBodyClip clips[ZBODY_ENTRIES];
} zbody_pack;
static struct {
    const ZBodyClip *clip;
    gptr root, joint[ZBODY_JOINTS];
    s32 parent[ZBODY_JOINTS];
    u32 passes;
    f32 *pose;
    u8 saved[ZBODY_JOINTS][48];
    u32 flags[ZBODY_JOINTS];
} zbody;
static int zbody_load(void)
{
    if (zbody_pack.tried) return !!zbody_pack.file;
    zbody_pack.tried=1;
    const char *name=getenv("COLO_Z_BODY");
    if (!name || !*name || !strcmp(name,"0")) return 0;
    FILE *f=fopen(name,"rb");
    u32 h[8];
    if (!f || fread(h,4,8,f)!=8 || memcmp(h,"ZBP1",4) || h[1]!=1 || !h[2] ||
        h[2]>ZBODY_ENTRIES || h[3]!=32 || !zfx_span(h[4],32,h[2],32) ||
        fseek(f,0,SEEK_END) || ftell(f)!=(long)h[4] || fseek(f,32,SEEK_SET)) goto bad;
    for (u32 i=0;i<h[2];i++) {
        ZBodyClip c;
        if (fread(&c,4,8,f)!=8) goto bad;
        if (c.id<658 || c.id>728 || !c.joints || c.joints>ZBODY_JOINTS ||
            !c.length || c.length>ZFX_TICKS/2 || c.flags>2 ||
            !zfx_span(h[4],c.parent,c.joints,4) || !zfx_span(h[4],c.pose,c.joints*c.length,48)) continue;
        zbody_pack.clips[zbody_pack.count++]=c;
    }
    if (!zbody_pack.count) goto bad;
    zbody_pack.file=f;
    if (zfx.log) colo_log("Z body: %u clips loaded\n",zbody_pack.count);
    return 1;
bad:
    if (f) fclose(f);
    colo_log("Z body: missing or invalid data, keeping XD pose\n");
    return 0;
}
static int zbody_joints(gptr node)
{
    int n=0;
    for (;node;node=rd32(node+8)) n+=1+zbody_joints(rd32(node+0x10));
    return n;
}
/* A clip's skeleton laid over the live one, child by child. Behind a bone's own children the converter hangs helpers: one
 * locator on the root, and the points on which the moves put their effects. They are leaves; they are
 * passed over and stay where XD has them. -> the number of the next joint, or -1: another skeleton. */
static int zbody_lay(gptr node, int parent, int index, const s32 *want, int count, int *more)
{
    for (;node;node=rd32(node+8)) {
        if (index<count && want[index]==parent) {
            const int at=index;
            zbody.joint[at]=node;
            zbody.parent[at]=parent;
            index=zbody_lay(rd32(node+0x10),at,at+1,want,count,more);
            if (index<0) return -1;
        } else if (rd32(node+0x10) || --*more<0) return -1;
    }
    return index<count && want[index]==parent ? -1 : index;
}
static void zbody_begin(void)
{
    if (zfx.id<658 || !zbody_load()) return;
    const gptr model=zfx.actor[0];
    zbody.root=rd32(model+((rd32(model)&0x80)?0x14:0xc));
    if (!zbody.root) return;
    const int n=zbody_joints(zbody.root);
    /* Converted battle models have helpers beside the clip's joints
     * (zbody_lay). Never relax the skeleton match for native XD rigs.
     * Intact and Busted Mimikyu share the same tree. */
    u32 species=g6m_national(zfx.out[0]);
    const G7Mon *mon=zfx.id==726 ? g7mon(zfx.out[0]) : NULL;
    int busted=mon && mon->busted;
    FILE *f=zbody_pack.file;
    for (u32 i=0;i<zbody_pack.count;i++) {
        const ZBodyClip *c=&zbody_pack.clips[i];
        if (c->id!=zfx.id || c->dex!=species || (c->flags==2)!=busted) continue;
        int more=c->flags==1 ? 0 : 24;
        if ((int)c->joints>n || n-(int)c->joints>more) continue;
        s32 parent[ZBODY_JOINTS];
        if (fseek(f,c->parent,SEEK_SET) || fread(parent,4,c->joints,f)!=c->joints ||
            zbody_lay(zbody.root,-1,0,parent,(int)c->joints,&more)!=(int)c->joints) continue;
        u32 size=c->length*c->joints*12;
        f32 *pose=malloc(4*size);
        if (!pose) return;
        int valid=!fseek(f,c->pose,SEEK_SET) && fread(pose,4,size,f)==size;
        for (u32 k=0;valid && k<size;k++) valid=isfinite(pose[k]) && fabsf(pose[k])<1.e4f;
        if (!valid) { free(pose); continue; }
        zbody.clip=c;
        zbody.pose=pose;
        if (zfx.log) colo_log("Z body: %u dex %u, %d joints, %u poses\n",c->id,c->dex,c->joints,c->length);
        return;
    }
    if (zfx.log) {
        colo_log("Z body: %u live hierarchy %d unmatched\n",zfx.id,n);
        if (getenv("COLO_Z_BODY_PROBE")) {
            for (int j=0;j<ZBODY_JOINTS && zbody.joint[j];j++) {   /* (as far as the last clip fitted) */
                gptr a=zbody.joint[j];
                colo_log("Z joint: %d %d %.3f %.3f %.3f\n",j,zbody.parent[j],
                         rdf32(a+0x38),rdf32(a+0x3c),rdf32(a+0x40));
            }
        }
    }
}
static int zglow_body(void *obj, void *view, u32 flags, u32 mode);     /* (xd_zglow.inc: the Z-Power on it) */
static void zglow_drawn(void *obj, void *view, u32 flags, u32 mode);
static void zglow_stop(void);
static int zbody_draw(void *obj, void *view, u32 flags, u32 mode)
{
    const ZBodyClip *c=zbody.clip;
    const u32 t=zfx.frame/2;
    if (!c || (gptr)(uintptr_t)obj!=zbody.root || !zfx.on || t>=c->length)
        return zdance_draw(obj,view,flags,mode) || zglow_body(obj,view,flags,mode);
    const f32 *a=zbody.pose+12*c->joints*t;
    /* (between two of its pictures it is half of both, but not over a cut: a Snorlax that had left the picture put a paw into its last one) */
    const int cut=zfx.frame+1<zfx.ncam && dxh_be16(zfx.cameras+32*(zfx.frame+1)+2)&1;
    const f32 *b=(zfx.frame&1) && !cut && t+1<c->length ? a+12*c->joints : a;
    f32 root[12];
    for (int j=0;j<12;j++) root[j]=rdf32(zbody.root+0x44+4*j);
    if (!zbody.passes && zfx.log) colo_log("Z body: %u root %.2f %.2f %.2f %.2f / %.2f %.2f %.2f %.2f / %.2f %.2f %.2f %.2f\n",
              c->id,root[0],root[1],root[2],root[3],root[4],root[5],root[6],root[7],root[8],root[9],root[10],root[11]);
    for (u32 i=0;i<c->joints;i++,a+=12,b+=12) {
        const gptr j=zbody.joint[i];
        zbody.flags[i]=rd32(j+0x14);
        memcpy(zbody.saved[i],G(j+0x44),48);
        wr32(j+0x14,zbody.flags[i]&~0x40u);
        for (int col=0;col<4;col++) {
            const f32 x=.5f*(a[col]+b[col]), y=.5f*(a[col+4]+b[col+4]), z=.5f*(a[col+8]+b[col+8]);
            for (int row=0;row<3;row++) {
                const f32 *m=root+row*4;
                wrf32(j+0x44+16*row+4*col,m[0]*x+m[1]*y+m[2]*z+(col==3 ? m[3] : 0.f));
            }
        }
    }
    __real_HSD_JObjDispAll(obj,view,flags,mode);
    zglow_drawn(obj,view,flags,mode);
    for (u32 i=0;i<c->joints;i++) {
        const gptr j=zbody.joint[i];
        memcpy(G(j+0x44),zbody.saved[i],48);
        wr32(j+0x14,zbody.flags[i]);
    }
    zbody.passes++;
    return 1;
}
static void zbody_stop(void)
{
    if (zdance_draw_pass==zbody_draw) zdance_draw_pass=NULL;
    if (zfx.log && zbody.clip) colo_log("Z body: %u finished, %u passes\n",zbody.clip->id,zbody.passes);
    free(zbody.pose);
    memset(&zbody,0,sizeof zbody);
    zglow_stop();
}
