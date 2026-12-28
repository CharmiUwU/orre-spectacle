/* Placement fixes for the validated per-cast MGFX copy. The source packs,
 * battle rules, timeline clock, and hit/reaction cues stay unchanged. */
static f32 usview_ease(f32 t)
{
    t=fmaxf(0,fminf(t,1));
    return t*t*(3.f-2.f*t);
}

/* Toxic Thread, USUM resource 5492. The rigid display list grouped whole
 * triangles by the first corner's dominant joint. The original model has
 * 17 rings with uniform weights at each height, over bones 3, 4 and 5.
 * Keep bind coordinates for this draw only. No per-frame allocation. */
static struct {
    gptr part;
    f32 xyz[2304][3];
} usview_thread;

static void usview_bind_thread(gptr part)
{
    if (rd16(part+32)!=121 || rd16(part+34)!=8 || rd16(part+38)!=3) return;
    const gptr batches=part+rd32(part+56);
    const u32 lengths[3]={648,1152,504};
    u32 n=0;
    for (u32 i=0;i<3;i++) {
        const gptr batch=batches+16*i;
        if (rd32(batch+4)!=lengths[i] || rd16(batch+2)!=3+i) return;
        gptr v=part+rd32(batch+8);
        for (u32 j=0;j<lengths[i];j++,v+=40,n++) {
            for (int k=0;k<3;k++) usview_thread.xyz[n][k]=rdf32(v+4*k);
            const f32 y=usview_thread.xyz[n][1];
            if (!isfinite(y) || y < -5.01f || y > 5.01f) return;
        }
    }
    /* Draw the blended coordinates under a neutral root instead of
     * transforming them a second time by the old rigid joint. */
    for (u32 i=0;i<3;i++) wr16(batches+16*i+2,0);
    usview_thread.part=part;
}

static void usview_skin_thread(u32 frame)
{
    static const u8 weights[17][3]={
        {198,50,7},{185,61,9},{167,77,11},{144,97,14},{119,119,17},
        {94,140,21},{73,156,26},{56,166,33},{43,170,42},{34,166,55},
        {27,156,72},{22,140,93},{18,119,118},{15,97,143},{12,77,166},
        {10,61,184},{8,50,197}
    };
    const gptr part=usview_thread.part;
    if (!part || frame<88 || frame>=260) return;
    const gptr m=part+rd32(part+48)+48*8*(frame<208?frame-88:120);
    f32 rows[17][12];
    for (int i=0;i<12;i++) {
        const f32 a=rdf32(m+144+i*4), b=rdf32(m+192+i*4), c=rdf32(m+240+i*4);
        for (int j=0;j<17;j++)
            rows[j][i]=(a*weights[j][0]+b*weights[j][1]+c*weights[j][2])*(1.f/255);
        wrf32(m+i*4,i%5==0?1.f:0.f);
    }
    u32 n=0;
    for (u32 i=0;i<3;i++) {
        const gptr batch=part+rd32(part+56)+16*i;
        gptr v=part+rd32(batch+8);
        const u32 count=rd32(batch+4);
        for (u32 j=0;j<count;j++,v+=40,n++) {
            const f32 *p=usview_thread.xyz[n], *r=rows[(int)(8.5f+1.6f*p[1])];
            for (int k=0;k<3;k++,r+=4)
                wrf32(v+4*k,r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3]);
        }
    }
}

/* Embargo (5146) bends the 861 cm chain at 78 cm joint intervals.
 * Preserve the original chain poses and interpolate across the high
 * weight transition on either side of each joint. Chain's one texture
 * unit leaves its two spare UV channels free for the bind position. */
static gptr usview_chain;
static void usview_bind_chain(gptr part)
{
    if (rd16(part+32)!=161 || rd16(part+34)!=17 || rd16(part+36)!=1 ||
        rd16(part+38)!=11 || rd8(part+rd32(part+52)+9)!=1) return;
    const gptr batches=part+rd32(part+56);
    for (u32 i=0;i<11;i++) {
        const gptr a=batches+16*i;
        if (rd16(a+2)!=4+i || rd32(a+4)>1300) return;
    }
    for (u32 i=0;i<11;i++) {
        const gptr a=batches+16*i;
        wr16(a+2,0);
        gptr v=part+rd32(a+8);
        for (u32 j=0;j<rd32(a+4);j++,v+=40)
            for (u32 k=0;k<3;k++) wr32(v+24+4*k,rd32(v+4*k));
    }
    usview_chain=part;
}

static void usview_skin_chain(u32 frame)
{
    const gptr part=usview_chain;
    if (!part || frame<26 || frame>229) return;
    const u32 f=frame<76?frame-26:frame-76;
    const gptr m=part+rd32(part+48)+48*17*f;
    f32 transforms[12][12];
    for (int i=0;i<12;i++) {
        wrf32(m+i*4,i%5==0?1.f:0.f);
        for (int j=0;j<12;j++) transforms[j][i]=rdf32(m+48*(4+j)+4*i);
    }
    for (u32 i=0;i<11;i++) {
        const gptr batch=part+rd32(part+56)+16*i;
        gptr v=part+rd32(batch+8);
        const u32 count=rd32(batch+4);
        for (u32 j=0;j<count;j++,v+=40) {
            const f32 x=rdf32(v+24),y=rdf32(v+28),z=rdf32(v+32);
            const int ix=(int)fminf(11,fmaxf(1,.5f+x/7.8f));
            const f32 t=usview_ease(.5f+.3f*(x-7.8f*ix));
            const f32 *a=transforms[ix-1],*b=transforms[ix];
            for (int k=0;k<3;k++,a+=4,b+=4) {
                const f32 lo=x*a[0]+y*a[1]+z*a[2]+a[3], hi=x*b[0]+y*b[1]+z*b[2]+b[3];
                wrf32(v+4*k,lo+t*(hi-lo));
            }
        }
    }
}

static void usview_embargo(gptr p,gptr a,int lock)
{
    const int launch=rd16(a+2)==26;
    /* Leave room for the rotating end during the two camera sweeps.
     * The second instance replaces the first on the crossing frame. */
    if (launch && usview_chain) wr16(a+4,75);
    if (lock) wr8(a+9,1);
    const f32 r=fminf(1.48f,fmaxf(.82f,.65f*zfx.heights[1]/(80.f*zfx.unit)));
    if (!launch) wr8(a+8,3);
    for (u32 j=0;j<rd16(a+28);j++) {
        const gptr k=p+rd32(a+24)+24*j;
        if (launch && rd8(k+4)==1) {
            wrf32(k+8,rdf32(k+8)*.8f);
            wrf32(k+12,rdf32(k+12)*.7f);
            wrf32(k+16,rdf32(k+16)*.33f);
        } else if (!launch && rd8(k+4)==4) {
            /* Hook the lock over the near links, clear of the lower
             * left item message as the camera rotates into its hold. */
            wrf32(k+8,lock?5.f:0.f);
            wrf32(k+12,lock?23.f*r:-20.f);
            wrf32(k+16,lock?-94.f:70.f);
        }
    }
}

/* Sky Drop's ball in a row as Ultra Sun plays it: the script lets it go up 13 m, out of the picture from tick 100 on, and looks into the open sky.
 * Under a roof there is a bare wall to look at instead: here it goes off over the target's place, no higher than the ceiling, and
 * the picture follows it to its end as a star (mvu_ball, host/move_camera_usum.inc). In the script's cm over the user's ground. */
static f32 usview_sky;
static f32 usview_taller(void) { return (zfx.home[1][1]-zfx.home[0][1])/zfx.unit-.5f*zfx.tall[0]; }   /* (it begins at the user's middle) */
static void usview_ball(f32 *at)
{
    const f32 f=(f32)zfx.frame, up=fmaxf(0,fminf(1,(f-90)/14)), on=fmaxf(0,fminf(1,(f-106)/22));
    const f32 y=65+300*up+(usview_sky-365)*on+usview_taller(), z=150+250*on;
    for (int k=0;k<3;k++) at[k]=zfx.home[0][k]+zfx.unit*(k==1 ? y : z*zfx.forward[k]);
}

/* Attach Sky Drop's sphere to the same point on the target throughout
 * the lift. Its second 200 cm translation was already in node 8. */
static void usview_lift(gptr p,gptr timeline)
{
    if (!zfx.path || zfx.frames!=160) return;
    if (zfx.tall[0]>0) {
        usview_sky=fmaxf(365,fminf(700,.9f*arena_ceiling()/zfx.unit-usview_taller()-60));
        for (u32 i=0;i<rd16(timeline+2);i++) {
            const gptr ev=p+rd32(timeline+8)+48*i;
            if (rd8(ev+4)!=13 || rd8(ev+5)!=1 || rd16(ev)!=106) continue;
            wrf32(ev+16,usview_sky); wrf32(ev+20,400);
        }
        return;
    }
    const f32 center=fminf(66.f,fmaxf(26.f,.5f*zfx.heights[1]/zfx.unit));
    for (u32 i=0;i<rd16(timeline+2);i++) {
        const gptr ev=p+rd32(timeline+8)+48*i;
        const u32 f=rd16(ev);
        if (rd8(ev+4)!=13 || rd8(ev+5)!=1 || f<70 || f>128) continue;
        wrf32(ev+20,0);
        f32 y=dxh_bef(zfx.path+32*(f>104?104:f)+20)+center;
        if (f>104) y+=(f-104)*(450.f/24);
        wrf32(ev+16,y);
    }
}

/* Snatch shows the user's face (the script's point 6): the slit closes over it, and the glint is in its eyes. Where they are as it
 * stands there at the start (host/move_points.inc), or, for a model without such joints, at .8 of its height. */
static f32 usview_eyes;
static void usview_snatch(gptr p,gptr timeline)
{
    MvActor a;
    f32 l[3],r[3];
    memset(&a,0,sizeof a);
    a.seq=zfx.seq[0]; a.model=zfx.actor[0]; a.height=zfx.heights[0];
    memcpy(a.feet,zfx.p[0],sizeof a.feet);
    usview_eyes=zfx.p[0][1]+.8f*zfx.heights[0];
    mvpt_find(0,&a);
    if (mvpt_key(0,&a,MPK_EYE_L,l) && mvpt_key(0,&a,MPK_EYE_R,r)) usview_eyes=.5f*(l[1]+r[1]);
    else if (mvpt_key(0,&a,MPK_HEAD,l) || mvpt_key(0,&a,MPK_MOUTH,l)) usview_eyes=l[1];
    for (u32 i=0;i<rd16(timeline+2);i++) {
        const gptr ev=p+rd32(timeline+8)+48*i;
        if (rd8(ev+4)==13 && rd8(ev+5)==1) wrf32(ev+16,(usview_eyes-zfx.p[1][1])/zfx.unit);
    }
}

/* Two scripts are played round the target: Toxic Thread winds it into a cocoon, and out of Hyperspace Hole's hole the user comes up
 * beside it. They are made for one of zfx.tall cm and filmed from as far. XD's stand two to four times as far apart for their size: a
 * small one was a speck in the middle of the cocoon, and with the eye come up to it the user stood half outside the picture. So all that
 * is round it takes its size, about its feet: models, sets of particles, the user's way beside it, and the eye and what that looks at,
 * the more the nearer it looks to it (the battle's own view looks 191 cm before it and stays). The picture is the script's again.
 * `both`: the user comes to it, out of a hole in the floor, so it is the size of the larger of the two; the script brings it up and down
 * askew, where no floor shows it, and with one (usview_sunk) it has to be under its hole while it is below. `lane`: the sets that fly to
 * it from the user; they keep their way and only end at its middle. */
static void usview_number(u8* p,f32 v) { u32 w; memcpy(&w,&v,4); w=__builtin_bswap32(w); memcpy(p,&w,4); }
static void usview_round_target(gptr p,gptr timeline,int both,u32 lane)
{
    f32 s=.2f;
    u32 his=0, near=0;   /* (sets on its own ground, and those that are placed beside it from the user's) */
    if (zfx.seq[0]==zfx.seq[1] || !zfx.cameras) return;
    for (int i=!both;i<2;i++) s=fmaxf(s,fmaxf(zfx.full[i],1.25f*zfx.wide[i])/(zfx.tall[i]*zfx.unit));
    s=fminf(2.f,s);
    zfx.tall[1]*=s;      /* (a row for one of its height: xd_zshot.inc, mfx_grown) */
    for (u32 i=0;i<rd16(timeline);i++) {
        const gptr a=p+rd32(timeline+4)+32*i;
        if (rd8(a+8)!=7 || rdf32(a+20)<300) continue;   /* (said from the user's ground; it stands 400 cm down the lane) */
        for (int k=0;k<3;k++) wrf32(a+12+4*k,s*rdf32(a+12+4*k)+(k==2?400*(1-s):0));
        for (u32 j=0;j<rd16(a+28);j++) {
            const gptr k=p+rd32(a+24)+24*j;
            if (rd8(k+4)==1 || rd8(k+4)==4) for (int l=0;l<3;l++) wrf32(k+8+4*l,s*rdf32(k+8+4*l));   /* (size, way) */
        }
    }
    for (u32 i=0;i<rd16(timeline+2);i++) {
        const gptr e=p+rd32(timeline+8)+48*i;
        const u32 kind=rd8(e+4), set=rd8(e+5), bit=set<32?1u<<set:0;
        if (!bit || kind<12 || kind>14) continue;
        if (kind==12) { near&=~bit; his=rd8(e+7)==8?his|bit:his&~bit; continue; }
        if (kind==13 && !(his&bit)) {
            near&=~bit;
            if (rdf32(e+20)<300) continue;
            if (lane&bit) { wrf32(e+16,s*rdf32(e+16)); continue; }
            near|=bit;
            wrf32(e+20,400*(1-s)+s*rdf32(e+20));
            for (int k=0;k<2;k++) wrf32(e+12+4*k,s*rdf32(e+12+4*k));
        } else if ((his|near)&bit) for (int k=0;k<3;k++) wrf32(e+12+4*k,s*rdf32(e+12+4*k));
    }
    f32 there[2]={0,0};   /* (where it stands beside the target) */
    for (u32 f=0;both && zfx.path && f<zfx.frames && !there[1];f++) {
        const u8* c=zfx.path+32*f;
        if (dxh_bef(c+8)>=300 && dxh_bef(c+4)>-1) { there[0]=dxh_bef(c); there[1]=dxh_bef(c+8); }
    }
    for (u32 f=0;there[1]>0 && f<zfx.frames;f++) {
        u8* c=zfx.path+32*f;
        const int far=dxh_bef(c+8)>=300;
        if (dxh_bef(c+4)<0) { usview_number(c,far?there[0]:0); usview_number(c+8,far?there[1]:0); }
    }
    for (u32 f=0;zfx.path && f<zfx.frames;f++) {
        u8* c=zfx.path+32*f;
        if (dxh_bef(c+8)<300) continue;
        for (int k=0;k<3;k++) usview_number(c+4*k,s*dxh_bef(c+4*k)+(k==2?400*(1-s):0));
    }
    for (u32 f=0;f<zfx.ncam;f++) {
        u8* c=zfx.cameras+32*f;
        const f32 x=dxh_bef(c+16), z=dxh_bef(c+24)-400, to=fmaxf(0,1-sqrtf(x*x+z*z)/190)*(s-1);
        for (int k=0;k<6;k++) { const f32 v=dxh_bef(c+4+4*k); usview_number(c+4+4*k,v+to*(v-(k%3==2?400:0))); }
    }
    if (zfx.log) colo_log("ZFX: %u what is round the target in its size: %.2f of the script's\n",zfx.id,(double)s);
}
/* Hyperspace Hole: the user goes down into one hole and comes up out of the other while the script has its stage off, so no floor hid what
 * was still below, and it hung in the air under the hole. (Dark Void's ball lies half under the floor and covers its body itself, and the
 * Z-Moves have scenes of their own down there: not for them.) port_src/xd/zfx.inc, zfx_ground. */
static u32 usview_sunk(void)
{
    return zfx.ordinary && zfx.id==20593 && zfx.p[0][1]<zfx.home[0][1]-2*zfx.unit;
}
static void usview_effects(gptr p)
{
    const gptr t=p+rd32(p+rd32(p+28)+12);
    usview_thread.part=0;
    usview_chain=0;
    const int own=zfx.tall[0]>0;   /* (a row as Ultra Sun plays it: only the skins, no other places or sizes) */
    if (zfx.ordinary && zfx.id==30507) usview_lift(p,t);
    if (zfx.ordinary && zfx.id==20289) usview_snatch(p,t);
    if (zfx.ordinary && own && (zfx.id==20593 || zfx.id==20672)) usview_round_target(p,t,zfx.id==20593,zfx.id==20672?1u<<1:0);
    for (u32 i=0;i<rd16(t);i++) {
        const gptr a=p+rd32(t+4)+32*i;
        const gptr part=p+rd32(p+rd32(p+12)+4*rd16(a));
        if (zfx.dance && rd8(a+8)==4) {
            char name[33];
            memcpy(name,G(part),32); name[32]=0;
            if (!strstr(name,"kyara_aura")) continue;
            /* The trainers are deeper than the source rigs. Recede the
             * yellow flare as a whole, keeping its spread and ground arc
             * behind the extended glove, boot heels and toes. */
            wrf32(a+20,-76.f);
            wrf32(a+16,-12.f);
            for (u32 j=0;j<rd16(a+28);j++) {
                const gptr k=p+rd32(a+24)+24*j;
                if (rd8(k+4)!=1) continue;
                wrf32(k+8,rdf32(k+8)*1.18f);
                wrf32(k+12,rdf32(k+12)*1.18f);
                wrf32(k+16,rdf32(k+16)*.19f);
            }
        } else if (zfx.ordinary && zfx.id==20672 && !memcmp(G(part),"ew672_hit01",12)) {
            usview_bind_thread(part);
        } else if (zfx.ordinary && zfx.id==20373) {
            if (!memcmp(G(part),"ew373_df_chain01",17)) {
                if (rd16(a+2)==26) usview_bind_chain(part);
                if (!own) usview_embargo(p,a,0);
            } else if (!own && !memcmp(G(part),"ew373_df_lock01",16)) usview_embargo(p,a,1);
        } else if (own) continue;
        else if (zfx.ordinary && zfx.id==20665 && !memcmp(G(part),"ew665_hand",11)) {
            /* Clear the face behind Ice Hammer's split knuckle without
             * hiding the model or changing the timing of the landing. */
            for (u32 j=0;j<rd16(a+28);j++) {
                const gptr k=p+rd32(a+24)+24*j;
                if (rd8(k+4)!=4) continue;
                wrf32(k+8,16.f); wrf32(k+12,-53.f); wrf32(k+16,-14.f);
            }
        } else if (zfx.ordinary && zfx.id==20621) {
            if (!memcmp(G(part),"ew621_bgM",10)) {
                /* Aim the open side of the hemispherical backdrop
                 * toward this arena's camera throughout the orbit. */
                wr8(a+9,1);
                wrf32(a+12,0); wrf32(a+16,116.f); wrf32(a+20,-45.f);
                for (u32 j=0;j<rd16(a+28);j++) {
                    const gptr k=p+rd32(a+24)+24*j;
                    if (rd8(k+4)==2) wrf32(k+12,0);
                }
            } else if (!memcmp(G(part),"ew621_hand",11)) {
                /* The final punch shrinks to a single distant locator.
                 * Retire it at the same cut as the portal background. */
                wr16(a+4,349);
            }
        }
    }
}

/* Ultra Sun's wide shots hold two bodies of 150 cm that stand 400 cm apart, the near one 38 % of the picture high, the
 * far one 26 %. In XD's arenas the same two stand two and three times as far apart for their size, and both were
 * specks at its edges. The picture is composed as the script has it, from where they really stand: the near one as
 * high as his size makes him in the script's shot and at his place in it, the far one at his; for that the eye comes
 * up to the near one and round behind him, at the script's pitch, with a slightly longer lens. It comes no nearer than
 * both stay whole in the picture, for one may be ten times as tall, and not much nearer than a third of the way, for
 * the effects have the script's size. For a very long one it goes back. */
static struct {
    u32 start;
    f32 weight, half[2], x[2], z[2];   /* (half as high, half as wide as they are, as the move begins) */
    int blocked;
    u32 from, to;     /* (the ticks for which the script's shot has both in it) */
    f32 view[7];      /* (the last picture of both) */
} usnear;
/* the script's shot this frame: its lens (the tangent of its half angle), how flat it looks, the two of them in it */
typedef struct { f32 t, flat, f[3], X[2], Y[2], z[2]; int one; } UsShot;
/* the shot from `small` of its distance to the near one: how much air is left over and under the two in it (below 0:
 * one is cut), how deep they are in it, and where it looks (g; s and w to its left and up) */
typedef struct { f32 tn, depth, far, side, y, air, g[3], s[3], w[3]; } UsPair;
static void usnear_shot(const UsShot *v, f32 small, UsPair *c)
{
    const int one=v->one, other=!one;
    const f32 tn=v->t*(1-.25f*fmaxf(0,1-small)), depth=v->z[one]*small*v->t/tn, flat=v->flat;
    const f32 *p=zfx.home[2*one+1], *q=zfx.home[2*other+1];
    const f32 there=v->X[other];
    f32 side=0, room=0, wide=0, place=0;
    /* the direction in which the far one is at his place: between the script's and straight over the near one */
    const f32 from=atan2f(v->f[0],v->f[2]);
    f32 turn=atan2f(q[0]-p[0],q[2]-p[2])-from;
    while (turn>3.14159265f) turn-=6.2831853f;
    while (turn<-3.14159265f) turn+=6.2831853f;
    f32 *g=c->g, *s=c->s, *w=c->w, far=depth, miss0=0, lo=0, hi=1;
    for (int i=0;i<18;i++) {
        const f32 now=i?.5f*(lo+hi):0, angle=from+now*turn;
        g[0]=flat*sinf(angle); g[1]=v->f[1]; g[2]=flat*cosf(angle);
        s[0]=-g[2]/flat; s[1]=0; s[2]=g[0]/flat;
        room=.97f-(fabsf(s[0])*usnear.x[one]+fabsf(s[2])*usnear.z[one])/(1.18f*tn*depth);
        side=fmaxf(-fmaxf(room,.3f),fminf(fmaxf(room,.3f),v->X[one]));
        f32 x=side*1.18f*tn*depth;
        far=depth;
        for (int k=0;k<3;k++) { x+=(q[k]-p[k])*s[k]; far+=(q[k]-p[k])*g[k]; }
        const f32 at=1.18f*tn*fmaxf(far,1), edge=fmaxf(.4f,.97f-(fabsf(s[0])*usnear.x[other]+fabsf(s[2])*usnear.z[other])/at);
        const f32 miss=x/at-fmaxf(-edge,fminf(edge,there));
        place=x/at; wide=.97f-room+.35f*(fabsf(s[0])*usnear.x[other]+fabsf(s[2])*usnear.z[other])/at;
        if (!i) { miss0=miss; if (fabsf(miss)<.01f) break; continue; }
        if (miss*miss0>0) lo=now; else hi=now;
    }
    w[0]=-g[0]*g[1]/flat; w[1]=flat; w[2]=-g[2]*g[1]/flat;
    /* as high in the picture as the script has the two, and the heads and feet of both in it */
    f32 rise=0;
    for (int k=0;k<3;k++) rise+=(q[k]-p[k])*w[k];
    far=fmaxf(far,1);
    const f32 near=.94f*tn-usnear.half[one]/depth, back=(.94f*tn-usnear.half[other]/far)*far/depth, off=rise/depth;
    const f32 top=fminf(near,back-off), bottom=fmaxf(-near,-back-off);
    f32 y=(.5f*(v->Y[0]+v->Y[1])*2*tn-rise/far)/(1+depth/far);
    y=top<bottom?.5f*(top+bottom):fminf(top,fmaxf(bottom,y));
    c->tn=tn; c->depth=depth; c->far=far; c->side=side; c->y=y; c->air=fminf(top-bottom,room-.3f);
    if (zfx.tall[0]>0) {   /* (where the script has the far one beside the near one, or above him, he is not behind him) */
        const f32 body=75*zfx.unit/(v->t*v->z[one]), clear=fmaxf(fabsf(there-v->X[one])-.5f*body,v->Y[other]-v->Y[one]-body);
        const f32 over=((rise+depth*y)/far-y-usnear.half[one]/depth)/tn;
        c->air=fminf(c->air,fmaxf(fabsf(place-side)-fmaxf(0,fminf(1,5*clear))*wide,over));
    }
}
/* Whether the script's shot has the places of both in it, for half a second at the least: a glide from the one to the other
 * that has them so for some ticks is no picture of both. */
static int usnear_has(u32 f)
{
    const u8* key=zfx.cameras+32*f;
    f32 q[7];
    for (int k=0;k<7;k++) q[k]=dxh_bef(key+4+4*k);
    const f32 g[3]={q[3]-q[0],q[4]-q[1],q[5]-q[2]}, far=sqrtf(g[0]*g[0]+g[1]*g[1]+g[2]*g[2]), flat=sqrtf(g[0]*g[0]+g[2]*g[2]), t=tanf(.008726646f*q[6]);
    if (!(flat>.1f*far)) return 0;
    for (int i=0;i<2;i++) {
        const f32 p[3]={-q[0],75-q[1],(i?400:0)-q[2]}, z=(p[0]*g[0]+p[1]*g[1]+p[2]*g[2])/far;
        const f32 x=(p[0]*g[2]-p[2]*g[0])/flat, y=(p[1]*flat*flat-g[1]*(p[0]*g[0]+p[2]*g[2]))/(flat*far);
        if (z<40 || fmaxf(fabsf(x)/1.18f,fabsf(y))>1.3f*t*z) return 0;
    }
    return 1;
}
static int usnear_lasts(u32 f)
{
    if (zfx.tall[0]<=0) return 1;
    if (f>=zfx.ncam) f=zfx.ncam-1;
    if (f<usnear.from || f>=usnear.to) {
        usnear.from=f; usnear.to=f+1;
        if (!usnear_has(f)) return 0;
        while (usnear.from && !(dxh_be16(zfx.cameras+32*usnear.from+2)&1) && usnear_has(usnear.from-1)) usnear.from--;
        while (usnear.to<zfx.ncam && !(dxh_be16(zfx.cameras+32*usnear.to+2)&1) && usnear_has(usnear.to)) usnear.to++;
    } else if (usnear.to==usnear.from+1 && !usnear_has(f)) return 0;
    return usnear.to-usnear.from>=30;
}
static f32 usview_near(const f32 *eye, const f32 *at, f32 fov, int cut, f32 share, f32 *e, f32 *a, f32 *lens)
{
    const f32 u=zfx.unit, floor=zfx.home[0][1], t=tanf(.008726646f*fov);
    if (usnear.start!=zfx.start || !zfx.frame) {
        usnear.start=zfx.start; usnear.weight=0; usnear.blocked=0; usnear.from=usnear.to=0;
        for (int i=0;i<2;i++) {
            f32 lo[3],hi[3];
            usnear.half[i]=.5f*zfx.heights[i];
            usnear.x[i]=usnear.z[i]=.7f*zfx.radius[i];
            if (zfx.actor[i] && colo_model_box(zfx.actor[i],lo,hi)) {
                usnear.half[i]=.5f*fmaxf(1,hi[1]-lo[1]);
                usnear.x[i]=.5f*(hi[0]-lo[0]);
                usnear.z[i]=.5f*(hi[2]-lo[2]);
            }
        }
        cut=1;
    }
    UsShot v;
    f32 *f=v.f, *z=v.z, n=0, want=1;
    for (int k=0;k<3;k++) { f[k]=at[k]-eye[k]; n+=f[k]*f[k]; }
    n=sqrtf(n);
    const f32 flat=sqrtf(f[0]*f[0]+f[2]*f[2])/n;
    if (n<.05f || flat<.1f) return 0;
    for (int k=0;k<3;k++) f[k]/=n;
    const f32 r[3]={-f[2]/flat,0,f[0]/flat}, up[3]={-f[0]*f[1]/flat,flat,-f[2]*f[1]/flat};
    for (int i=0;i<2;i++) {
        f32 x=0,y=0; z[i]=0;
        for (int k=0;k<3;k++) {
            const f32 q=zfx.home[2*i][k]+(k==1?75*u:0)-eye[k];
            x+=q*r[k]; y+=q*up[k]; z[i]+=q*f[k];
        }
        if (z[i]<40*u) { want=0; z[i]=40*u; }
        v.X[i]=x/(1.18f*t*z[i]); v.Y[i]=y/(t*z[i]);
        want*=usview_ease((1.3f-fmaxf(fabsf(v.X[i]),fabsf(v.Y[i])))/.3f);
    }
    const int one=v.one=z[1]<z[0], other=!one;   /* (the near one, the far one) */
    v.t=t; v.flat=flat;
    /* (seen from the side, both are as near: there is nothing to come up to) */
    f32 small=1-(1-fminf(1,fmaxf(.36f,usnear.half[one]/(75*u))))*fminf(1,(z[other]/z[one]-1)/.3f);
    UsPair c;
    usnear_shot(&v,small,&c);
    if (c.air<0) {
        f32 lo=small, hi=1.5f;
        for (int i=0;i<9;i++) {
            small=.5f*(lo+hi);
            usnear_shot(&v,small,&c);
            if (c.air<0) lo=small; else hi=small;
        }
        usnear_shot(&v,small=hi,&c);
    }
    if (!zfx.shown[0] || !zfx.shown[1] || zfx.seq[0]==zfx.seq[1] || usnear.blocked || !usnear_lasts(zfx.frame)) want=0;
    want*=share*usview_ease((fabsf(1-small)-.03f)/.1f);
    usnear.weight+=(want-usnear.weight)*(cut?1:.18f);
    if (usnear.weight<.004f) return 0;
    if (zfx.tall[0]>0 && want<.5f*usnear.weight) {   /* (the script's shot leaves the two: that picture stays as it was while it goes) */
        for (int k=0;k<3;k++) { e[k]=usnear.view[k]; a[k]=usnear.view[k+3]; }
        *lens=usnear.view[6];
        return usnear.weight;
    }
    const f32 *p=zfx.home[2*one+1], *g=c.g, *s=c.s, *w=c.w, tn=c.tn, depth=c.depth;
    for (int k=0;k<3;k++) {
        e[k]=p[k]-depth*(g[k]+c.side*1.18f*tn*s[k]+c.y*w[k]);
        if (k==1) e[k]=fmaxf(e[k],floor+2);
    }
    for (int k=0;k<3;k++) a[k]=e[k]+.5f*(depth+c.far)*g[k];
    *lens=114.591559f*atanf(tn);
    for (int k=0;k<3;k++) { usnear.view[k]=e[k]; usnear.view[k+3]=a[k]; }
    usnear.view[6]=*lens;
    /* a move that strikes all leaves the others in sight: not with one of them before the lens */
    for (int k=0;k<12;k++) {
        const gptr seq=rd32(0x80478170u+16*(k/3)+4*(k%3)), model=seq?dxh_model_of_seq(seq):0;
        f32 l[3],h[3],x=0,ahead=0;
        if (!model || seq==zfx.seq[0] || seq==zfx.seq[1] || !rd8(seq+6) || !colo_model_box(model,l,h)) continue;
        for (int i=0;i<3;i++) { const f32 c=.5f*(l[i]+h[i])-e[i]; x+=c*s[i]; ahead+=c*g[i]; }
        const f32 body=.3f*(h[0]-l[0]+h[2]-l[2]);
        if (ahead>-body && ahead-body<depth && fabsf(x)<body+1.18f*tn*fmaxf(0,ahead)) usnear.blocked=1;
    }
    if (usnear.blocked) { if (cut) usnear.weight=0; return usnear.weight; }
    return usnear.weight;
}

/* while one of the views made by hand below holds, the general ones keep out */
static int usview_own(void)
{
    const u32 f=zfx.frame;
    if (zfx.tall[0]>0) return 0;   /* (the script's own shots) */
    return (zfx.id==20373 && f>=20 && f<99) || (zfx.id==20507 && f<52) || (zfx.id==30507 && f>=105) || zfx.id==20289;
}
static void usview_frame(f32 *at, f32 *d, f32 *dist)
{
    const f32 f=(f32)zfx.frame,u=zfx.unit;
    if (zfx.tall[0]>0) return;   /* (the script's own shots) */
    if (zfx.id==20373 && f>=20 && f<99) {
        const f32 t=usview_ease((f-20)/12)*usview_ease((99-f)/19);
        *dist+=t*fmaxf(0,550.f*u-*dist);
        at[1]+=t*24.f*u;
    } else if (zfx.id==20289) {
        /* Snatch: the user's face (usview_snatch), not its middle. */
        const f32 t=usview_ease((f-2)/34)*usview_ease((160-f)/46);
        at[1]+=t*(usview_eyes-at[1]);
    } else if (zfx.id==30507 && f>=105) {
        /* Carry the upward tilt through the end of the streak. */
        const f32 follow=usview_ease((f-105)/30);
        at[1]=zfx.home[2][1]+u*(327.f+345.f*follow);
        for (int k=0;k<=2;k+=2) at[k]=zfx.home[2][k];
    } else if (zfx.id==20507 && f<52) {
        /* Continue the aerial establishing view into the first descent
         * camera. Avoid the pan to the floor before the drop starts. */
        const f32 s=usview_ease(f/52);
        const f32 *a=zfx.forward;
        const f32 x=220.f-42.1f*s, y=-200.f+254.7f*s, z=-338.f+64.3f*s;
        const f32 length=sqrtf(x*x+y*y+z*z);
        d[0]=(x*a[2]+z*a[0])/length;
        d[1]=y/length;
        d[2]=(z*a[2]-x*a[0])/length;
        *dist=length*u*zfx.zoom;
        for (int k=0;k<3;k++) at[k]=zfx.home[2][k];
        at[1]+=(439.f-57.f*s)*u+zfx.lift;
    }
}
