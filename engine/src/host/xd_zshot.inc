/* The shots of a row as Ultra Sun plays it (zfx.tall; included by xd_zfx.inc before zfx_camera, which plays them).
 *
 * Eye, aim, lens and roll are the script's there and stay so; what follows the two as XD has them is only this:
 *   A script says eye and aim from a point of a body (commands 0x22 and 0x29). The pack has them for one of zfx.tall cm,
 *   and beside them how far they go with every cm more (floats 10 to 15 of the tick's pose): zshot_rise.
 *   The picture cuts one much larger where it does not cut the one the shot is made for, or he takes the place of what
 *   it shows beside him: the eye goes back along its line until neither is so, edge by edge and by his own vertices
 *   (host/xd/battleshot.inc): zshot_back.
 *   One of a few centimetres is a speck: where a shot shows him alone, the eye comes up to him: zshot_near.
 *   An ordinary move is played where the two stand, and there a body has a quarter to a half of the script's size: zshot_one. */
extern f32 colo_model_back(gptr model, const f32* feet, const f32* eye, const f32* r, const f32* u, const f32* d, const f32* t, f32 limbs);
extern int colo_model_edges(gptr model, const f32* feet, const f32* eye, const f32* r, const f32* u, const f32* d, f32 limbs, f32* edge);
extern gptr GScameraGetActiveCamera(void);
extern void GScameraGetPerspective(gptr camera, gptr fov, gptr aspect, gptr near, gptr far);
static struct {
    u32 start, frame, cut;
    f32 aspect;       /* how wide the battle's picture is to its height: 1.18 on entering a floor, then what its last camera had (1.28) */
    f32 back, near;   /* how much further and how much nearer the eye is than the script's (logarithms) */
    f32 most[2];      /* (log: at the most in this shot) */
    int who;          /* (whom it came up to) */
    f32 tall[2];      /* (cm: how tall the two are taken to be in it) */
    f32 hold, way[3], rest[3];   /* zshot_one: how much it is his picture, how far it has gone with him, and with the one before him */
    f32 limb[4];                 /* (and how far his limbs reach out of trunk and head there, eased) */
    int one;
    f32 by[2], ask[2];           /* (what that was, and how far back either asked for the eye, while he was last there: zshot_gone) */
    f32 turn[2];      /* zshot_both: how far the view of both is turned to the right and up (half pictures) */
} zshot;

/* How much one is no longer there to be shown, though his script has not hidden him (0: he is, 1: he is not): taken down through
 * the floor, or shrunk to nothing. The place where he stood is his place then: a picture of him stays there as it was, for what
 * took him away goes on there. (Dark Void swallows its target, makes it a fiftieth of its size and draws it two and a half
 * metres further down: the picture went after it, and showed a plate of the floor for a second.) Not so in a Z-Move: its script
 * films the two under the ground or far away on purpose, on a field of its own. */
static f32 zshot_gone(int i)
{
    const f32 full=fmaxf(.1f,zfx.full[i]);
    return !zfx.ordinary ? 0 : fmaxf(0,fminf(1,fmaxf((zfx.home[2*i][1]-zfx.p[2*i][1])/full/.2f-.25f,(.6f-zfx.heights[i]/full)/.3f)));
}
/* his middle at that place: over the floor, and as high as he really is */
static void zfx_place(int i, f32* c)
{
    const f32 small=fmaxf(0,1-zfx.heights[i]/fmaxf(.1f,zfx.full[i]));
    memcpy(c,zfx.p[2*i+1],sizeof zfx.p[0]);
    if (zfx.ordinary) c[1]+=small*(zfx.home[2*i+1][1]-zfx.home[2*i][1])+fmaxf(0,zfx.home[2*i][1]-zfx.p[2*i][1]);
}

/* the tick whose heights hold at tick f: some rows have none for their last ticks, in the middle of a shot that rests, and Revelation Dance has
 * none for its first two (its picture sank a tick after it had begun, and took a quarter of a second to come back) */
static int zshot_rests(u32 k) { return !(dxh_be16(zfx.cameras+32*k+2)&1) && !memcmp(zfx.cameras+32*k+4,zfx.cameras+32*k-28,28); }     /* (as a tick before) */
static u32 zshot_heights(u32 f)
{
    if ((zfx.field && !zfx.ordinary) || f>=zfx.ncam) return f;
    for (u32 k=f;;k--) {
        for (int j=0;j<6;j++) if (fabsf(dxh_bef(zfx.poses+64*k+40+4*j))>1e-4f) return k;
        if (!k || !zshot_rests(k)) break;
    }
    for (u32 k=f+1;k<zfx.ncam && k<zfx.frames && zshot_rests(k);k++)
        for (int j=0;j<6;j++) if (fabsf(dxh_bef(zfx.poses+64*k+40+4*j))>1e-4f) return k;
    return f;
}
/* how far eye and aim move at tick f with the height of the two, from the ground as they stand at home; mine: only with this
 * one's; less: only as far as they are smaller than the script has them */
static void zshot_rise(f32* by, int mine, int less, u32 f)
{
    const f32 *a=zfx.forward, u=zfx.unit;
    f32 w[3]={0,0,0};
    if (zfx.poses) f=zshot_heights(f);
    if (zfx.poses) for (int i=0;i<2;i++) {
        const f32 more=2*(zfx.home[2*i+1][1]-zfx.home[2*i][1])/u-zfx.tall[i], taller=less?fminf(0,more):more;
        if (mine<0 || mine==i) for (int k=0;k<3;k++) w[k]+=taller*dxh_bef(zfx.poses+64*f+40+12*i+4*k);
    }
    by[0]=(w[0]*a[2]+w[2]*a[0])*u; by[1]=w[1]*u; by[2]=(w[2]*a[2]-w[0]*a[0])*u;
    if (!isfinite(by[0]+by[1]+by[2])) by[0]=by[1]=by[2]=0;
}
/* the picture: to its right, up, and from what it shows to the eye (unit); the tangents of its half angles */
typedef struct { f32 r[3], u[3], d[3], wide, high; } ZShotLens;
static f32 zshot_lens(const f32* eye, const f32* at, f32 fov, ZShotLens* v)
{
    f32 *d=v->d, dist=0;
    for (int k=0;k<3;k++) { d[k]=eye[k]-at[k]; dist+=d[k]*d[k]; }
    dist=sqrtf(dist);
    const f32 flat=sqrtf(d[0]*d[0]+d[2]*d[2]);
    if (dist<.05f || flat<.01f*dist) return 0;
    for (int k=0;k<3;k++) d[k]/=dist;
    const f32 s=dist/flat, r[3]={d[2]*s,0,-d[0]*s}, u[3]={-d[1]*d[0]*s,flat/dist,-d[1]*d[2]*s};
    const f32 lean=-.0174532925f*zfx.roll, c=cosf(lean), q=sinf(lean);   /* (its own up leans to its right) */
    for (int k=0;k<3;k++) { v->r[k]=c*r[k]-q*u[k]; v->u[k]=c*u[k]+q*r[k]; }
    v->high=tanf(.008726646f*fov); v->wide=zshot.aspect*v->high;
    return dist;
}
static void zshot_at(const ZShotLens* v, const f32* eye, const f32* p, f32* q)   /* (x and y in half pictures, and how deep) */
{
    q[0]=q[1]=q[2]=0;
    for (int k=0;k<3;k++) { const f32 o=p[k]-eye[k]; q[0]+=o*v->r[k]; q[1]+=o*v->u[k]; q[2]-=o*v->d[k]; }
    const f32 z=fmaxf(q[2],10*zfx.unit);
    q[0]/=v->wide*z; q[1]/=v->high*z;
}
/* The one the shot is made for, as high as the row says and as wide as he is high, where this one stands: his right, left,
 * upper and lower edge (how far that way from the picture's middle, in half pictures) and his middle. share: how much the
 * shot shows him: 1 with a third of him in it, or him on a third of it, 0 outside. */
typedef struct { f32 edge[4], middle[3], share; } ZShotBody;
static ZShotBody zshot_made[2];   /* the two so in the script's own shot, before anything is moved in it */
static void zshot_body(int i, const f32* eye, const ZShotLens* v, ZShotBody* b)
{
    memset(b,0,sizeof *b);
    if (!zfx.shown[i] || (i && zfx.seq[1]==zfx.seq[0])) return;
    const u8* s=zfx.poses ? zfx.poses+64*zfx.frame+20*i : NULL;
    const f32 *p=zfx.p[2*i], *m=zfx.p[2*i+1], tall=zshot.tall[i]*zfx.unit*(s?fabsf(dxh_bef(s+4)):1), half=.5f*zshot.tall[i]*zfx.unit*(s?fabsf(dxh_bef(s)):1);
    f32 up[3]={0,1,0}, x[3], y[3], o[3], q[3], n=0;
    for (int k=0;k<3;k++) n+=(m[k]-p[k])*(m[k]-p[k]);
    if (n>1e-6f) for (int k=0;k<3;k++) up[k]=(m[k]-p[k])/sqrtf(n);
    /* (across him, and out of him to the eye) */
    for (int k=0;k<3;k++) x[k]=up[(k+1)%3]*v->d[(k+2)%3]-up[(k+2)%3]*v->d[(k+1)%3];
    n=sqrtf(x[0]*x[0]+x[1]*x[1]+x[2]*x[2]);
    for (int k=0;k<3;k++) x[k]=n>.05f?x[k]/n:v->r[k];
    for (int k=0;k<3;k++) y[k]=x[(k+1)%3]*up[(k+2)%3]-x[(k+2)%3]*up[(k+1)%3];
    for (int k=0;k<3;k++) o[k]=p[k]+.5f*tall*up[k];
    zshot_at(v,eye,o,b->middle);
    if (b->middle[2]<20*zfx.unit) return;
    for (int e=0;e<4;e++) b->edge[e]=-1e9f;
    for (int j=0;j<16;j++) {
        const f32 a=.78539816f*(j&7), c=half*cosf(a), w=.6f*half*sinf(a), h=j&8?tall:0;
        for (int k=0;k<3;k++) o[k]=p[k]+h*up[k]+c*x[k]+w*y[k];
        zshot_at(v,eye,o,q);
        for (int e=0;e<4;e++) b->edge[e]=fmaxf(b->edge[e],e&1?-q[e/2]:q[e/2]);
    }
    const f32 *e=b->edge, seen=fmaxf(0,fminf(1,e[0])+fminf(1,e[1]))*fmaxf(0,fminf(1,e[2])+fminf(1,e[3]));
    b->share=fminf(1,fmaxf(.25f*seen,seen/fmaxf(1e-4f,(e[0]+e[1])*(e[2]+e[3])))/.35f);
}
static f32 zshot_ease(f32 now, f32 goal, f32 out, f32 in)
{
    const u32 steps=zfx.frame-zshot.frame;
    return zfx.frame<=zshot.cut+2 ? goal : goal+(now-goal)*powf(goal>now?out:in,(f32)steps);
}
static void zshot_begin(const f32* eye, const f32* at, f32 fov, int cut)
{
    ZShotLens v;
    if (zshot.start!=zfx.start) { memset(&zshot,0,sizeof zshot); zshot.start=zfx.start; cut=1; }
    const gptr camera=GScameraGetActiveCamera(), s=zfx.stage+0xe0;
    if (camera) { GScameraGetPerspective(camera,s,s+4,s+8,s+12); zshot.aspect=rdf32(s+4); }
    if (!(zshot.aspect>1 && zshot.aspect<1.5f)) zshot.aspect=1.18f;
    /* (one smaller than the script's, where the two stand as they are: what its shot has whole of him stays whole) */
    for (int i=0;i<2;i++) zshot.tall[i]=zfx.field ? zfx.tall[i] : fminf(zfx.tall[i],zfx.full[i]/zfx.unit);
    memset(zshot_made,0,sizeof zshot_made);
    if (cut) zshot.ask[0]=zshot.ask[1]=0;
    if (zshot_lens(eye,at,fov,&v)>0) for (int i=0;i<2;i++) zshot_body(i,eye,&v,&zshot_made[i]);
    if (!cut) return;
    if (zfx.log && zshot.most[0]-zshot.most[1]>.02f)
        colo_log("ZFX: %u shot %u-%u: the eye up to %.2f times as far as the script's, down to %.2f\n",zfx.id,zshot.cut,zfx.frame-1,(double)expf(zshot.most[0]),(double)expf(zshot.most[1]));
    zshot.most[0]=zshot.most[1]=0;
    zshot.cut=zfx.frame;   /* (and two ticks after: a pose changed at the cut stands in the joints then) */
}
/* how many times the script's distance the eye must be from what it looks at, for the larger ones in the picture */
static f32 zshot_need(const f32* eye, const f32* at, f32 fov)
{
    ZShotLens v;
    const ZShotBody *b=zshot_made;
    f32 back=0;
    const f32 dist=zshot_lens(eye,at,fov,&v);
    if (dist<=0) return 1;
    for (int i=0;i<2;i++) {
        const ZShotBody *o=&b[!i];
        f32 t[4], w[4];
        if (zfx.shown[i] && zshot_gone(i)>0) { back=fmaxf(back,zshot.ask[i]*dist); continue; }
        zshot.ask[i]=0;
        /* (a signature move is made for its user) */
        if (b[i].share<=0 || (!i && !zfx.ordinary && zfx.id>=658)) continue;
        for (int e=0;e<4;e++) {
            /* (cut no more than that one is; and of the room that the script leaves beside him he takes two thirds) */
            t[e]=b[i].edge[e]+.65f*fmaxf(0,1-b[i].edge[e]);
            /* (the near one does not stand before the middle of the far one, where the one of the script does not) */
            const f32 far=e&1?-o->middle[0]:o->middle[0];
            if (e<2 && o->share>0 && o->middle[2]>b[i].middle[2] && far>b[i].edge[e]) t[e]+=o->share*(fmaxf(.15f,fminf(t[e],far))-t[e]);
            /* (a wing or a tail reaches further, but not out of the picture, where that one stands whole in it) */
            w[e]=b[i].edge[e]>1 ? 99 : fmaxf(t[e],.97f)*(e<2?v.wide:v.high);
            t[e]*=e<2?v.wide:v.high;
        }
        const f32 own=b[i].share*fminf(2*dist,fmaxf(colo_model_back(zfx.actor[i],zfx.p[2*i],eye,v.r,v.u,v.d,t,.5f),
                                                    colo_model_back(zfx.actor[i],zfx.p[2*i],eye,v.r,v.u,v.d,w,1)));
        back=fmaxf(back,own);
        zshot.ask[i]=own/dist;
    }
    return 1+back/dist;
}
static f32 zshot_back(const f32* eye, const f32* at, f32 fov)
{
    zshot.back=zshot_ease(zshot.back,logf(zshot_need(eye,at,fov)),.74f,.96f);
    zshot.most[0]=fmaxf(zshot.most[0],zshot.back);
    return expf(zshot.back);
}
/* The eye comes up to one far smaller than the shot is made for, who keeps his place in the picture: a third of that one's
 * size is enough, and not nearer than .4 of the way, for the effect round him has the script's size. Only where he is
 * alone in it, and it is made for him, not for the field round him. */
static void zshot_near(f32* eye, f32* at, f32 fov)
{
    ZShotLens v;
    const ZShotBody *b=zshot_made;
    f32 goal=1;
    if (zshot_lens(eye,at,fov,&v)<=0) return;
    for (int i=0;i<2;i++) {
        f32 q[3];
        const f32 size=fmaxf(zfx.full[i],1.25f*zfx.wide[i])/(zfx.tall[i]*zfx.unit), fills=fminf(1,fmaxf(0,5*(.5f*(b[i].edge[2]+b[i].edge[3])-.3f)));
        zshot_at(&v,eye,zfx.p[2*i+1],q);
        const f32 middle=fminf(1,fmaxf(0,(.9f-fmaxf(fabsf(q[0]),fabsf(q[1])))/.3f));
        const f32 to=1-(1-fmaxf(.4f,fminf(1,size/.33f)))*b[i].share*(1-b[!i].share)*fills*middle;
        if (to<goal) { goal=to; zshot.who=i; }
    }
    zshot.near=zshot_ease(zshot.near,logf(goal),.9f,.9f);
    zshot.most[1]=fminf(zshot.most[1],zshot.near);
    if (zshot.near>-.002f || !zfx.shown[zshot.who]) return;
    const f32 s=expf(zshot.near), *c=zfx.p[2*zshot.who+1];
    for (int k=0;k<3;k++) { eye[k]=c[k]+s*(eye[k]-c[k]); at[k]=c[k]+s*(at[k]-c[k]); }
}
/* a Z-Move's: the script's shot on its own field (zfx_field) */
static void zshot_field(f32* eye, f32* at, f32 fov, int cut)
{
    f32 by[3];
    zshot_begin(eye,at,fov,cut);
    zshot_rise(by,-1,0,zfx.frame);
    for (int k=0;k<3;k++) { eye[k]+=by[k]; at[k]+=by[k]; }
    zshot_near(eye,at,fov);
    const f32 back=zshot_back(eye,at,fov);
    for (int k=0;k<3;k++) eye[k]=at[k]+back*(eye[k]-at[k]);
    zshot.frame=zfx.frame;
}

/* ---- an ordinary move's shot of one ----
 * The two stand as far apart as XD has them, and what is said in the script's centimetres, the shot too, takes its measure from
 * that: a body is a quarter to a half as large in it as the script's. So the eye comes up to the one it shows (zfx_camera),
 * as far as no model of the effect, a padlock or a ball in the air, is cut by it that the script's own shot holds whole
 * (zshot_room). It comes up to HIM, wherever he leaps, not to the point it looks at: he keeps his place in the picture. And
 * where that place is at the edge, for the script's body was larger or his leap is as high as the lane is long, the picture goes
 * along with him, no further than it must (zshot_one). */
static void zshot_key(gptr inst, u32 kind, s32 f, f32* v)   /* (as mfx_key: a model's key of a kind at a tick) */
{
    const gptr key=zfx.block+rd32(inst+24);
    for (u32 i=0;i<rd16(inst+28);i++) {
        const gptr k=key+24*i;
        const s32 a=rd16(k), b=rd16(k+2);
        if (rd8(k+4)!=kind || a>f) continue;
        const f32 t=f>=b || b<=a ? 1 : (f32)(f-a)/(b-a);
        for (int j=0;j<3;j++) v[j]+=(rdf32(k+8+4*j)-v[j])*t;
    }
}
/* some hundred points of a model at a tick, as the player places it (mfx_place5): to the right of an eye, up from it, before it */
enum { ZSHOT_POINTS=1024 };
static int zshot_model(gptr inst, s32 f, const f32* eye, const ZShotLens* v, f32 (*q)[3])
{
    const gptr file=zfx.block;
    const u32 node=rd8(inst+8), kind=rd8(inst+10);
    if (f<(s32)rd16(inst+2) || f>(s32)rd16(inst+4) || (node!=7 && node!=8) || (kind>1 && kind!=4) || rd16(inst)>=rd32(file+8)) return 0;
    const gptr part=file+rd32(file+rd32(file+12)+4*rd16(inst));
    const s32 frames=rd16(part+32);
    const u32 bones=rd16(part+34), nb=rd16(part+38);
    const f32 *a=zfx.forward, *at=zfx.home[node==8?2:0], u=zfx.unit;
    s32 g=0;
    if (rd16(inst+6)!=0xFFFF) {
        f32 own[3]={-1,-1,-1};
        g=f-(s32)rd16(inst+6);
        zshot_key(inst,7,f,own);
        if (own[0]>=0) g=(s32)(own[0]+.5f);
        if (g<0) g=0;
        if (rd8(inst+11) && frames>1) g%=frames-1;
        if (g>=frames) g=frames>0?frames-1:0;
    }
    f32 sc[3]={1,1,1}, rot[3]={0,0,0}, off[3], c[3], s[3], base[3][3], m[3][4];
    for (int k=0;k<3;k++) off[k]=rdf32(inst+12+4*k);
    zshot_key(inst,1,f,sc); zshot_key(inst,2,f,rot); zshot_key(inst,4,f,off);
    for (int i=0;i<2;i++) {
        f32 w[3]={0,0,0};
        zshot_key(inst,5+i,f,w);
        for (int k=0;k<3;k++) off[k]+=w[k]*(2*(zfx.home[2*i+1][1]-zfx.home[2*i][1])/u-zfx.tall[i]);
    }
    if (fabsf(sc[0])+fabsf(sc[1])+fabsf(sc[2])<.05f) return 0;
    const f32 place[3]={ at[0]+(off[0]*a[2]+off[2]*a[0])*u, at[1]+off[1]*u, at[2]+(off[2]*a[2]-off[0]*a[0])*u };
    for (int k=0;k<3;k++) {
        c[k]=cosf(.0174532925f*rot[k]); s[k]=sinf(.0174532925f*rot[k]);
        const f32 x[3]={a[2],0,-a[0]}, z[3]={a[0],0,a[2]};
        base[k][0]=rd8(inst+9)?v->r[k]:x[k]; base[k][1]=rd8(inst+9)?v->u[k]:k==1; base[k][2]=rd8(inst+9)?v->d[k]:z[k];
    }
    const f32 turn[3][3]={{c[1]*c[2],s[0]*s[1]*c[2]-c[0]*s[2],c[0]*s[1]*c[2]+s[0]*s[2]},{c[1]*s[2],s[0]*s[1]*s[2]+c[0]*c[2],c[0]*s[1]*s[2]-s[0]*c[2]},{-s[1],s[0]*c[1],c[0]*c[1]}};
    for (int k=0;k<3;k++) {
        m[k][3]=place[k]-eye[k];
        for (int j=0;j<3;j++) m[k][j]=10*u*sc[j]*(base[k][0]*turn[0][j]+base[k][1]*turn[1][j]+base[k][2]*turn[2][j]);
    }
    int n=0;
    for (u32 b=0;b<nb;b++) {
        const gptr batch=part+rd32(part+56)+16*b, vert=part+rd32(batch+8), skin=rd32(batch+12);
        const u32 count=rd32(batch+4), step=1+count/32;
        for (u32 i=0;i<count && n<ZSHOT_POINTS;i+=step) {
            u32 bone=rd16(batch+2)&0x3FFF;
            if (skin) {   /* (a mesh in its rest pose: with the bone that carries most of it) */
                const gptr w=part+skin+16*i;
                int most=0;
                for (int k=1;k<4;k++) if (rd8(w+12+k)>rd8(w+12+most)) most=k;
                bone=rd8(w+8+most);
            }
            if (bone>=bones) break;
            const gptr t=part+rd32(part+48)+48*(g*bones+bone);
            f32 p[3], o[3];
            for (int k=0;k<3;k++) p[k]=rdf32(vert+40*i+4*k);
            for (int k=0;k<3;k++) o[k]=rdf32(t+16*k)*p[0]+rdf32(t+16*k+4)*p[1]+rdf32(t+16*k+8)*p[2]+rdf32(t+16*k+12);
            q[n][0]=q[n][1]=q[n][2]=0;
            for (int k=0;k<3;k++) {
                const f32 x=m[k][0]*o[0]+m[k][1]*o[1]+m[k][2]*o[2]+m[k][3];
                q[n][0]+=x*v->r[k]; q[n][1]+=x*v->u[k]; q[n][2]-=x*v->d[k];
            }
            n++;
        }
    }
    return n;
}
/* How near, of the way, the eye may come to one (about his middle c, as the picture has it): z, or as much less near as a
 * model needs. Now and at the ticks to come: a ball is up faster than the eye goes back. */
static f32 zshot_room(const f32* eye0, const f32* at0, f32 fov0, f32 lift, int who, f32 z)
{
    static f32 q[ZSHOT_POINTS][3];
    const gptr tl=zfx.block+rd32(zfx.block+rd32(zfx.block+28)+12);
    const f32* a=zfx.forward;
    for (u32 on=0;on<=12 && z<1;on+=4) {
        const u32 f=zfx.frame+on;
        f32 eye[3], at[3], fov=fov0, c[3]={0,0,0};
        ZShotLens v;
        if (on) {
            f32 by[3];
            int cut=f>=zfx.ncam;
            for (u32 k=f-3;k<=f && !cut;k++) cut=dxh_be16(zfx.cameras+32*k+2)&1;
            if (cut) break;
            zfx_world(eye,zfx.cameras+32*f+4); zfx_world(at,zfx.cameras+32*f+16); fov=dxh_bef(zfx.cameras+32*f+28);
            zshot_rise(by,-1,0,f);
            for (int k=0;k<3;k++) { eye[k]+=by[k]; at[k]+=by[k]; }
            eye[1]+=lift; at[1]+=lift;
        } else for (int k=0;k<3;k++) { eye[k]=eye0[k]; at[k]=at0[k]; }
        if (!(fov>=5 && fov<=105) || zshot_lens(eye,at,fov,&v)<=0) continue;
        {
            f32 o[3], w[3]={0,0,0};
            if (zfx.path && f<zfx.frames) for (int k=0;k<3;k++) w[k]=dxh_bef(zfx.path+32*f+16*who+4*k);
            o[0]=(w[0]*a[2]+w[2]*a[0])*zfx.unit; o[1]=w[1]*zfx.unit; o[2]=(w[2]*a[2]-w[0]*a[0])*zfx.unit;
            for (int k=0;k<3;k++) { const f32 x=zfx.home[2*who+1][k]+o[k]-eye[k]; c[0]+=x*v.r[k]; c[1]+=x*v.u[k]; c[2]-=x*v.d[k]; }
        }
        for (u32 i=0;i<rd16(tl) && z<1;i++) {
            const int n=zshot_model(zfx.block+rd32(tl+4)+32*i,(s32)f,eye,&v,q);
            f32 out=0;
            for (int j=0;j<n && out<=1;j++) out=q[j][2]<2*zfx.unit ? 9 : fmaxf(out,fmaxf(fabsf(q[j][0])/v.wide,fabsf(q[j][1])/v.high)/q[j][2]);
            if (!n || out>1) continue;   /* (the script cuts it itself) */
            for (out=fmaxf(out,.97f);z<1;z+=.04f) {
                int j=0;
                for (;j<n;j++) {
                    const f32 x=q[j][0]-(1-z)*c[0], y=q[j][1]-(1-z)*c[1], deep=q[j][2]-(1-z)*c[2];
                    if (deep<2*zfx.unit || fmaxf(fabsf(x)/v.wide,fabsf(y)/v.high)>out*deep) break;
                }
                if (j==n) break;
            }
        }
    }
    return fminf(1,z);
}
/* a place in the picture, to its edge at 1: as it is up to .6, from there on ever nearer to .93 */
static f32 zshot_inside(f32 v, f32 half)
{
    const f32 a=fmaxf(.6f,fminf(half,.92f));
    return v<=a ? v : a+(.93f-a)*(1-expf((a-v)/(.93f-a)));
}
/* The view of both (usview_near) is made for the two as they stand. Who rises in it, or spreads his wings, stays in it as far
 * as there is room at the other side, if the script's shot does not cut him there itself: the view turns after him. */
static void zshot_both(f32* view, int cut)
{
    ZShotLens v;
    f32 q[4], out[4]={-1,-1,-1,-1}, free[4]={1,1,1,1}, len=0;
    if (zshot_lens(view,view+3,view[6],&v)<=0) return;
    for (int i=0;i<2;i++) {
        if (!zfx.shown[i] || zshot_gone(i)>0 || !colo_model_edges(zfx.actor[i],zfx.p[2*i],view,v.r,v.u,v.d,1,q)) continue;
        for (int e=0;e<4;e++) {
            const f32 over=q[e]/(e<2?v.wide:v.high)-.97f;
            free[e]=fminf(free[e],fmaxf(0,-over));
            out[e]=fmaxf(out[e],over*zshot_made[i].share*fmaxf(0,fminf(1,(1.15f-zshot_made[i].edge[e])/.15f)));
        }
    }
    for (int k=0;k<3;k++) len+=(view[3+k]-view[k])*(view[3+k]-view[k]);
    len=sqrtf(len);
    for (int k=0;k<2;k++) {
        const f32 to=fminf(fmaxf(0,out[2*k]),free[2*k+1])-fminf(fmaxf(0,out[2*k+1]),free[2*k]);
        zshot.turn[k]+=(to-zshot.turn[k])*(cut?1:.25f);
    }
    for (int k=0;k<3;k++) view[3+k]+=len*(zshot.turn[0]*v.wide*v.r[k]+zshot.turn[1]*v.high*v.u[k]);
}
/* how fast the script's own eye goes at tick f, in cm a tick, over the eight ticks before and after it */
static f32 zshot_flies(u32 f)
{
    u32 a, b;
    f32 way=0;
    if (f>=zfx.ncam) return 0;
    for (a=f;a && f-a<8 && !(dxh_be16(zfx.cameras+32*a+2)&1);a--);
    for (b=f;b+1<zfx.ncam && b-f<8 && !(dxh_be16(zfx.cameras+32*b+34)&1);b++);
    for (int k=4;k<16;k+=4) { const f32 o=dxh_bef(zfx.cameras+32*b+k)-dxh_bef(zfx.cameras+32*a+k); way+=o*o; }
    return b>a ? sqrtf(way)/(b-a) : 0;
}
/* The eye comes no nearer to him than where he fills the picture: a script that flies past him flies past him here too. As far
 * as the way (dist) may go down to; *near: his picture no longer, where the script's own eye is as near as that and flies. */
static f32 zshot_least(const f32* at, const f32* d, f32 dist, f32 fov, int who, f32* near)
{
    const f32 fit=.5f*fmaxf(zfx.full[who],zfx.wide[who]/zshot.aspect)/tanf(.008726646f*fov);
    f32 from=0, c[3];
    zfx_place(who,c);
    for (int k=0;k<3;k++) { const f32 o=at[k]+dist*d[k]-c[k]; from+=o*o; }
    from=sqrtf(from);
    const f32 slow=(.14f-zshot_flies(zfx.frame)*zfx.unit/fmaxf(from,.1f))/.07f;
    from/=fmaxf(fit,.1f);
    *near*=fmaxf(0,fminf(1,fmaxf(slow,5*(from-1))));
    return 1/fmaxf(from,1);
}
/* how much the script's own shot has this one whole in it: he stays whole, also where it looks past him and he is a tower */
static f32 zshot_whole(int i)
{
    const f32 *e=zshot_made[i].edge;
    return zshot_made[i].share*fmaxf(0,fminf(1,(1.15f-fmaxf(fmaxf(e[0],e[1]),fmaxf(e[2],e[3])))/.15f));
}
/* (free: how much of the eye's way back for a large one holds) */
static void zshot_one(f32* at, const f32* d, f32 dist, f32 fov, f32 zoom, int who, f32 near, f32 free, int cut)
{
    f32 way[3]={0,0,0};
    zshot.hold=fminf(near,zshot.hold+(near-zshot.hold)*(cut?1:.25f));
    if (who>=0) {
        const f32 gone=zshot_gone(who);
        f32 look[3], c[3], far=expf(zshot.back);
        zfx_place(who,c);
        if (cut || who!=zshot.one) zshot.by[0]=zshot.by[1]=0;
        for (int k=0;k<3;k++) { way[k]=(1-zoom)*(c[k]-at[k]); look[k]=at[k]+way[k]; }
        /* He is measured from where the eye will stand: right before a tower its head is up in the sky. At a cut that is not
         * known yet, and the two settle each other. */
        int turns=cut?4:0;
        if (zshot.hold>.004f) do {
            f32 eye[3], e[4], all[4], deep=0, by[2];
            ZShotLens v;
            if (turns) {
                for (int k=0;k<3;k++) { e[k]=at[k]+way[k]; eye[k]=e[k]+dist*d[k]; }
                far=zshot_need(eye,e,fov);
            }
            for (int k=0;k<3;k++) eye[k]=look[k]+(1+free*(far-1))*dist*d[k];
            if (zshot_lens(eye,look,fov,&v)<=0 || !colo_model_edges(zfx.actor[who],zfx.p[2*who],eye,v.r,v.u,v.d,0,e)) break;
            colo_model_edges(zfx.actor[who],zfx.p[2*who],eye,v.r,v.u,v.d,1,all);
            for (int k=0;k<3;k++) deep+=(eye[k]-c[k])*d[k];
            for (int k=0;k<2;k++) {
                /* (his trunk and head at once, tail and wings slowly, so that the picture does not swing with them: half of their
                 * reach, or all of it where there is room) */
                const f32 to=k?v.high:v.wide;
                for (int j=2*k;j<2*k+2;j++) {
                    const f32 more=(all[j]-e[j])/to;
                    zshot.limb[j]=cut || who!=zshot.one ? more : more+(zshot.limb[j]-more)*powf(.92f,(f32)(zfx.frame-zshot.frame));
                }
                const f32 room=fmaxf(0,fminf(1,10-5*((e[2*k]+e[2*k+1])/to+zshot.limb[2*k]+zshot.limb[2*k+1])));
                for (int j=2*k;j<2*k+2;j++) e[j]+=(.5f+.5f*room)*to*zshot.limb[j];
                const f32 half=.5f*(e[2*k]+e[2*k+1])/to, mid=.5f*(e[2*k]-e[2*k+1])/to;
                by[k]=half>.92f ? mid : copysignf(fminf(fabsf(mid),fabsf(mid)+half-zshot_inside(fabsf(mid)+half,half)),mid);
                by[k]*=zshot.hold*(2-zshot.hold)*to*fmaxf(deep,10*zfx.unit);
                if (gone>0) by[k]+=gone*(zshot.by[k]-by[k]); else zshot.by[k]=by[k];
            }
            for (int k=0;k<3;k++) way[k]=look[k]-at[k]+by[0]*v.r[k]+by[1]*v.u[k];
        } while (--turns>0);
    }
    const f32 slow=powf(.8f,(f32)(zfx.frame-zshot.frame));
    for (int k=0;k<3;k++) {
        if (cut) zshot.rest[k]=0;
        else if (who!=zshot.one) zshot.rest[k]=zshot.way[k]-way[k];
        else zshot.rest[k]*=slow;
        zshot.way[k]=way[k]+zshot.rest[k];
        at[k]+=zshot.way[k];
    }
    zshot.one=who;
}
