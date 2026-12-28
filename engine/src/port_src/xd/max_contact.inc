/* World-space accents for key moments where Sword's original camera-facing
 * masks do not convey depth through an XD battle camera. All variation is
 * an analytic function of the attack clock. Never consume battle RNG.
 * Uses the existing position+colour vertex layout in view space. */
static void mc_begin(u32 add)
{
    GXSetNumTexGens(0);
    GXSetTevOrder(0,0xff,0xff,4);
    GXSetTevDirect(0);
    GXSetTevSwapMode(0,0,0);
    GXSetTevColorIn(0,CC_ZERO,CC_ZERO,CC_ZERO,CC_RASC);
    GXSetTevAlphaIn(0,CA_ZERO,CA_ZERO,CA_ZERO,CA_RASA);
    GXSetTevColorOp(0,0,0,0,1,TEV_PREV);
    GXSetTevAlphaOp(0,0,0,0,1,TEV_PREV);
    GXSetNumTevStages(1);
    GXSetBlendMode(1,4,add?1:5,0);
    GXSetZMode(1,3,0);
    GXSetAlphaCompare(7,0,0,7,0);
    GXSetCullMode(0);
}
static void mc_vertex(const f32 *v,u32 c,f32 opacity)
{
    u8 rgba[4]={(u8)(c>>16),(u8)(c>>8),(u8)c,dx_u8(opacity)};
    f32 uv[3][2]={{0,0},{0,0},{0,0}};
    dx_emit_vertex(v,rgba,rgba,uv);
}
static f32 mc_smooth(f32 x)
{
    x=dx_clamp01(x);
    return x*x*(3.0f-2.0f*x);
}
static void mc_glow(const f32 *v, f32 radius, u32 hot, u32 rim, f32 alpha, f32 stretch)
{
    u32 i;
    if (v[2]>-4.0f || radius<0.025f || alpha<0.003f) return;
    GXBegin(0xa0,7,22);
    mc_vertex(v,hot,alpha);
    for (i=0;i<=20;i++) {
        const f32 t=DX_TAU*(f32)i/20.f;
        f32 p[3]={v[0]+dx_cos(t)*radius,v[1]+dx_sin(t)*radius*stretch,v[2]};
        mc_vertex(p,rim,0);
    }
    GXEnd();
}
/* A glowing ground contact ellipse. Both edges are feathered. */
static void mc_ring(f32 view[3][4],const f32 *foot,f32 radius,f32 band,u32 color,f32 alpha)
{
    u32 row,i,j;
    if (alpha<.006f) return;
    for (row=0;row<2;row++) {
        GXBegin(0x98,7,82);
        for (i=0;i<=40;i++) {
            f32 t=DX_TAU*(f32)i/40.f;
            for (j=row;j<=row+1;j++) {
                f32 rr=radius+((f32)j-1.0f)*band;
                f32 q[3]={foot[0]+rr*dx_cos(t),foot[1]+.46f,foot[2]+rr*dx_sin(t)},v[3];
                dx_xform(view,q,v);
                mc_vertex(v,color,j==1?alpha:0);
            }
        }
        GXEnd();
    }
}
/* A turbulent photosphere with a soft corona. Evaluate continuous 3D
 * coordinates on the shell so longitude never produces a spoke at its pole. */
static void mc_orb(const f32 *v,f32 radius,f32 tick,f32 alpha)
{
    u32 i,j,k;
    if (alpha<.01f || v[2]>-4.f) return;
    mc_begin(1);
    mc_glow(v,2.22f*radius,0xffb429,0xd32c00,.82f*alpha,1.02f);
    mc_begin(0);
    for(j=0;j<8;j++) {
        GXBegin(0x98,7,82);
        for(i=0;i<=40;i++) {
            f32 t=(f32)i*DX_TAU/40.f, cs=dx_cos(t),sn=dx_sin(t);
            for(k=j;k<=j+1;k++) {
                f32 u=dx_sin(.19634954f*k),z=dx_cos(.19634954f*k);
                f32 x=cs*u,y=sn*u,ft=tick*.087f;
                f32 a=5.1f*x-3.3f*y+1.6f*z+ft;
                f32 b=7.3f*y+3.7f*x+2.2f*z-1.4f*ft;
                f32 w=dx_sin(a+1.6f*dx_sin(b))*.51f+dx_cos(2.4f*b+.8f*dx_sin(2.1f*a))*.29f
                    +.2f*dx_sin(14.7f*x-11.1f*z+ft*1.8f);
                f32 r=radius*(1.f+.085f*w*u*u);
                f32 p[3]={v[0]+x*r,v[1]+y*r,v[2]+z*r};
                f32 heat=dx_clamp01(.31f+.71f*z+.12f*y-.09f*x+w*(.25f+.25f*u));
                u32 c=0xff0000u+((u32)(43.f+209.f*heat)<<8)+(u32)(7.f+169.f*heat*heat*heat);
                mc_vertex(p,c,alpha*(k==8?.61f:.995f));
            }
        }
        GXEnd();
    }
    mc_begin(1);
    for(j=0;j<14;j++) {
        f32 seed=(f32)j*2.3999632f;
        f32 age=dx_fmod1(tick*(.016f+.001f*(j%5))+.618034f*j);
        f32 life=dx_sin(age*3.14159265f);
        f32 from=seed+tick*.041f;
        f32 dir=.74f+.3f*dx_sin(seed);
        GXBegin(0x98,7,26);
        for(i=0;i<=12;i++) {
            f32 u=i/12.f, arc=dx_sin(u*3.14159265f);
            f32 t=from-u*dir+.093f*dx_sin(6.f*u+3.f*seed+tick*.15f);
            for(k=0;k<2;k++) {
                f32 rr=radius*(.72f+.54f*u+.18f*age*u+arc*(.21f*k-.07f));
                f32 p[3]={v[0]+dx_cos(t)*rr,v[1]+(dx_sin(t)*rr+u*u*.31f*radius),v[2]+.53f*radius};
                mc_vertex(p,k?0xff2f02:0xffcf44,(k?.10f:.93f)*arc*life*alpha);
            }
        }
        GXEnd();
    }
    for(j=0;j<27;j++) {
        f32 angle=2.399963f*j;
        f32 u=dx_fmod1(tick*(.0135f+.0014f*(j%9))+.618034f*j);
        f32 rr=radius*(.91f+u*(.60f+.12f*(j%5)));
        f32 p[3]={v[0]+dx_cos(angle+.52f*u)*rr,v[1]+dx_sin(angle+.52f*u)*rr+radius*.72f*u*u,v[2]+.42f*radius};
        mc_glow(p,radius*(.017f+.015f*(j%4)),0xfff490,0xff6601,dx_sin(u*3.14159265f)*alpha,1.6f);
    }
}
static void mc_fire_path(const f32 *a,const f32 *b,f32 ha,f32 hb,f32 frame,f32 *p)
{
    f32 t=dx_clamp01((frame-119.f)/112.f);
    f32 g=t*(.56f+.44f*t);
    /* The embedded ball is hidden during Wide Use, from the liftoff
     * until the airborne cut. Plant the sphere against the authored
     * right boot, then drop under gravity into the opposing position. */
    f32 kick=mc_smooth((frame-76.f)/40.f);
    f32 release=mc_smooth((frame-119.f)/26.f);
    f32 forward=ha*(.42f+.18f*kick)*(1.f-release);
    f32 sideways=.03f*ha*(1.f-release);
    f32 dx=b[0]-a[0],dz=b[2]-a[2],len=dx_sqrt(dx*dx+dz*dz);
    if(len<.001f)len=1.f;
    f32 u=g+forward/len;
    /* Avoid sliding back towards the user if its reach was already
     * more than half the distance between the battle positions. */
    if(t>0)u=(.60f*ha/len)*(1.f-g)+g;
    p[0]=a[0]+u*dx+sideways*dz/len;
    p[2]=a[2]+u*dz-sideways*dx/len;
    p[1]=a[1]+ha*(.58f-.28f*kick)*(1.f-g)+g*(b[1]+.40f*hb-a[1])+ha*.42f*4.f*t*(1.f-t);
}
/* Two successive lobes of hot gas rise off the contact patch. The first
 * expands rapidly, the second fans out behind the original smoke column.
 * Individual lips cool to orange as they reach the outer shock ring. */
static void mc_blast(f32 view[3][4],const f32 *b,f32 radius,f32 t)
{
    f32 p[3],v[3],u=dx_clamp01((t-.04f)*1.66f);
    f32 hot=mc_smooth(8.f*u)*(1.f-mc_smooth(u));
    u32 i;
    if(hot<.002f)return;
    p[0]=b[0];p[1]=b[1]+radius*(.57f+.8f*u);p[2]=b[2];
    dx_xform(view,p,v);
    mc_glow(v,radius*(1.16f+2.42f*dx_sqrt(u)),0xffe79a,0xef2600,hot*.93f,1.23f);
    for(i=0;i<14;i++){
        const f32 w=dx_fmod1((f32)i*.618034f),a=2.399963f*(f32)i;
        const f32 phase=dx_clamp01(u*1.09f-w*.23f);
        const f32 swell=dx_sqrt(phase);
        const f32 life=mc_smooth(phase*7.f)*(1.f-mc_smooth(phase))*hot;
        const f32 r=radius*(.49f+.62f*w)*swell*1.73f;
        const f32 d=radius*(1.47f+.89f*w)*swell;
        const f32 angle=a+.39f*phase;
        p[0]=b[0]+d*dx_cos(angle);p[2]=b[2]+d*dx_sin(angle);
        p[1]=b[1]+radius*(.24f+(.64f+1.35f*(i%3))*swell-.43f*phase*phase);
        dx_xform(view,p,v);
        mc_glow(v,r,i%3?0xffb635:0xff7518,0xc70b00,.64f*life,1.39f);
        mc_glow(v,.53f*r,0xfff9c2,0xff4500,.51f*life,1.18f);
    }
}
static void mc_fire(f32 view[3][4],u8 *st,f32 frame,u32 wide)
{
    f32 a[3],b[3],p[3],v[3],radius;
    f32 ha=SF(st,DX_W_HFULL),hb=SF(st,DX_W_THEIGHT);
    u32 j;
    if (frame<(wide?1.f:103.f) || frame>315.f || ha<1) return;
    for (j=0;j<3;j++) {a[j]=SF(st,DX_W_FEET+j);b[j]=SF(st,DX_W_TFEET+j);}
    radius=ha*.173f;
    if(radius<12.f)radius=12.f;
    if(radius>24.f)radius=24.f;
    if (frame<239.f) {
        f32 light=mc_smooth((frame-(wide?0.f:102.f))/(wide?15.f:17.f))*mc_smooth((239.f-frame)/10.f);
        mc_begin(1);
        if(frame>119.f)for (j=0;j<18;j++) {
            f32 delay=(f32)(18-j)*2.15f;
            f32 glow=mc_smooth((frame-delay-111.f)/25.f)*mc_smooth((244.f-frame)/18.f);
            f32 angle=.19f*frame+delay*.29f;
            mc_fire_path(a,b,ha,hb,frame-delay,p);
            p[1]+=.11f*delay*dx_sin(angle);
            dx_xform(view,p,v);
            mc_glow(v,radius*(1.02f-.020f*delay),0xffc332,0xed1000,glow*(.53f-.012f*delay),1.05f);
        }
        mc_fire_path(a,b,ha,hb,frame,p);
        dx_xform(view,p,v);
        mc_orb(v,radius*(.55f+.45f*light),frame,light);
    }
    if(frame>=226.f) {
        f32 t=(frame-226.f)/89.f;
        f32 alpha=mc_smooth(t*11.f)*(1.f-mc_smooth(t));
        mc_begin(1);
        mc_blast(view,b,radius,t);
        mc_ring(view,b,3.f+67.f*dx_sqrt(t),4.8f,0xffb22d,alpha);
        if(t>.13f)mc_ring(view,b,3.f+54.f*dx_sqrt(t-.13f),2.6f,0xff5921,.85f*alpha);
        for(j=0;j<42;j++) {
            f32 phase=dx_fmod1((f32)j*.618034f);
            f32 u=t-(f32)(j%5)*.035f;
            f32 angle=(f32)j*2.399963f;
            f32 d;
            f32 size=radius*(.035f+.23f*phase)*(1.f-u);
            if(u<=0 || u>.95f)continue;
            d=(14.f+phase*46.f)*dx_sqrt(u);
            p[0]=b[0]+d*dx_cos(angle);p[2]=b[2]+d*dx_sin(angle);
            p[1]=b[1]+.6f+(12.f+(f32)(j%7)*7.5f)*4.f*u*(1.f-u);
            dx_xform(view,p,v);
            mc_glow(v,size,0xffef9f,0xff3700,alpha,1.6f);
        }
    }
}
/* G-Max contact layers. Everything is evaluated from the move clock, in
 * battle coordinates. No new emitters, simulation steps, or RNG calls.
 * A pair of triangle strips shares the core of each tapered ribbon. */
enum { MC_STEPS = 14 };
static void mc_ribbon(f32 points[MC_STEPS+1][3], f32 width, u32 core, u32 edge, f32 alpha)
{
    f32 normal[MC_STEPS+1][2];
    int j, row;
    if (alpha < .008f) return;
    for (j=0;j<=MC_STEPS;j++) {
        const f32 *a=points[j?j-1:0], *b=points[j<MC_STEPS?j+1:j];
        const f32 dx=b[0]-a[0], dy=b[1]-a[1];
        const f32 u=(f32)j/MC_STEPS;
        const f32 k=width*4.f*u*(1.f-u)/dx_sqrt(dx*dx+dy*dy+.0001f);
        if (points[j][2]>-4.f) return;
        normal[j][0]=-dy*k; normal[j][1]=dx*k;
    }
    for (row=-1;row<=1;row+=2) {
        GXBegin(0x98,7,2*(MC_STEPS+1));
        for (j=0;j<=MC_STEPS;j++) {
            const f32 u=(f32)j/MC_STEPS;
            f32 *v=points[j];
            f32 q[3]={v[0]+row*normal[j][0],v[1]+row*normal[j][1],v[2]};
            mc_vertex(v,core,alpha*4.f*u*(1.f-u));
            mc_vertex(q,edge,0);
        }
        GXEnd();
    }
}

/* A high-pressure stream through the target. The helix winds around the
 * actual shot axis, then loses cohesion before the ground plume breaks. */
static void mc_snipe(f32 view[3][4],u8 *st,const f32 *b,f32 h,f32 radius,f32 frame)
{
    f32 points[MC_STEPS+1][3],p[3],v[3];
    f32 alpha=mc_smooth((frame-208.f)/7.f)*mc_smooth((254.f-frame)/11.f);
    f32 fx=SF(st,DX_W_EZ),fz=SF(st,DX_W_EZ+2);
    int arc,j;
    if (alpha<.01f) return;
    mc_begin(1);
    for (arc=0;arc<3;arc++) {
        for (j=0;j<=MC_STEPS;j++) {
            f32 t=(f32)j/MC_STEPS;
            f32 dist=radius*(t*3.3f-2.25f);
            f32 angle=t*12.f-frame*.43f+arc*3.14159f;
            f32 swirl=arc?radius*(.062f+.07f*t):0;
            p[0]=b[0]+dist*fx+fz*swirl*dx_cos(angle);
            p[1]=b[1]+.64f*h-.26f*dist+swirl*dx_sin(angle);
            p[2]=b[2]+dist*fz-fx*swirl*dx_cos(angle);
            dx_xform(view,p,points[j]);
            if (j==9 && !arc) {
                dx_xform(view,p,v);
                mc_glow(v,.34f*radius,0xd0faff,0x1695ff,alpha*.75f,1.f);
            }
        }
        mc_ribbon(points,radius*(arc?.031f:.066f),arc?0x37c5ff:0xa2faff,0x167bff,alpha*(arc?.80f:.96f));
    }
}

/* Fan, helix, and fracture paths have different travel, delay, and falloff.
 * Keep the centre open for the model and the pack's main contact effect. */
static void mc_impact(f32 view[3][4],u8 *st,const f32 *b,f32 h,f32 r,int elapsed,int beat,f32 fade)
{
    int style=SW(st,DX_W_ACCENT);
    u32 core=SW(st,DX_W_CORE), edge=SW(st,DX_W_EDGE);
    int fast=style==GM_BOLT || style==GM_SPLIT;
    f32 duration=fast?34.f:style==GM_LEAF || style==GM_EMBER?62.f:48.f;
    f32 age=(f32)elapsed/duration;
    f32 flash=mc_smooth((elapsed+3.f)/6.f)*mc_smooth((17.f-elapsed)/14.f);
    f32 life=mc_smooth((elapsed+1.f)/6.f)*mc_smooth(1.f-age)*fade;
    f32 foot[3]={b[0],b[1]+.12f,b[2]};
    f32 points[MC_STEPS+1][3],p[3],v[3];
    int i,j;
    if (elapsed < -3 || age >= 1.f || fade<=0.f) return;
    mc_begin(1);
    if (flash>.001f) {
        p[0]=b[0]; p[1]=b[1]+h*.48f; p[2]=b[2];
        dx_xform(view,p,v);
        mc_glow(v,r*.75f,core,edge,.44f*flash*fade,.78f);
    }
    if (age<=0.f) return;
    if (style==GM_JET || style==GM_WAVE || style==GM_VOID || style==GM_SPLIT) {
        const f32 ring=style==GM_VOID?1.f-mc_smooth(age):dx_sqrt(age);
        mc_ring(view,foot,r*(.20f+1.28f*ring),r*.062f,edge,.75f*life);
        if (style==GM_WAVE || style==GM_JET)
            mc_ring(view,foot,r*(.14f+1.04f*ring),r*.024f,core,.72f*life);
    }
    for (i=0;i<(style==GM_BOLT?5:3);i++) {
        const f32 t=dx_clamp01(age*1.22f-.065f*i);
        const f32 s=t*(2.f-t),start=i*2.399963f+beat*.72f;
        const f32 energy=mc_smooth(t*6.f)*mc_smooth(1.f-t)*fade;
        f32 width=.081f;
        if (energy<.01f) continue;
        for (j=0;j<=MC_STEPS;j++) {
            const f32 u=(f32)j/MC_STEPS, arch=4.f*u*(1.f-u);
            f32 a=start+.31f*u,d=(.17f+.97f*s)*u,y=.04f+.34f*arch;
            if (style==GM_BOLT) {
                const f32 kink=dx_sin(18.3f*j+3.1f*i+t*8.f)*arch;
                d=(.12f+1.12f*s)*u+.086f*kink;
                a+=.36f*kink;
                y=.12f+(1-u)*(.28f+.36f*(1-s))+.27f*kink;
                if (y<.025f)y=.025f;
                width=.047f;
            } else if (style==GM_SPLIT) {
                a=start+u*2.35f+t*1.26f;
                d=.13f+.78f*s+.13f*arch;
                y=.04f+(.40f+.52f*s)*((i+beat)%2?u:1-u);
                width=.122f;
            } else if (style==GM_JET || style==GM_CHIP) {
                d=.12f+u*(.27f+1.01f*s);
                y=.03f+(.23f+.22f*i)*arch*(1.f-t)+.48f*(1-s)*(1-u);
                width=style==GM_JET?.093f:.053f;
            } else {
                const int inward=style==GM_VOID;
                const f32 drift=inward?1.f-s:s;
                a=start+(inward?-1:1)*(u*2.4f+s*2.2f);
                d=.17f+drift*(.41f+.42f*u)+.22f*arch;
                y=.035f+(.15f+.41f*drift)*u;
                if (style==GM_EMBER) y+=.85f*drift*u*u;
                if (style==GM_STAR || style==GM_LEAF) y+=.55f*arch*s;
                if (style==GM_WAVE) { d+=.35f*s; y*=.45f; }
                width=style==GM_EMBER?.15f:.067f;
            }
            p[0]=b[0]+r*d*dx_cos(a);p[1]=b[1]+r*y;p[2]=b[2]+r*d*dx_sin(a);
            dx_xform(view,p,points[j]);
        }
        mc_ribbon(points,r*width,core,edge,energy*(fast?.90f:.65f));
    }
    /* Stagger individual fragments. Water and mineral fragments fall,
     * fire climbs, and leaves catch the updraft before tumbling down. */
    for (i=0;i<23;i++) {
        const f32 seed=dx_fmod1(i*.618034f+.37f*beat);
        const f32 t=age*(1.f+.29f*seed)-.034f*(i%5);
        const f32 a=2.399963f*i+.81f*beat+(style==GM_LEAF?2.4f:.31f)*t;
        const f32 d=(.31f+.98f*seed)*dx_sqrt(dx_clamp01(t));
        f32 y=.03f+(.18f+.19f*(i%4))*4.f*t*(1.f-t);
        f32 size=r*(.018f+.035f*seed),alpha;
        if (t<=0 || t>=1) continue;
        alpha=mc_smooth(t*7.f)*mc_smooth((1.f-t)*1.8f)*fade;
        if (style==GM_EMBER) y=(.43f+seed)*t+.28f*dx_sqrt(t);
        if (style==GM_LEAF) y+=.14f*t+.075f*dx_sin(t*11.f+i)*t;
        if (style==GM_VOID) y=.03f+(.22f+.58f*seed)*(1.f-t);
        p[0]=b[0]+r*d*dx_cos(a);p[1]=b[1]+r*y;p[2]=b[2]+r*d*dx_sin(a);
        dx_xform(view,p,v);
        if (v[2]>-4.f) continue;
        if (style==GM_CHIP || style==GM_LEAF) {
            f32 spin=t*(5.f+7.f*seed)+a;
            f32 x=size*dx_cos(spin),z=size*dx_sin(spin);
            f32 w=.18f+.47f*dx_sin(spin*1.5f);
            f32 q[3]={v[0]-x,v[1]-z,v[2]};
            GXBegin(0x80,7,4);
            mc_vertex(q,edge,.42f*alpha);
            q[0]=v[0]-w*z;q[1]=v[1]+w*x;
            mc_vertex(q,core,alpha);
            q[0]=v[0]+x;q[1]=v[1]+z;
            mc_vertex(q,core,.76f*alpha);
            q[0]=v[0]+w*z;q[1]=v[1]-w*x;
            mc_vertex(q,edge,.52f*alpha);
            GXEnd();
        } else if (style==GM_STAR) {
            mc_glow(v,size*2.4f,core,edge,alpha,.097f);
            mc_glow(v,size*.27f,core,edge,alpha,9.f);
        } else {
            mc_glow(v,size,core,edge,.86f*alpha,style==GM_JET?1.9f:1.38f);
        }
    }
}

static void mc_draw(u32 ri,u8 *st,DxRun *run,f32 view[3][4])
{
    u8 *key=dm_key(ri);
    f32 b[3],h,r,fade;
    int i;
    if (!key || SW(st,DX_W_MODE)!=3 || dx_max_script(st)) return;     /* (a file with the scripts' own effects has them all) */
    /* Fireball already has its own jet, explosion, and recoil debris. */
    if (dx_prefix(key,"gmax-fireball")) {
        mc_fire(view,st,(f32)run->frame,SW(dm_stage(ri),7));
        return;
    }
    if (!SW(st,DX_W_ACCENT) || SW(st,DX_W_CAM_ON)!=1) return;
    fade=mc_smooth(((f32)SW(st,DX_W_RELEASE)-(f32)run->frame)/12.f);
    if (fade<=0.f) return;
    h=SF(st,DX_W_THEIGHT);
    if (!(h>.01f && h<1000.f)) return;
    for (i=0;i<3;i++) b[i]=SF(st,DX_W_TFEET+i);
    r=h<13.f?10.f+h:23.f+.6f*(h-13.f);
    if (r>72.f) r=72.f;
    if (dx_prefix(key,"gmax-hydrosnipe")) mc_snipe(view,st,b,h,r,(f32)run->frame);
    for (i=0;i<4;i++) {
        int hit=(int)SW(st,DX_W_BEAT+i);
        if (!hit) break;
        mc_impact(view,st,b,h,r,(int)run->frame-hit,i,fade);
    }
}
