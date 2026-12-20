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
static void mc_draw(u32 ri,u8 *st,DxRun *run,f32 view[3][4])
{
    u8 *key=dm_key(ri);
    if(!key || SW(st,DX_W_MODE)!=3 || !dx_prefix(key,"gmax-fireball"))return;
    mc_fire(view,st,(f32)run->frame,SW(dm_stage(ri),7));
}
