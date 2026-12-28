/* The fill colours of the Ultra Sun moves (host/xd_zfx.inc plays them). The 3DS lays one flat colour over one Pokemon by a
 * share of up to .77: the user of Fire Lash, the target of Fleur Cannon's kin. The player of these sequences draws such a fill as
 * a sheet before the stage, over everything in front of it, so both Pokemon turned into cut-outs. The events are
 * taken out of the cast's own copy of its block at its first draw, and light the body they are for (host/xd_move_tone.inc). */
static struct { gptr block; u32 last, cast; int n; struct { u16 start,end; u8 who; f32 to[4]; } e[16]; } mvusum;
/* Spotlight: the glove over the user, its trail and its flash. The row has them round a point of his head (.9 of his height up, .1 ahead),
 * and the stage moves that point to the head of ours (MFX_KEY_USER), but their size is the script's: a finger a metre high, for a user of
 * 150 cm. Over one half as tall the glove was as large as he. It goes by his height now, all of it round that point, and a little higher,
 * for our lens looks down on him from behind. (what stands at the target, 400 cm down the lane, keeps its place) */
static void mvusum_glove(const gptr p,const gptr t,const gptr ev)
{
    const f32 s=mvpose_clamp(zfx.full[0]/(zfx.tall[0]*zfx.unit),.2f,2.f), at[3]={0.f,.9f*zfx.tall[0],.1f*zfx.tall[0]}, up=.15f*zfx.tall[0];
    u32 his=0;
    for(u32 i=0;i<rd16(t);i++){
        const gptr a=p+rd32(t+4)+32*i;
        if(rd8(a+8)!=7 || rdf32(a+20)>=300.f)continue;
        for(int k=0;k<3;k++)wrf32(a+12+4*k,at[k]+s*(rdf32(a+12+4*k)-at[k]+(k==1 ? up : 0.f)));
        for(u32 j=0;j<rd16(a+28);j++){
            const gptr k=p+rd32(a+24)+24*j;
            if(rd8(k+4)==1)for(int l=0;l<3;l++)wrf32(k+8+4*l,s*rdf32(k+8+4*l));      /* (its size) */
        }
    }
    for(u32 j=0;j<rd16(t+2);j++){
        const gptr e=ev+48*j;
        const u32 kind=rd8(e+4), set=rd8(e+5), bit=set<32?1u<<set:0;
        if(kind==13)his=rdf32(e+20)<300.f ? his|bit : his&~bit;
        if(!(his&bit))continue;
        if(kind==13)for(int k=0;k<3;k++)wrf32(e+12+4*k,at[k]+s*(rdf32(e+12+4*k)-at[k]+(k==1 ? up : 0.f)));      /* (place) */
        if(kind==14)for(int k=0;k<3;k++)wrf32(e+12+4*k,s*rdf32(e+12+4*k));      /* (size) */
    }
    if(mvfx_log())colo_log("moves size: move-671: the glove for a user %.1f high, not %.1f: %.2f\n",(double)zfx.full[0],(double)(zfx.tall[0]*zfx.unit),(double)s);
}
/* The ways of the two bodies over the field. Ultra Sun has a body tremble or hop by a whole swing up and down (its command 1a): 13 cm over the floor
 * and as much under it, of a body of 150 cm. The field's centimetres are up to four times as long as a body's own here, and Spotlight's target sank
 * into the floor up to its belly. Of a way that dips no more than 30 cm under the floor the part over it is kept (two hops), and one that never
 * leaves those 30 cm goes by the body's own measure. Who really goes down (Dark Void, Hyperspace Hole) goes as before. */
static void mvusum_ways(void)
{
    if(!zfx.path || !zfx.ordinary)return;
    for(int w=0;w<2;w++){
        f32 lo=0.f,hi=0.f;
        for(u32 f=0;f<zfx.frames;f++){const f32 y=dxh_bef(zfx.path+32*f+16*w+4);lo=fminf(lo,y);hi=fmaxf(hi,y);}
        if(!(lo<-.5f) || lo<-30.f)continue;
        const f32 k=hi<30.f && zfx.tall[w]>0 && zfx.unit>0 ? mvpose_clamp(zfx.full[w]/(zfx.tall[w]*zfx.unit),.1f,2.f) : 1.f;
        for(u32 f=0;f<zfx.frames;f++){
            u8 *p=zfx.path+32*f+16*w+4;
            const f32 y=k*fmaxf(0.f,dxh_bef(p));
            u32 v;
            memcpy(&v,&y,4);p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v;
        }
        if(mvfx_log())colo_log("moves place: move-%u: actor %d goes %.0f to %.0f cm over its floor: from 0 on, times %.2f\n",zfx.id-20000,w,(double)lo,(double)hi,(double)k);
    }
}
static void mvusum_take(void)
{
    const gptr p=zfx.block, t=p+rd32(p+rd32(p+28)+12), ev=p+rd32(t+8);
    mvusum.block=p;mvusum.n=0;
    if(zfx.id==20671 && zfx.tall[0]>0 && zfx.unit>0 && mvusum.cast!=zfx.start)mvusum_glove(p,t,ev);
    if(mvusum.cast!=zfx.start)mvusum_ways();
    mvusum.cast=zfx.start;
    for(u32 j=0;j<rd16(t+2);j++){
        const gptr e=ev+48*j;
        if(rd8(e+4)!=3 && rd8(e+4)!=0xF3)continue;
        wr8(e+4,0xF3);
        if(mvusum.n>=16 || rd8(e+5)>1)continue;
        mvusum.e[mvusum.n].start=(u16)rd16(e);mvusum.e[mvusum.n].end=(u16)rd16(e+2);mvusum.e[mvusum.n].who=rd8(e+5);
        for(int k=0;k<4;k++)mvusum.e[mvusum.n].to[k]=rdf32(e+12+4*k);
        mvusum.n++;
    }
    if(mvusum.n && mvfx_log())colo_log("moves tone: move-%u has %d fills of its own\n",zfx.id,mvusum.n);
}
static int mvtone_usum(void *jobj,void *view,u32 flags,u32 mode)
{
    if(!zfx.on || !zfx.ordinary || zfx.dance || !zfx.block || dmh_off("COLO_MOVES_FX_TONE"))return 0;
    if(mvusum.block!=zfx.block || zfx.frame<mvusum.last)mvusum_take();
    mvusum.last=zfx.frame;
    if(!mvusum.n)return 0;
    for(int w=0;w<2;w++){
        const gptr model=zfx.actor[w];
        if(!model || (w && model==zfx.actor[0]) || rd32(model+((rd32(model)&0x80u)?0x14:0xc))!=(gptr)(uintptr_t)jobj)continue;
        f32 v[4]={0,0,0,0};
        for(int i=0;i<mvusum.n;i++){
            if(mvusum.e[i].who!=w || mvusum.e[i].start>zfx.frame)continue;
            const f32 *to=mvusum.e[i].to;
            const int a=mvusum.e[i].start,b=mvusum.e[i].end;
            const f32 u=b>a?mvpose_clamp(((f32)zfx.frame-a)/(f32)(b-a),0.f,1.f):1.f;
            if(to[3]>.004f)for(int k=0;k<3;k++)v[k]=v[3]>.004f?v[k]+(to[k]-v[k])*u:to[k];
            v[3]+=(to[3]-v[3])*u;
        }
        if(v[3]<.004f)return 0;
        MvTone t;mvtone_plain(&t);
        mvtone_fill(&t,v,v[3]);
        mvtone_ready(w,w?mv.tgt:mv.user,model);
        const int tone=mvtone_begin(w,model,&t,!MVTONE_SHADOW(mode));
        __real_HSD_JObjDispAll(jobj,view,flags,mode);
        if(tone)mvtone_end();
        return 1;
    }
    return 0;
}
