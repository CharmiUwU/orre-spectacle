/* The hands of a converted trainer in the Z-Move dances and the Dynamax throw. Wes has one joint for four fingers, these models have three in each: the
 * fingers of the source games' own trainers, tick by tick, are in hands.bin above the trainer's folder (one file for all of them), and beside its battle file
 * fingers.bin says what is this model's own: how its fingers lie, how far they close, how they go round the throw's balls and where those lie in its hand
 * (made by builders/masters-models). COLO_MASTERS_HANDS=0, or a model without the file: all fingers share the turn of Wes's one joint and the ball stays where
 * his hand has it. Included by xd_masters.inc. */
enum { MH_THROW=51, MH_CLIPS=52, MH_TICKS=20000, MH_BALL=450, MH_LIST=40, MH_AWAY=16, MH_HELD=412, MH_HIGH=8, MH_ROUND=16, MH_TALL=16, MH_WIDE=32 };      /* (from MH_HELD on the great ball is in the air) */
typedef struct { s32 hand,flags; f32 axes[9],base[15][9],share[5],fixed[15][4],fist[15][4],grip[3][15][4],at[3][3],thin,flat,stiff; } MhSide;      /* thin, flat: half the thickness of a finger and of the palm. stiff: how far the hand bends in a sleeve closed around it (0: as it likes). flags: 1 one shape for good (`fixed`), but for the balls of the throw, 2 a mitten, 4 no fingers, only where a ball lies */
static struct {
    int file;                  /* the common file: 1 here, -1 not */
    s32 first[MH_CLIPS],ticks[MH_CLIPS]; s16 *turns; f32 ball[MH_BALL][4],fly[3];
    int on; MhSide side[2]; s32 away,put[MH_AWAY]; s16 of[MD_MAX];
    s32 carrier;               /* the joint the game draws a thrown ball on: the throw moves it, so it is not where the table has it */
    f32 now[2][15][9];         /* each finger joint's turn on the hand, in the model's space at rest */
    s32 head; f32 middle[3],out[MH_HIGH*MH_ROUND],dir[MH_HIGH*MH_ROUND][3];      /* how far the head with its hat and hair stands out from its middle, by direction */
    struct { s32 joint; f32 usual,left,middle[3],r[MH_TALL*MH_WIDE]; } skull;      /* the bare head, finer: hands and arms keep out of it */
    f32 near;                  /* the hands go to Wes's own places in the throw (1), or follow his arms at their own length (0): a child's do not reach them, a giant's would fold up */
    f32 own[3],shift[3],held[3]; int tick;      /* the throw's ball: where it lies in this model's hand, how far that is from where the file has it; the last while it was held */
} mh;

#define MH_UP 1.15f           /* the middle of Wes's head above its joint */
static int mh_use(void){static int on=-1;if(on<0){const char *e=getenv("COLO_MASTERS_HANDS");on=!(e && *e=='0');}return on;}
static int mh_load(const char *folder,int len)
{
    if(mh.file)return mh.file>0;
    char path[1200]; mh.file=-1; FILE *f=NULL;
    for(int up=0;up<2 && !f;up++)if(snprintf(path,sizeof path,up?"%.*s/hands.bin":"%.*s/../hands.bin",len,folder)<(int)sizeof path)f=fopen(path,"rb");
    if(!f){colo_log("[Converted trainer] no hands.bin above %.*s: the fingers move as one\n",len,folder);return 0;}
    char magic[4]; s32 h[3]; int ok=fread(magic,1,4,f)==4 && !memcmp(magic,"MDHN",4) && fread(h,4,3,f)==3 && h[0]==1 && h[1]==MH_CLIPS && h[2]>0 && h[2]<=MH_TICKS;
    for(int i=0;ok && i<MH_CLIPS;i++)ok=fread(&mh.first[i],4,1,f)==1 && fread(&mh.ticks[i],4,1,f)==1 && mh.first[i]>=0 && mh.ticks[i]>0 && mh.first[i]+mh.ticks[i]<=h[2];
    ok=ok && mh.ticks[MH_THROW]==MH_BALL;
    if(ok){mh.turns=malloc((size_t)h[2]*240);ok=mh.turns && fread(mh.turns,240,(size_t)h[2],f)==(size_t)h[2] && fread(mh.ball,16,MH_BALL,f)==MH_BALL && fread(mh.fly,4,3,f)==3 && fgetc(f)==EOF;}
    fclose(f); if(ok)mh.file=1;
    colo_log("[Converted trainer] %s %s\n",path,ok?"has the source trainers' fingers":"is damaged: the fingers move as one"); return ok;
}
/* the table of the trainer in this folder, of `n` joints */
static void mh_start(const char *folder,int len,int n)
{
    mh.on=0;mh.away=0;mh.tick=-1;mh.carrier=-1;memset(mh.shift,0,sizeof mh.shift);memset(mh.held,0,sizeof mh.held);
    char path[1200]; if(snprintf(path,sizeof path,"%.*s/fingers.bin",len,folder)>=(int)sizeof path)return;
    FILE *f=fopen(path,"rb"); if(!f)return;
    char magic[4]; s32 h[2],list=0; int ok=fread(magic,1,4,f)==4 && !memcmp(magic,"MDFG",4) && fread(h,4,2,f)==2 && h[0]==1 && h[1]==n && fread(mh.side,sizeof(MhSide),2,f)==2 && fread(&list,4,1,f)==1 && list>=0 && list<=MH_LIST;
    for(int i=0;i<MD_MAX;i++)mh.of[i]=-1;
    for(int i=0;ok && i<list;i++){s32 q[3];ok=fread(q,4,3,f)==3 && q[0]>=0 && q[0]<n && q[1]>=0 && q[1]<2 && q[2]>=0 && q[2]<15;if(ok)mh.of[q[0]]=(s16)(q[1]*15+q[2]);}
    ok=ok && fread(&mh.away,4,1,f)==1 && mh.away>=0 && mh.away<=MH_AWAY && fread(mh.put,4,(size_t)mh.away,f)==(size_t)mh.away && fread(&mh.carrier,4,1,f)==1 && mh.carrier<n && fread(&mh.head,4,1,f)==1 && mh.head<n && fread(mh.middle,4,3,f)==3 && fread(mh.out,4,MH_HIGH*MH_ROUND,f)==MH_HIGH*MH_ROUND && fread(&mh.skull,sizeof mh.skull,1,f)==1 && mh.skull.joint<n && fgetc(f)==EOF;
    for(int i=0;i<MH_HIGH*MH_ROUND;i++){const f32 a=(i/MH_ROUND+.5f)/MH_HIGH*3.14159265f,b=(i%MH_ROUND)*6.2831853f/MH_ROUND; mh.dir[i][0]=sinf(a)*sinf(b);mh.dir[i][1]=cosf(a);mh.dir[i][2]=sinf(a)*cosf(b);}
    for(int i=0;ok && i<2;i++)ok=mh.side[i].hand<n; for(int i=0;ok && i<mh.away;i++)ok=mh.put[i]>1 && mh.put[i]<n;
    fclose(f); if(!ok){mh.away=0;mh.carrier=-1;colo_log("[Converted trainer] %s is damaged\n",path);return;}
    if(!mh_use())return;      /* (what they hold is still put away) */
    f32 own=0,his=0; for(int l=1;l<=3;l+=2)for(int e=0;e<2;e++){
        const int a=md.limb[l+e][0],b=md.limb[l+e][1],p=b>=0?md.j[a].role:-1,q=b>=0?md.j[b].role:-1; if(p<0 || q<0)continue;
        f32 v[3]; for(int k=0;k<3;k++)v[k]=md.rest[q][9+k]-md.rest[p][9+k]; his+=sqrtf(md_dot(v,v)); own+=sqrtf(md_dot(md.j[b].offset,md.j[b].offset));
    }
    const f32 part=his>.1f?own/his:1; mh.near=part<1?(part-.7f)/.15f:(1.45f-part)/.2f; mh.near=mh.near<0?0:mh.near>1?1:mh.near;
    mh.on=mh_load(folder,len);
}

static void mh_mat(f32 *m,const f32 *q)
{
    const f32 x=q[0],y=q[1],z=q[2],w=q[3];
    const f32 r[9]={1-2*(y*y+z*z),2*(x*y+z*w),2*(x*z-y*w),2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w),2*(x*z+y*w),2*(y*z-x*w),1-2*(x*x+y*y)}; memcpy(m,r,36);
}
static void mh_mix(f32 *o,const f32 *a,const f32 *b,f32 t)
{
    const f32 s=a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3]<0?-t:t; f32 q[4],l=0; for(int k=0;k<4;k++){q[k]=a[k]*(1-t)+b[k]*s;l+=q[k]*q[k];}
    l=1/sqrtf(l>1e-12f?l:1); for(int k=0;k<4;k++)o[k]=q[k]*l;
}
/* how far a joint is closed, by the direction of its bone */
static f32 mh_bend(const f32 *q){return atan2f(-2*(q[0]*q[1]+q[2]*q[3]),1-2*(q[1]*q[1]+q[2]*q[2]));}
static f32 mh_ramp(int t,int a,int b){f32 r=(f32)(t-a)/(b-a);r=r<0?0:r>1?1:r;return r*r*(3-2*r);}

/* how far the fingers have opened for the growing ball: as its curve does */
static f32 mh_grown(f32 r){r=r<4.02f?0:(1/4.02f-1/r)/(1/4.02f-1/13.65f);return r>1?1:r;}

/* The turns of all finger joints at one tick of a dance (0 to 50, as the pack has them) or of the throw */
static void mh_pose(int clip,int tick)
{
    static const f32 one[4]={0,0,0,1};
    const int last=mh.ticks[clip]-1; const s16 *src=mh.turns+120*(size_t)(mh.first[clip]+(tick<0?0:tick>last?last:tick));
    const f32 r=clip==MH_THROW?mh.ball[tick<0?0:tick>=MH_BALL?MH_BALL-1:tick][0]:0;
    f32 swell=(r-4.02f)/(4.71f-4.02f); const f32 grown=tick<262?0:mh_grown(r); swell=swell<0?0:swell>1?1:swell;
    for(int s=0;s<2;s++){
        const MhSide *h=&mh.side[s]; f32 q[15][4],g[15][9],m[9]; if(h->hand<0 || h->flags&4)continue;
        if(h->flags&1)memcpy(q,h->fixed,sizeof q);
        else{
            for(int i=0;i<15;i++)for(int k=0;k<4;k++)q[i][k]=src[s*60+4*i+k]/32767.f;
            f32 shut[5]={0},apart=0; for(int k=0;k<4;k++)apart+=q[0][k]*h->fist[0][k]; apart=2*acosf(fabsf(apart)>1?1:fabsf(apart));
            for(int c=1;c<5;c++){      /* a finger so long or thick that its tip would go through the palm closes only to its own share of a fist; one that closes as a fist's takes the shape of this model's own */
                const f32 sum=mh_bend(q[3*c])+mh_bend(q[3*c+1])+mh_bend(q[3*c+2]); f32 part=(sum-2.0943951f)/2.2689280f; part=1-(1-h->share[c])*(part<0?0:part>1?1:part); if(part<1)for(int k=0;k<3;k++)mh_mix(q[3*c+k],one,q[3*c+k],part);
                f32 w=(sum-3.3161256f)/.8726646f; w=w<0?0:w>1?1:w; shut[c]=w*w*(3-2*w); if(shut[c]>0)for(int k=0;k<3;k++)mh_mix(q[3*c+k],q[3*c+k],h->fist[3*c+k],shut[c]);
            }
            f32 off=(apart-.6981317f)/.3490659f; off=off<0?0:off>1?1:off; shut[0]=(shut[1]<shut[2]?shut[1]:shut[2])*(1-off*off*(3-2*off)); if(shut[0]>0)for(int k=0;k<3;k++)mh_mix(q[k],q[k],h->fist[k],shut[0]);      /* (the thumb with the two it lies on, unless it is held off) */
        }
        if(clip==MH_THROW){      /* round its own ball, the small one and as it grows, until it is thrown; the left hand comes to the great one later */
            const f32 on=(s?1:mh_ramp(tick,322,338))*(1-mh_ramp(tick,MH_HELD-2,MH_HELD+10));
            for(int i=0;on>0 && i<15;i++){f32 a[4];if(s){mh_mix(a,h->grip[0][i],h->grip[1][i],tick<262?swell:0);mh_mix(a,a,h->grip[2][i],grown);}else memcpy(a,h->grip[2][i],16);mh_mix(q[i],q[i],a,on);}
        }
        if(h->flags&2)for(int k=0;k<3;k++){f32 a[4],b[4];mh_mix(a,q[3+k],q[6+k],.5f);mh_mix(b,q[9+k],q[12+k],.5f);mh_mix(a,a,b,.5f);for(int c=1;c<5;c++)memcpy(q[3*c+k],a,16);}
        for(int i=0;i<15;i++){
            mh_mat(m,q[i]); if(i%3)md_mul(g[i],g[i-1],m);else memcpy(g[i],m,36);
            f32 t[9],back[9]; md_mul(t,g[i],h->base[i]); if(s){t[1]=-t[1];t[3]=-t[3];t[5]=-t[5];t[7]=-t[7];}      /* (the right hand is the mirrored left one) */
            md_inv(back,h->axes); md_mul(t,t,back); md_mul(mh.now[s][i],h->axes,t);
        }
    }
}
/* How deep a place is in the bare head as the joints are now (below 0: outside); the way straight out, and how much that way counts (nothing in the very middle) */
static f32 mh_inside(const f32 *p,f32 *out,f32 *part)
{
    const f32 *m=md.rot[mh.skull.joint],pi=3.14159265f; f32 v[3],w[3];
    for(int k=0;k<3;k++)v[k]=p[k]-md.at[mh.skull.joint][k];
    for(int k=0;k<3;k++)w[k]=m[3*k]*v[0]+m[3*k+1]*v[1]+m[3*k+2]*v[2]-mh.skull.middle[k];
    f32 l=sqrtf(md_dot(w,w)); if(l<1e-6f)l=1e-6f; f32 c=w[1]/l; c=c>1?1:c<-1?-1:c;
    f32 g=acosf(c)/pi*MH_TALL-.5f; g=g<0?0:g>MH_TALL-1.001f?MH_TALL-1.001f:g; const f32 h=(atan2f(w[0],w[2])/(2*pi)+1)*MH_WIDE; const int i=(int)g,k=(int)h; const f32 a=g-i,b=h-k;
    f32 row[2]; for(int q=0;q<2;q++)row[q]=mh.skull.r[(i+q)*MH_WIDE+k%MH_WIDE]*(1-b)+mh.skull.r[(i+q)*MH_WIDE+(k+1)%MH_WIDE]*b;
    for(int q=0;q<3;q++)w[q]/=l; md_vec(out,m,w); *part=l<mh.skull.usual?l/mh.skull.usual:1; return row[0]*(1-a)+row[1]*a-l;
}
/* how far a ball has to go in a direction to be clear of the head */
static f32 mh_beside(const f32 *c,f32 r,const f32 *way)
{
    f32 mid[3],need=0; md_vec(mid,md.rot[mh.head],mh.middle); for(int k=0;k<3;k++)mid[k]+=md.at[mh.head][k];
    for(int i=0;i<MH_HIGH*MH_ROUND;i++){
        f32 v[3]; md_vec(v,md.rot[mh.head],mh.dir[i]); for(int k=0;k<3;k++)v[k]=c[k]-mid[k]-v[k]*mh.out[i];
        const f32 a=md_dot(v,way),b=a*a-md_dot(v,v)+r*r; if(b>0){const f32 go=sqrtf(b)-a; if(go>need)need=go;}
    }
    return need;
}
/* where a ball of the throw at a tick lies from a hand's joint, at rest */
static void mh_place(f32 *o,const MhSide *h,int tick)
{
    const f32 r=mh.ball[tick][0]; f32 u=tick<262?(r-4.02f)/(4.71f-4.02f):(r-4.02f)/(13.65f-4.02f); u=u<0?0:u>1?1:u; const f32 *a=h->at[0],*b=h->at[tick<262?1:2]; f32 back=0;
    if((h->flags&1) && tick>=262){u=mh_grown(r);back=.108f*(r-4.02f-(13.65f-4.02f)*u)*(h==mh.side?1:-1);}      /* (before a closed sleeve the small ball lies on other parts of the fingers than the great one: the place where it touches them goes along with them) */
    for(int k=0;k<3;k++)o[k]=a[k]+(b[k]-a[k])*u-h->axes[3+k]*back;
}
