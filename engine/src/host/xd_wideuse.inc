/* Sword's ba50 attack clips for the six move scripts that explicitly name
 * them. Use only the already loaded G-Max actor with the matching hierarchy.
 * Parent order and every local transform are checked against the owner's PKX
 * before baking. Like the XD throw, poses are transient at HSD draw time. */
enum { XDW_ENTRIES=6, XDW_JOINTS=192, XDW_TICKS=360 };
typedef struct {
    char key[24];
    u32 dex,first,end,count;
    s32 parent[XDW_JOINTS];
    long offset;
} XdWideMove;
static struct {
    int ready;
    FILE *file;
    XdWideMove moves[XDW_ENTRIES];
    f32 *pose;
    const XdWideMove *clip;
    gptr model,root,nodes[XDW_JOINTS];
    u32 start;
    f32 scale;
    int warned;
} xdw;

#include "xd_prop.inc"
static int xdwide_open(void)
{
    if(xdw.ready)return xdw.ready>0;
    xdw.ready=-1;
    const char *path=getenv("XD_MAX_WIDEUSE");
    if(!path || !path[0] || !strcmp(path,"0"))return 0;
    FILE *f=fopen(path,"rb");
    u32 header[4];
    if(!f || fread(header,4,4,f)!=4 || memcmp(header,"WIDE",4) || header[1]!=1u || header[2]!=XDW_ENTRIES)goto bad;
    for(int n=0;n<XDW_ENTRIES;n++){
        XdWideMove *m=&xdw.moves[n];
        if(fread(m,1,40,f)!=40 || strncmp(m->key,"gmax-",5) || m->key[23] ||
           m->count<2 || m->count>XDW_JOINTS || m->first>=m->end || m->end>XDW_TICKS ||
           fread(m->parent,4,m->count,f)!=m->count || m->parent[0]!=-1)goto bad;
        for(u32 j=1;j<m->count;j++)if(m->parent[j]<0 || m->parent[j]>=(int)j)goto bad;
        m->offset=ftell(f);
        if(m->offset<0 || fseek(f,48L*m->count*(m->end-m->first),SEEK_CUR))goto bad;
    }
    long end=ftell(f);
    if(end<0 || fseek(f,0,SEEK_END) || ftell(f)!=end)goto bad;
    xdw.pose=malloc(48u*XDW_JOINTS*XDW_TICKS);
    if(!xdw.pose)goto bad;
    xdw.file=f;
    xdw.ready=1;
    return 1;
bad:
    if(f)fclose(f);
    colo_log("[Wide Use] invalid XD_MAX_WIDEUSE, keeping default battle motion\n");
    return 0;
}

static int xdwide_joints(const XdWideMove *m,gptr joint,int parent,int n)
{
    while(joint){
        if(n<0 || n>=(int)m->count || m->parent[n]!=parent)return -1;
        xdw.nodes[n]=joint;
        n=xdwide_joints(m,rd32(joint+0x10),n,n+1);
        if(n<0)return -1;
        joint=rd32(joint+8);
    }
    return n;
}

static int xdwide_apply(int r,const XdWideMove *m,gptr model,gptr root,int frame,
                        void *jobj,void *view,u32 flags,u32 mode)
{
    DxhRun *x=&dxr[r];
    if(xdw.clip!=m || xdw.root!=root || xdw.model!=model || xdw.start!=x->t0){
        xdw.clip=NULL;
        const int joints=xdwide_joints(m,root,-1,0);
        if(joints!=(int)m->count){
            if(!xdw.warned++)colo_log("[Wide Use] %s unexpected rig %08x, preserving ordinary motion\n",m->key,root);
            return 0;
        }
        const size_t count=12u*m->count*(m->end-m->first);
        if(fseek(xdw.file,m->offset,SEEK_SET) || fread(xdw.pose,4,count,xdw.file)!=count)return 0;
        for(size_t j=0;j<count;j++)if(!isfinite(xdw.pose[j]) || fabsf(xdw.pose[j])>1000.f)return 0;
        xdw.root=root;
        xdw.model=model;
        xdw.start=x->t0;
        xdw.scale=x->h_full/28.135f;
        xdw.clip=m;
        if(m->dex==815 && dmh.on)dmh_w(r,7,1);
        colo_log("[Wide Use] %s, %u Sword joints, ticks %u..%u, first draw %d, H %.3f\n",
                 m->key,m->count,m->first,m->end-1,frame,x->h_full);
    }
    const f32 *pose=xdw.pose+12u*m->count*((u32)frame-m->first);
    f32 base[3][4];
    if(m->dex==815){
        /* The model's static decorative fireball is hidden by the three
         * ba50 skin tracks. The separate projectile owns its flight. */
        const f32 s=xdw.scale,dx=x->ez[0]*s,dz=x->ez[2]*s;
        base[0][0]=dz; base[0][1]=0; base[0][2]=dx;
        base[1][0]=0;  base[1][1]=s; base[1][2]=0;
        base[2][0]=-dx;base[2][1]=0; base[2][2]=dz;
        for(int k=0;k<3;k++)base[k][3]=dxh_rf(r,DX_W_FEET+k);
    }else{
        for(int k=0;k<3;k++)for(int c=0;c<4;c++)base[k][c]=rdf32(root+0x44+16*k+4*c);
    }
    u8 saved[XDW_JOINTS][48];
    u32 state[XDW_JOINTS];
    for(u32 i=0;i<m->count;i++){
        const gptr j=xdw.nodes[i];
        const f32 *q=pose+12*i;
        state[i]=rd32(j+0x14);
        memcpy(saved[i],G(j+0x44),48);
        wr32(j+0x14,state[i]&~0x40u);
        for(int k=0;k<3;k++)for(int c=0;c<4;c++){
            const f32 *a=base[k];
            wrf32(j+0x44+16*k+4*c,a[0]*q[c]+a[1]*q[4+c]+a[2]*q[8+c]+(c==3?a[3]:0.f));
        }
    }
    xdprop_update(r,m,frame);
    __real_HSD_JObjDispAll(jobj,view,flags,mode);
    for(u32 i=0;i<m->count;i++){
        gptr j=xdw.nodes[i];
        memcpy(G(j+0x44),saved[i],48);
        wr32(j+0x14,state[i]);
    }
    return 1;
}

static int xdwide_draw(void *jobj,void *view,u32 flags,u32 mode)
{
    for(int r=0;r<DX_RUNS;r++){
        DxhRun *x=&dxr[r];
        if(!x->on || x->mode!=3 || !x->m || !x->m->gmax || x->m->out!=x->out)continue;
        const int frame=(int)(g8d_now()-x->t0);
        if(frame<0 || frame>=XDW_TICKS || !xdwide_open())continue;
        const gptr key=dxh_rw(r,DX_W_PLACE);
        if(!key)continue;
        for(int k=0;k<XDW_ENTRIES;k++){
            const XdWideMove *m=&xdw.moves[k];
            if((u32)frame<m->first || (u32)frame>=m->end || strncmp((char*)G(key),m->key,24))continue;
            const gptr model=g8d_model_of(x->out);
            if(!model)continue;
            const gptr root=rd32(model+((rd32(model)&0x80)?0x14:0xc));
            if(!root || root!=(gptr)(uintptr_t)jobj)continue;
            return xdwide_apply(r,m,model,root,frame,jobj,view,flags,mode);
        }
    }
    return 0;
}
