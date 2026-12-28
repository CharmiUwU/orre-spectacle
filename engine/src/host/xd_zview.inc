/* The 3DS uses a 400:240 top screen. Keep the original timeline, motion,
 * lighting tracks, hit cues and sound, adjusting only the named layers in
 * the validated, private copy of this cast for the 4:3 stage. */
static void zv_scale(gptr p, f32 scale)
{
    wrf32(p,rdf32(p)*scale);
}

/* Preserve TEV's animated RGB and multiply its final alpha by a fixed
 * GX fraction. A tinted shell should not write an opaque depth wall. */
static void zv_veil(gptr mat, u8 fraction)
{
    const u8 n=rd8(mat+8);
    if (!n || n>=13) return;
    u8 pass[16]={0xff,0,12,fraction, 15,15,15,0,0, 7,0,6,7,0,0,0};
    memcpy(G(mat+48+16*n),pass,sizeof pass);
    wr8(mat+8,n+1);
    if (!rd8(mat)) {
        wr8(mat,1); wr8(mat+1,4); wr8(mat+2,5);
        wr8(mat+3,0); wr8(mat+7,1);
        if (rd8(mat+5)>16) wr8(mat+5,16);
    }
}

/* The shadow arms are untextured, with white vertex weights selecting
 * the same violet from wrist to tip. Fade the roots towards the material's
 * animated black stop, keeping the grasp visible around smaller targets. */
static void zv_hand(gptr part)
{
    if (rd16(part+36)!=1) return;
    const gptr mat=part+rd32(part+52);
    if (rd8(mat+8)!=2 || rd8(mat+9)) return;
    wr8(mat+48+16+12,5); /* use raster alpha before the veil */
    zv_veil(mat,3);
    for (u32 j=0;j<rd16(part+38);j++) {
        const gptr batch=part+rd32(part+56)+16*j;
        gptr v=part+rd32(batch+8);
        for (u32 i=0;i<rd32(batch+4);i++,v+=40) {
            const f32 t=fminf(1,fmaxf(0,rdf32(v+4)/72));
            const f32 side=fminf(1,fmaxf(0,.5f+rdf32(v)*.13f));
            const u8 light=(u8)(70+145*t+40*side);
            for (int k=0;k<3;k++) wr8(v+12+k,light);
            wr8(v+15,(u8)(42+170*t*t));
        }
    }
}

/* The fire wake is two vertical strips and a flat glow. The strips'
 * bottom vertices were fully lit. Feather both edges using their actual
 * cross-sections before compositing over the stadium floor. */
static void zv_wake(gptr part)
{
    if (rd16(part+36)!=2 || rd16(part+38)!=3) return;
    const gptr strip=part+rd32(part+52);
    if (rd8(strip+8)!=7) return;
    zv_veil(strip,0);
    wr8(strip+48+7*16+11,5); /* the last factor is the vertex alpha */
    for (u32 j=0;j<3;j++) {
        const gptr batch=part+rd32(part+56)+16*j;
        gptr v=part+rd32(batch+8);
        for (u32 i=0;i<rd32(batch+4);i++,v+=40) {
            const f32 x=rdf32(v), y=rdf32(v+4), z=rdf32(v+8);
            if (!rd16(batch)) {
                const f32 edge=fminf(y/10,(19-y)/8);
                const f32 tip=fminf((z-.1f)/17,(150-z)/19);
                wr8(v+15,(u8)(122*fminf(1,fmaxf(0,fminf(edge,tip)))));
            } else {
                const f32 tip=fminf(z/66,(359-z)/60);
                wr8(v+15,fabsf(x)<1 ? (u8)(105*fminf(1,fmaxf(0,tip))) : 0);
            }
        }
    }
}

/* Inferno Overdrive's incoming shell and tails cross the floor. Their
 * vertical axes stay fixed through expansion. The floor reaches -33.56
 * in bind space. Interpolate height first and fade only between -32 and
 * -16 so long triangles stay bright right up to their contact region. */
static void zv_fire_arrival(gptr part)
{
    if (rd16(part+32)!=161 || rd16(part+34)!=9 ||
        rd16(part+36)!=2 || rd16(part+38)!=3) return;
    for (u32 j=0;j<3;j++) {
        const gptr batch=part+rd32(part+56)+16*j;
        if (rd16(batch)!=(j==0) || rd16(batch+2)!=3+j ||
            rd32(batch+4)!=(j ? 384u : 528u)) return;
    }
    const gptr mats=part+rd32(part+52);
    for (u32 j=0;j<2;j++) {
        const gptr mat=mats+256*j;
        if (rd8(mat+8)!=4+j || rd8(mat+48+16*(1+j)+11)!=5) return;
    }
    /* Both materials originally multiply by white vertex alpha. Defer
     * that multiply until the last TEV stage. Use A0 as scratch for
     * clamp(16 * (raster alpha - 0.5)) and preserve all animated RGB. */
    static const u8 fade[3][16]={
        {0xff,0,12,0, 15,15,15,0,0, 7,7,7,5,52,0,0},
        {0xff,0,12,0, 15,15,15,0,0, 7,7,7,1,48,0,0},
        {0xff,0,12,0, 15,15,15,0,0, 7,0,1,7, 0,0,0}
    };
    for (u32 j=0;j<2;j++) {
        const gptr mat=mats+256*j;
        const gptr pass=mat+48+16*(1+j);
        wr8(pass+10,7); wr8(pass+11,7); wr8(pass+12,0);
        memcpy(G(mat+48+16*(4+j)),fade,sizeof fade);
        wr8(mat+8,7+j);
    }
    for (u32 j=0;j<3;j++) {
        const gptr batch=part+rd32(part+56)+16*j;
        const gptr up=part+rd32(part+48)+48*rd16(batch+2)+16;
        const f32 x=rdf32(up), y=rdf32(up+4), z=rdf32(up+8);
        const f32 len=sqrtf(x*x+y*y+z*z);
        if (!(len>.001f)) continue;
        gptr v=part+rd32(batch+8);
        for (u32 i=0;i<rd32(batch+4);i++,v+=40) {
            const f32 h=(x*rdf32(v)+y*rdf32(v+4)+z*rdf32(v+8))/len;
            wr8(v+15,(u8)fminf(255,fmaxf(0,h+160.5f)));
        }
    }
}

/* Acid Downpour. Each band is driven by a scale and a height. A rigid
 * batch gives all three corners of a triangle the same joint, tearing
 * the five seams as adjacent bands rise. Keep the 320 displaced corners
 * in bind space and evaluate them under their own joint at each tick. */
static struct {
    gptr bones;
    struct { gptr v; f32 xyz[3]; u8 from,to; } seam[320];
} zv_wave;

static void zv_bind_wave(gptr part)
{
    if (rd16(part+32)!=181 || rd16(part+34)!=13 || rd16(part+38)!=6) return;
    static const f32 edge[5]={1.20f,3.25f,5.29f,7.34f,9.39f};
    const gptr batches=part+rd32(part+56);
    u32 n=0;
    for (u32 i=0;i<6;i++) {
        const gptr batch=batches+16*i;
        const u32 count=rd32(batch+4);
        if (rd16(batch+2)!=3+i || count!=(i==0 ? 480u : i==5 ? 288u : 960u)) return;
        gptr v=part+rd32(batch+8);
        for (u32 j=0;j<count;j++,v+=40) {
            const f32 x=rdf32(v), z=rdf32(v+8), r2=x*x+z*z;
            u32 owner=0;
            while (owner<5 && r2>edge[owner]*edge[owner]) owner++;
            if (owner==i) continue;
            if (n>=320 || (owner+1!=i && i+1!=owner)) return;
            zv_wave.seam[n].v=v;
            zv_wave.seam[n].from=(u8)i;
            zv_wave.seam[n].to=(u8)owner;
            for (u32 a=0;a<3;a++) zv_wave.seam[n].xyz[a]=rdf32(v+4*a);
            n++;
        }
    }
    if (n==320) zv_wave.bones=part+rd32(part+48)+3*48;
}

static void zv_skin_wave(u32 frame)
{
    if (!zv_wave.bones || frame<204 || frame>343) return;
    const gptr pose=zv_wave.bones+(frame-204)*13*48;
    /* Matrices 3..8 are diagonal, with translation only along Y.
     * Undo the batch transform after applying the corner's original pose. */
    for (u32 i=0;i<320;i++) {
        const gptr base=pose+48*zv_wave.seam[i].from;
        const gptr joint=pose+48*zv_wave.seam[i].to;
        for (u32 a=0;a<3;a++) {
            const f32 scale=rdf32(base+20*a);
            if (fabsf(scale)<.001f) continue;
            f32 p=zv_wave.seam[i].xyz[a]*rdf32(joint+20*a);
            if (a==1) p+=rdf32(joint+28)-rdf32(base+28);
            wrf32(zv_wave.seam[i].v+4*a,p/scale);
        }
    }
}

static void zv_mesh(gptr p, u32 pair)
{
    const gptr t=p+rd32(p+rd32(p+28)+12);
    for (u32 j=0;j<rd32(p+8);j++) {
        const gptr part=p+rd32(p+rd32(p+12)+4*j);
        const char* name=(const char*)G(part);
        const int smoke=pair==628 && !strncmp(name,"ez_0_04_c01_at_startsmoke01",32);
        const int dragon=pair==652 && !strncmp(name,"ez_0_16_c04_bullet02",32);
        const int mist=pair==636 && !strncmp(name,"ez_0_08_yodomi",32);
        const int dome=pair==636 && (!strncmp(name,"ez_0_08_dorm",32) || !strncmp(name,"ez_0_08_last_dorm",32));
        const int hand=pair==636 && !strncmp(name,"ez_0_08_handM",32);
        const int floor=pair==640 && !strncmp(name,"ez_0_10_zimen_fireM",32);
        if (pair==628 && !strncmp(name,"ez_0_04_c02_bg_poisonwave01",32)) zv_bind_wave(part);
        if (hand) zv_hand(part);
        if (floor) zv_wake(part);
        if (pair==640 && !strncmp(name,"ez_0_10_ball3_M",32)) zv_fire_arrival(part);
        /* The rolling landscape draws before the dragon. Its near rim
         * crosses the upper wings, so keep its color without blocking
         * the projectile's own depth test or self-occlusion. */
        if (pair==652 && !strncmp(name,"ez_0_16_c00_ground_roll01",32) && rd16(part+36)==1)
            wr8(part+rd32(part+52)+3,0);
        if (smoke || mist || dome) {
            for (u32 k=0;k<rd16(part+36);k++) {
                gptr mat=part+rd32(part+52)+256*k;
                /* Thin the large sheets, keeping their edges and original
                 * alpha texture. */
                zv_veil(mat,mist ? 6 : dome ? 5 : 3);
            }
        }
        if (!smoke && !dragon && !mist && !hand) continue;
        for (u32 i=0;i<rd16(t);i++) {
            const gptr obj=p+rd32(t+4)+32*i;
            if (rd16(obj)!=j) continue;
            for (u32 k=0;k<rd16(obj+28);k++) {
                const gptr key=p+rd32(obj+24)+24*k;
                if (rd8(key+4)!=1) continue;
                if (hand) {
                    for (int a=0;a<3;a++) zv_scale(key+8+4*a,.68f);
                } else if (dragon) {
                    /* Maintain a readable silhouette from launch to dive.
                     * Preserve the original animated locator and banking. */
                    const f32 size=rd16(key)==232 ? .052f : .115f;
                    for (int a=0;a<3;a++) wrf32(key+8+4*a,size);
                } else zv_scale(key+12,smoke ? .36f : .52f);
            }
        }
    }
}

/* The coloured arc under the sphere turns edge-on in the low shot.
 * Ease down only its animated alpha during that crossing. Preserve the
 * three scrolling masks, spray, ball and light on the ground. */
static void zv_signature_light(gptr p, u32 id)
{
    for (u32 j=0;j<rd32(p+8);j++) {
        const gptr part=p+rd32(p+rd32(p+12)+4*j);
        const char *name=(const char *)G(part);
        if (id==695 && !strncmp(name,"ez_2_fuku_c03_at_fol03",32) &&
            rd16(part+32)==91 && rd16(part+34)==5 && rd16(part+36)==2 && rd16(part+38)==2) {
            const gptr mats=part+rd32(part+52), batches=part+rd32(part+56);
            if (rd8(mats+8)!=6 || rd8(mats+264)!=8 || rd16(batches)!=1 ||
                rd16(batches+16)!=0 || rd32(batches+4)!=384 || rd32(batches+20)!=528) return;
            /* The crossing streaks and enclosing wake have solid vertex
             * alpha. Use their black-to-gold ramps as coverage. Feather
             * the wake at its upper and lower rims in the side shot. */
            for (int j=0;j<2;j++) {
                const gptr batch=batches+16*j, mat=mats+256*rd16(batch);
                const int n=rd8(mat+8);
                zv_veil(mat,0);
                wr8(mat+48+16*n+11,5);
                gptr v=part+rd32(batch+8);
                for (u32 i=0;i<rd32(batch+4);i++,v+=40) {
                    f32 gain=.46f;
                    if (j) {
                        const f32 x=rdf32(v), y=rdf32(v+4);
                        const f32 face=x*x/(1.f+x*x+y*y);
                        gain=.21f*face*face;
                    }
                    wr8(v+15,(u8)(rd8(v+12)*gain+.5f));
                }
            }
            return;
        }
        if (id==697 && !strncmp(name,"ez_2_ashi_ball",32) &&
            rd16(part+32)==1201 && rd16(part+36)==5 && rd16(part+38)==5) {
            const gptr mat=part+rd32(part+52)+4*256;
            if (rd8(mat+8)!=5 || rd8(mat+9)!=3 || rd8(mat+20)!=0 ||
                rd16(mat+40)!=31 || rd32(mat+28)!=96) return;
            /* aurora_MT starts at tick 600. The wide shot begins near
             * tick 940. Keep the original full intensity either side. */
            const gptr frames=part+rd32(mat+24);
            for (int f=320;f<452;f++) {
                const f32 t=fminf(1.f,fminf((f-320)/16.f,(452-f)/22.f));
                const gptr a=frames+96*f+3;
                wr8(a,(u8)(rd8(a)*(1.f-.92f*t*t*(3.f-2.f*t))+.5f));
            }
            return;
        }
        if (id==699 && !strncmp(name,"ez_2_mv17_point_Z",32) &&
            rd16(part+36)==4 && rd16(part+38)==10 && rd32(p+16)>18) {
            const gptr mat=part+rd32(part+52)+3*256;
            const gptr batch=part+rd32(part+56)+9*16;
            if (rd8(mat+8)!=7 || rd8(mat+9)!=1 || rd16(mat+32)!=18 ||
                rd16(batch)!=3 || rd32(batch+4)!=6) return;
            /* Only Zmark_MT samples this texture. Extend the uniform
             * blue border past the frame. Matching the geometry and UV
             * expansions leaves the green emblem and its motion intact. */
            const gptr tex=p+rd32(p+20)+18*16;
            wr8(tex+8,0);
            wr8(tex+9,0);
            gptr v=part+rd32(batch+8);
            for (u32 a=0;a<6;a++,v+=40) {
                for (int k=0;k<2;k++) {
                    zv_scale(v+4*k,1.85f);
                    const gptr uv=v+16+4*k;
                    wrf32(uv,.5f+1.85f*(rdf32(uv)-.5f));
                }
            }
            return;
        }
    }
}

static void zv_prepare(gptr p, u32 id, int dance)
{
    const u32 pair=id&~1u;
    if (dance) {
        /* At the emblem cue these lenses see beyond the 400 x 240
         * backing. Each resource's first emitter is the matte only. */
        if (id!=698 && id!=700 && id!=719 && id!=728 && (id<723 || id>726)) return;
    } else if (zfx.tall[0]>0) {
        /* (a row as Ultra Sun plays it needs none of this, but the wave whose corners have joints of their own) */
        if (pair!=628) return;
        zv_wave.bones=0;
        for (u32 j=0;j<rd32(p+8);j++) {
            const gptr part=p+rd32(p+rd32(p+12)+4*j);
            if (!strncmp((const char*)G(part),"ez_0_04_c02_bg_poisonwave01",32)) zv_bind_wave(part);
        }
        return;
    } else {
        if (id==695) zv_signature_light(p,id);
        if (id==697 || id==699) { zv_signature_light(p,id); return; }
        if (pair==628) zv_wave.bones=0;
        if (pair==628 || pair==636 || pair==640 || pair==652) zv_mesh(p,pair);
        if (pair!=640 && pair!=644 && pair!=646 && pair!=650 && id!=702 && id!=695) return;
    }
    if (!rd32(p+52)) return;
    const gptr q=p+rd32(p+52);
    for (u32 i=0;i<rd32(q+8);i++) {
        const gptr set=q+rd32(q+12)+64*i;
        const u32 res=rd32(set);
        for (u32 j=0;j<rd16(set+6);j++) {
            const gptr e=q+rd32(q+20)+1024*(rd16(set+4)+j);
            if (dance) {
                /* Overscan the flat backing only. The Z and glints keep
                 * their original dimensions, position and opacity. */
                if (!j && (res==4014 || res==4246 || res==4171 || res==4125 || res==4193) &&
                    rdf32(e+0x100)==400 && rdf32(e+0x104)==240) {
                    zv_scale(e+0x100,3); zv_scale(e+0x104,3);
                }
            } else if (id==695 && res==4076 && rd16(set+6)==14) {
                /* Atlas 12 has solid IA8 alpha. Adding it makes every
                 * smoke quad opaque. Retain the first atlas's coverage
                 * and let the colour animation run on both textures. */
                if ((j==3 || j==4 || j==8 || j==9) && rd16(e+42)==55 && rd16(e+44)==12) {
                    wr8(e+0x3e0,0);
                    wr8(e+0x25,1);
                    zv_scale(e+0x1e0,.62f);
                }
                /* A mirrored quadrant ends at peak brightness on the
                 * floor. Reflect it below the root, tapering both ends. */
                if ((j==10 || j==11) && rd16(e+42)==9 && rd16(e+44)==28 &&
                    rdf32(e+0x24c)==1 && rdf32(e+0x238)==.5f) {
                    wrf32(e+0x24c,2);
                    wrf32(e+0x238,0);
                    wr8(e+0x25,1);
                    zv_scale(e+0x1e0,.33f);
                }
            } else if (id==702 && res==4049 && !j && rd16(set+6)==10) {
                /* Extreme Evoboost's reveal uses a 360 x 216 matte at
                 * depth 5. Cover the 77-degree shot without resizing
                 * the other nine emitters or changing the fade. */
                if (rdf32(e+0x100)==360 && fabsf(rdf32(e+0x104)-216)<.001f) {
                    zv_scale(e+0x100,2); zv_scale(e+0x104,2);
                }
            } else if (pair==640 && rd8(e+0x24)==1 &&
                       ((res==3765 && j==8 && !strncmp((const char*)G(e),"ring_add_slash",32)) ||
                        (res==3764 && j==1 && !strncmp((const char*)G(e),"glow1",32)))) {
                /* Inferno Overdrive. The tilted arcs and launch pulse
                 * cross the floor under the caster. Composite those
                 * additive lights through the cut and allow for the
                 * extra coverage. Keep the ground ring depth tested. */
                wr8(e+0x25,1);
                zv_scale(e+0x1e0,.66f);
            } else if (pair==640 && res==3760) {
                /* The traveling flame is in front of the floor. Keep its
                 * soft lower edge out of the arena depth cut. */
                if (j<4) wr8(e+0x25,1);
                zv_scale(e+0x1e0,j==2 ? .62f : .78f);
            } else if (pair==650 && res==3826 && (j==0 || j==2 || j==5)) {
                /* A mirrored quadrant occupies one cell. Advancing its
                 * stale eight-cell list puts the bright center at the
                 * outer edge. Only the separate noise atlas advances. */
                if (rd8(e+0x240)==1 && rd8(e+0x241)==1 && rd8(e+0x243)==8)
                    wr8(e+0x242,0);
                /* The ice ring's two IA8 sheets store coverage in intensity. */
                if (j==2) wr8(e+0x28,rd8(e+0x28)|2);
            } else if (pair==644 && res==3780 && (j==0 || j==5 || j==6)) {
                wr8(e+0x3e0,1);
            } else if (pair==644 && res==3781 && j<2) {
                /* These camera-facing smoke puffs were centred low enough
                 * to cut through the meadow. Anchor the lower edge and
                 * keep the foreground wisps within the beam footprint. */
                wrf32(e+0x238,.49f);
                zv_scale(e+0x58,.38f);
                zv_scale(e+0x100,.67f);
                zv_scale(e+0x104,.67f);
                zv_scale(e+0x1e0,.32f);
            } else if (pair==644 && res==3781) {
                /* The ground light has a radial mask and a noise texture.
                 * Multiply them instead of adding a solid white plane. */
                if (j==3 || j==5) wr8(e+0x3e0,1);
                if (j==3 || j==5 || j==8) zv_scale(e+0x1e0,.42f);
            } else if (pair==646) {
                /* Keep the thin bolts; limit the overlapping aureoles. */
                if ((res==3794 && (j==1 || j==7 || j==8)) ||
                    (res==3795 && (j==0 || j==1 || j==3))) zv_scale(e+0x1e0,.32f);
                if (res==3796) {
                    /* At +93 the long charge sprites crossed the lens at
                     * over five screen widths. Keep their arc and speed. */
                    zv_scale(e+0x100,j<3 ? .26f : .60f);
                    zv_scale(e+0x104,j<3 ? .35f : .64f);
                    zv_scale(e+0x1e0,j<3 ? .42f : .65f);
                }
                if (res==3797) zv_scale(e+0x1e0,.38f);
                if (res==3804) {
                    /* View-facing sparks cannot intersect a near-horizontal
                     * floor correctly when the camera cuts to overhead. */
                    if (j!=9) wr8(e+0x25,1);
                    zv_scale(e+0x1e0,!j ? .24f : .66f);
                }
                /* Both hit sets overlap at +424. The second set of rays
                 * was still cut in half by the stadium floor. Keep the
                 * airborne sparks and horizontal ground ring unchanged. */
                if (res==3805 && j<7) {
                    wr8(e+0x25,1);
                    if (!j || j==4) zv_scale(e+0x1e0,.62f);
                }
                if (res==3808 && j>=1 && j<=4) {
                    /* Anchor the downward bolt at contact. The long axis
                     * previously extended several screens below the floor,
                     * where the depth test chopped off the entire flash. */
                    wr8(e+0x25,1);
                    wrf32(e+0x238,.40f);
                    zv_scale(e+0x100,.63f);
                    zv_scale(e+0x104,j==4 ? .32f : .18f);
                    zv_scale(e+0x1e0,j<=2 ? .85f : .56f);
                }
                if (res==3806 && !j) zv_scale(e+0x1e0,.48f);
            }
        }
    }
}

/* Smooth the approach and hand the camera back on the authored cut. */
static f32 zv_ease(f32 x)
{
    x=fminf(1,fmaxf(0,x));
    return x*x*(3-2*x);
}
static void zv_shot(f32* eye, f32* at, f32* fov, int* cut)
{
    const u32 pair=zfx.id&~1u;
    const f32 f=zfx.frame, u=zfx.unit;
    if (pair==628 && f>=192 && f<376) {
        if (!zfx.dance) zv_skin_wave(zfx.frame);
        const f32 t=zv_ease((f-192)/36)*zv_ease((376-f)/72);
        eye[1]+=172*u*t;
        at[1]+=48*u*t;
    } else if (pair==636 && f>=316 && f<450) {
        const f32 t=zv_ease((f-316)/58);
        eye[1]+=115*u*t;
        for (int i=0;i<3;i++) at[i]+=(zfx.home[2][i]+(i==1?78*u:0)-at[i])*t;
        *fov-=5*t;
    } else if (pair==636 && f>=450 && f<584) {
        /* The source camera cuts back to the caster, but the dome and
         * impact remain on the target. Follow them through the release. */
        const f32 t=zv_ease((f-450)/100);
        const f32 x=134+162*t, z=369+174*t;
        const f32* a=zfx.forward;
        at[0]=zfx.home[2][0]-u*a[2]*(7+27*t);
        at[1]=zfx.home[2][1]+u*(70+23*t);
        at[2]=zfx.home[2][2]+u*a[0]*(7+27*t);
        eye[0]=at[0]+u*(x*a[2]+z*a[0]);
        eye[1]=at[1]+u*(74-36*t);
        eye[2]=at[2]+u*(z*a[2]-x*a[0]);
        *fov=39+25*t;
        *cut|=f==450;
    } else if (pair==644 && f>=100 && f<270) {
        eye[1]+=72*u*zv_ease((f-100)/68);
    } else if (pair==646 && f>=70 && f<222) {
        /* Maintain separation from the eye through the charge orbit. */
        const f32 gain=.40f*zv_ease((222-f)/40);
        for (int i=0;i<3;i++) eye[i]+=(eye[i]-at[i])*gain;
    } else if (pair==652 && f>=230 && f<358) {
        *fov=51;
    }
}
