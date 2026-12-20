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

/* Attach Sky Drop's sphere to the same point on the target throughout
 * the lift. Its second 200 cm translation was already in node 8. */
static void usview_lift(gptr p,gptr timeline)
{
    if (!zfx.path || zfx.frames!=160) return;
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

static void usview_effects(gptr p)
{
    const gptr t=p+rd32(p+rd32(p+28)+12);
    usview_thread.part=0;
    usview_chain=0;
    if (zfx.ordinary && zfx.id==30507) usview_lift(p,t);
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
                usview_embargo(p,a,0);
            } else if (!memcmp(G(part),"ew373_df_lock01",16)) usview_embargo(p,a,1);
        } else if (zfx.ordinary && zfx.id==20665 && !memcmp(G(part),"ew665_hand",11)) {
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

static void usview_pair(f32 *at, const f32 *d, f32 *dist, f32 fov, f32 weight)
{
    const f32 h=sqrtf(d[0]*d[0]+d[2]*d[2]), lens=tanf(.008726646f*fov);
    f32 center[3],want=*dist;
    if (h<.001f || weight<=0) return;
    /* XD section 8 can carry a defender behind the nominal center
     * for a second. Lead its recoil, then settle with the wide cut. */
    const f32 f=(f32)zfx.frame;
    const f32 lead=usview_ease((f-78)/11)*usview_ease((146-f)/26);
    for (int k=0;k<3;k++)
        center[k]=.5f*(zfx.p[1][k]+zfx.p[3][k])+72.f*lead*zfx.unit*zfx.forward[k];
    for (int i=0;i<2;i++) {
        const f32 *p=zfx.p[2*i+1];
        const f32 x=p[0]-center[0],y=p[1]-center[1],z=p[2]-center[2];
        const f32 along=x*d[0]+y*d[1]+z*d[2];
        const f32 side=fabsf(x*d[2]-z*d[0])/h, up=fabsf(y-along*d[1])/h;
        const f32 r=fmaxf(.5f*zfx.heights[i],zfx.radius[i])+zfx.unit*(i?46.f+88.f*lead:26.f);
        const f32 pad=fmaxf(up+.7f*zfx.heights[i],.86f*(side+r));
        want=fmaxf(want,along+pad/lens);
    }
    for (int k=0;k<3;k++) at[k]+=weight*(center[k]-at[k]);
    *dist+=weight*(want*(1.f+.1f*lead)-*dist);
}

static void usview_frame(f32 *at, f32 *d, f32 *dist, f32 fov)
{
    const f32 f=(f32)zfx.frame,u=zfx.unit;
    if (zfx.id==20373 && f>=20 && f<99) {
        const f32 t=usview_ease((f-20)/12)*usview_ease((99-f)/19);
        *dist+=t*fmaxf(0,550.f*u-*dist);
        at[1]+=t*24.f*u;
    } else if (zfx.id==20498 && f>75 && zfx.shown[0] && zfx.shown[1]) {
        /* Chip Away. Open to the returning pair after the dark shutter. */
        usview_pair(at,d,dist,fov,usview_ease((f-75)/15));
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
