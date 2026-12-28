enum { MXP_MATERIAL=104, MXP_DRAW=160, MXP_TEXTURE=20, MXP_VERTEX=32,
       MXP_MAX_TEX=256, MXP_MAX_VERT=65535 };
static struct {
    const uint8_t *file;
    GLuint program, texture[MXP_MAX_TEX];
    GLint colors, mode, combine, extra;
    UmVertex *stream;
    unsigned capacity;
} mxp;

static void rb_max_particles_release(void) {
    if (mxp.program) glDeleteProgram(mxp.program);
    if (mxp.file) glDeleteTextures(MXP_MAX_TEX,mxp.texture);
    free(mxp.stream);
    memset(&mxp,0,sizeof mxp);
}

static int mxp_shader(void) {
    static const char *vs=
        "#version 330 core\n"
        "layout(location=0) in vec4 pos; layout(location=1) in vec4 color;\n"
        "layout(location=2) in vec2 t0; layout(location=3) in vec2 t1; layout(location=4) in vec2 t2;\n"
        "out vec4 vc; out vec2 uv0,uv1,uv2,screenCoord;\n"
        "void main(){gl_Position=pos;screenCoord=pos.xy/max(.001,pos.w);vc=color;uv0=t0;uv1=t1;uv2=t2;}\n";
    static const char *fs=
        "#version 330 core\n"
        "in vec4 vc; in vec2 uv0,uv1,uv2,screenCoord; out vec4 result;\n"
        "uniform sampler2D tex0,tex1,tex2; uniform vec4 colors[2],mode,combine,extra;\n"
        "float apply(float x,float y,float op){return (op==1.)?min(1.,x+y):x*y;}\n"
        "void main(){vec4 a=colors[0],b=colors[1];"
        "vec4 base=texture(tex0,uv0);"
        "if(extra.x==2.){vec3 sky=texture(tex1,uv1).rgb;"
        "float mask=texture(tex2,uv2).r;"
        "vec3 col=sky*base.r;float opacity=mask*a.a*vc.a;"
        "if(extra.z>0.){"
        "float light=smoothstep(.22,.91,base.r);"
        "col=col*vec3(1.13,1.05,1.16)+light*vec3(.13,.035,.086);"
        "opacity=1.-pow(1.-clamp(opacity,0.,1.),1.35);}"
        "result=vec4(col,opacity);return;}"
        // Thin out the foreground dust over the central silhouette.
        // The perimeter keeps the full arc of the impact.
        "vec2 q=(screenCoord+vec2(0.,.10))*vec2(1.38,.88);"
        "float outerFade=smoothstep(.02,.54,dot(q,q));"
        "if(extra.x==3.){"
        "vec3 c=base.rgb*vc.rgb;"
        "if(extra.z>0.){"
        "c=sqrt(max(c,vec3(0.)))*vec3(.82,.72,.78)+vec3(.10,.068,.08);"
        "result=vec4(c,(.30+.45*outerFade)*vc.a);return;}"
        "result=vec4(c,vc.a);return;}"
        "float rgb=base.r,alpha=(extra.y>0.)?base.g:base.r;"
        "if(combine.x>=0.){float t=texture(tex1,uv1).r;"
        "rgb=apply(rgb,t,combine.x);alpha=apply(alpha,t,combine.y);}"
        "if(combine.z>=0.){float t=texture(tex2,uv2).r;"
        "rgb=apply(rgb,t,combine.z);alpha=apply(alpha,t,combine.w);}"
        "vec3 c=a.rgb;"
        "if(mode.x==1.)c*=rgb;else if(mode.x==2.)c=mix(b.rgb,a.rgb,rgb);"
        "else if(mode.x==3.)c=c*rgb+b.rgb;"
        "if(mode.y==1. && a.a<=1.)alpha-=(1.-a.a)*2.;"
        "else if(mode.y==2.)alpha=rgb*a.a;"
        /* The smoke atlas uses alpha 0 as a dissolve threshold. */
        "else if(mode.y==4.)alpha=(alpha-a.a)*b.a;else alpha*=a.a;"
        "alpha*=vc.a;"
        // Preserve the position of each original 0.5 opacity contour,
        // but let the edge roll off on its way down to transparency.
        "float cut=(extra.z==2.||extra.z==3.)?.20:mode.w;"
        "if(alpha<=cut)discard;"
        "if(extra.z==2.){"
        // The landing sprites contain linear rock colours. Give them
        // the soft key and edge illumination of the adjacent dust.
        "vec3 stone=sqrt(max(c*mode.z*vc.rgb,vec3(0.)));"
        "stone+=vec3(.16,.09,.12)*(1.-.66*rgb);"
        "result=vec4(stone,(.12+.38*outerFade)*smoothstep(.20,.80,alpha));return;}"
        "if(extra.z==4.)alpha*=.22+.46*outerFade;"
        "vec3 lit=c*mode.z*vc.rgb;"
        "if(extra.w>0.){"
        "float peak=max(lit.r,max(lit.g,lit.b));"
        "vec3 hue=lit/(1.+max(0.,peak-.88));"
        "lit=mix(min(lit,vec3(1.)),hue,extra.w);}"
        "if(extra.z==3.){"
        // Let the wisps taper off around the ball instead of cutting holes
        // in the shell or hiding the hands behind opaque atlas fringes.
        "vec3 ember=lit+vec3(.14,.09,.15)*rgb*rgb;"
        "result=vec4(ember,.77*smoothstep(.20,.85,alpha));return;}"
        "result=vec4(clamp(lit,0.,1.),clamp(alpha,0.,1.));}\n";
    if (mxp.program) return 1;
    GLuint v=compile(GL_VERTEX_SHADER,vs),f=compile(GL_FRAGMENT_SHADER,fs);
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return 0;
    }
    GLuint id=glCreateProgram();
    glAttachShader(id,v);glAttachShader(id,f);
    glBindAttribLocation(id,0,"pos");
    glBindAttribLocation(id,1,"color");
    glBindAttribLocation(id,2,"t0");
    glBindAttribLocation(id,3,"t1");
    glBindAttribLocation(id,4,"t2");
    glBindFragDataLocation(id,0,"result");
    glLinkProgram(id);
    glDeleteShader(v);glDeleteShader(f);
    GLint ok=0;
    glGetProgramiv(id,GL_LINK_STATUS,&ok);
    if (!ok) {
        char log[512]={0};
        glGetProgramInfoLog(id,sizeof log,NULL,log);
        fprintf(stderr,"[Sword] Particle shader %s\n",log);
        glDeleteProgram(id);
        return 0;
    }
    mxp.program=id;
    glUseProgram(id);
    glUniform1i(glGetUniformLocation(id,"tex0"),0);
    glUniform1i(glGetUniformLocation(id,"tex1"),1);
    glUniform1i(glGetUniformLocation(id,"tex2"),2);
    mxp.colors=glGetUniformLocation(id,"colors");
    mxp.mode=glGetUniformLocation(id,"mode");
    mxp.combine=glGetUniformLocation(id,"combine");
    mxp.extra=glGetUniformLocation(id,"extra");
    return 1;
}

static int mxp_table(size_t length,size_t offset,size_t count,size_t stride) {
    return offset<=length && count<=(length-offset)/stride;
}

static int mxp_material(const uint8_t *file,size_t len,const uint8_t *m,int tick) {
    static const GLint wrap[3]={GL_MIRRORED_REPEAT,GL_REPEAT,GL_CLAMP_TO_EDGE};
    unsigned first=um32(m,4);
    if (!first || first>um32(file,28)) return 0;
    for (unsigned slot=0;slot<3;slot++) {
        unsigned idx=um32(m,4+slot*4);
        glActiveTexture(GL_TEXTURE0+slot);
        if (!idx) {
            glBindTexture(GL_TEXTURE_2D,mxp.texture[first-1]);
            continue;
        }
        if (idx>um32(file,28)) return 0;
        const uint8_t *t=file+um32(file,32)+(idx-1)*MXP_TEXTURE;
        const uint8_t *samp=m+44+4*slot;
        unsigned w=um16(t,0),h=um16(t,2),channels=um32(t,4);
        size_t at=um32(t,8);
        if (!w || !h || w>4096 || h>4096 || (channels!=1 && channels!=2 && channels!=4) ||
            !mxp_table(len,at,w*h,channels) || samp[0]>2 || samp[1]>2) return 0;
        GLuint *id=&mxp.texture[idx-1];
        if (!*id) {
            glGenTextures(1,id);
            glBindTexture(GL_TEXTURE_2D,*id);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            glTexImage2D(GL_TEXTURE_2D,0,channels==1?GL_R8:channels==2?GL_RG8:GL_RGBA8,w,h,0,
                         channels==1?GL_RED:channels==2?GL_RG:GL_RGBA,GL_UNSIGNED_BYTE,file+at);
            glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        } else glBindTexture(GL_TEXTURE_2D,*id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap[samp[0]]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap[samp[1]]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,samp[2]?GL_NEAREST:GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,samp[2]?GL_NEAREST:GL_LINEAR);
    }
    mxUniform4f(mxp.mode,m[28],m[29],umf(m,68),m[20]?umf(m,24):0.f);
    mxUniform4f(mxp.combine,um32(m,8)?m[30]:-1,m[33],um32(m,12)?m[31]:-1,m[34]);
    unsigned channels=um32(file,um32(file,32)+(first-1)*MXP_TEXTURE+4);
    const bool chips=grade && tick>=680 && !m[16] && !m[67] && !um32(m,0) && m[28]==2;
    const bool flare=grade && tick>=100 && tick<500 && !m[67] && m[28]==2 && umf(m,68)>1.f;
    const bool shellSmoke=flare && tick>=255 && tick<318 && m[64]==1 && m[29]==1;
    const bool plume=!m[16] && (shellSmoke || (flare && tick>=260 && ((!um32(m,0) && m[29]==1) || (m[64]==6 && m[29]==0))));
    const bool dust=grade && tick>=680 && !m[67] && m[16] && !m[22] &&
        ((m[28]==2 && m[29]==1 && !um32(m,0)) || (m[28]==3 && m[29]==4));
    const bool translucent=chips || plume || (grade && m[67]==3);
    mxUniform4f(mxp.extra,m[67],channels==2 && m[29]==4,chips?2.f:plume?3.f:dust?4.f:grade?1.f:0.f,flare?.54f:0.f);
    if (m[17] || m[67]==2) { glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL); }
    else glDisable(GL_DEPTH_TEST);
    glDepthMask(m[19] && m[67]!=2 && !translucent?GL_TRUE:GL_FALSE);
    if (m[16] || translucent) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA,m[22]==1?GL_ONE:GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
    } else glDisable(GL_BLEND);
    if (m[23] && um32(m,0) && m[67]!=2) {
        glEnable(GL_CULL_FACE);
        glCullFace(m[23]==2?GL_FRONT:GL_BACK);
    } else glDisable(GL_CULL_FACE);
    return 1;
}

static void mxp_instance(const uint8_t *d,const uint8_t *m,const uint8_t *mesh,
                         unsigned count,const float view[3][4],float charge) {
    static const float quad[6][4]={{-.5f,-.5f,0,1},{.5f,-.5f,1,1},{.5f,.5f,1,0},
                                    {-.5f,-.5f,0,1},{.5f,.5f,1,0},{-.5f,.5f,0,0}};
    float local[3][4],eye[3][4],colors[8],uv[3][6];
    for (int i=0;i<8;i++) colors[i]=umf(d,56+4*i);
    if (colors[3]<=0 && m[29]!=4) return;
    for (int j=0;j<3;j++) {
        for (int i=0;i<4;i++) local[j][i]=umf(d,8+16*j+4*i);
        for (int i=0;i<6;i++) uv[j][i]=umf(d,88+24*j+4*i);
    }
    static const float identity[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    if (m[67]==1) view=identity;
    const int directional=(!mesh && m[64]==5);
    const int billboard=m[64]==0 || m[64]==2 || directional;
    for (int i=0;i<3;i++) {
        const float *axis=view[i];
        for (int j=0;j<4;j++) {
            eye[i][j]=billboard && j!=3 ? local[i][j] :
                    axis[0]*local[0][j]+axis[1]*local[1][j]+axis[2]*local[2][j];
        }
        eye[i][3]+=axis[3];
    }
    if (directional) {
        float x=0.f,y=0.f;
        for (int i=0;i<3;i++) {
            x+=view[0][i]*local[i][2];
            y+=view[1][i]*local[i][2];
        }
        float r=sqrtf(x*x+y*y);
        if (r>1.e-9f) {
            x/=r;y/=r;
            for (int j=0;j<2;j++) {
                eye[0][j]=y*local[0][j]+x*local[1][j];
                eye[1][j]=y*local[1][j]-x*local[0][j];
            }
        }
    }
    float cx=umf(m,56),cy=umf(m,60);
    for (unsigned i=0;i<count;i++) {
        UmVertex *out=&mxp.stream[i];
        float x,y,z,u[2],v[2],p[3];
        if (mesh) {
            const uint8_t *src=mesh+i*MXP_VERTEX;
            x=umf(src,0);y=umf(src,4);z=umf(src,8);
            u[0]=umf(src,12);v[0]=umf(src,16);u[1]=umf(src,20);v[1]=umf(src,24);
            for (int j=0;j<4;j++) out->color[j]=src[28+j]*(1.f/255.f);
        } else {
            x=quad[i][0]-.5f*cx;y=quad[i][1]+.5f*cy;z=0;
            u[0]=u[1]=quad[i][2];v[0]=v[1]=quad[i][3];
            for (int j=0;j<4;j++) out->color[j]=1.f;
        }
        if(m[16] && !m[67]){
            if(m[28]==2)out->color[3]*=1.f-charge*(m[22]==1?.65f:.37f);
            else if(m[28]==3)out->color[3]*=1.f-.58f*charge;
        }
        for (int j=0;j<3;j++) {
            int k=m[47+4*j]==1;
            p[j]=eye[j][0]*x+eye[j][1]*y+eye[j][2]*z+eye[j][3];
            out->uv[j*2]=uv[j][0]*u[k]+uv[j][1]*v[k]+uv[j][2];
            out->uv[j*2+1]=uv[j][3]*u[k]+uv[j][4]*v[k]+uv[j][5];
        }
        um_clip(out->clip,p);
        if (m[67]==2) {
            // The vortex is a sky layer. XD has already drawn its opaque
            // actors. Keep the sky behind the giant at the stage backdrop,
            // retaining the original camera and perspective for its UVs.
            const float distance=fmaxf(100.f,-view[2][3]-view[2][1]*1145.f+560.f);
            if(!skyOver){
                const float z=proj[6]/(cm*distance)-proj[5];
                out->clip[2]=out->clip[3]*((2.f*vp[5]-1.f)+2.f*(vp[5]-vp[4])*z);
                continue;
            }
            // Laid over an arena with a ceiling, no Pokemon drawn yet: the
            // nearest of that backdrop, of its own place in the air, and of the
            // plane just under the ceiling and all that hangs from it. What
            // stands nearer still (a post before the giant) stays before it.
            // Each is linear in the picture as one over the distance.
            float close=fmaxf(1.f,out->clip[3]/distance);
            if(roofOver>0.f)close=fmaxf(close,(view[0][1]*p[0]+view[1][1]*p[1]+view[2][1]*p[2])/roofOver);
            const float z=proj[6]/cm*close-proj[5]*out->clip[3];
            out->clip[2]=out->clip[3]*(2.f*vp[5]-1.f)+2.f*(vp[5]-vp[4])*z;
        }
    }
    glUniform4fv(mxp.colors,2,colors);
    um_submit(mxp.stream,(int)count);
}

/* Frame is an absolute SESD VI tick. The caller supplies the same cm-space
 * camera and projection scalars as the ball, trainer and combatant. */
static void mxp_layer(const uint8_t *file,size_t len,int frame,const float view[3][4],int sky) {
    if (!file || !view || len<40 || frame<0 || memcmp(file,"MPTF",4) ||
        um32(file,4)!=1 || um32(file,8)!=len || um32(file,36)!=MXP_DRAW ||
        (unsigned)frame>=um32(file,12) || um32(file,28)>MXP_MAX_TEX ||
        !mxp_table(len,um32(file,16),um32(file,12),8) ||
        !mxp_table(len,um32(file,24),um32(file,20),MXP_MATERIAL) ||
        !mxp_table(len,um32(file,32),um32(file,28),MXP_TEXTURE)) return;
    const uint8_t *t=file+um32(file,16)+(size_t)frame*8;
    unsigned draws=um32(t,0);
    if (!draws || draws>4096 || !mxp_table(len,um32(t,4),draws,MXP_DRAW)) return;
    if (mxp.file!=file) {
        rb_max_particles_release();
        mxp.file=file;
    }
    if (!mxp_shader()) return;
    glUseProgram(mxp.program);
    glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    /* BFRES and GX use opposite front-face winding. */
    GLint winding;
    winding=GL_CCW;
    glFrontFace(GL_CW);
    // Two dense groups of sparks cross the hand. Taper their combined
    // opacity, leaving the ball release and the landing at full weight.
    const float tick=(float)(frame%1248);
    const float charge=grade && !sky ?
        fmaxf(0.f,fminf(1.f,fminf((tick-102.f)/15.f,(176.f-tick)/40.f))) +
        .46f*fmaxf(0.f,fminf(1.f,fminf((tick-207.f)/19.f,(261.f-tick)/19.f))) : 0.f;
    const uint8_t *last=NULL;
    for (unsigned i=0;i<draws;i++) {
        const uint8_t *d=file+um32(t,4)+i*MXP_DRAW;
        unsigned mat=um32(d,0);
        if (mat>=um32(file,20)) continue;
        const uint8_t *m=file+um32(file,24)+(size_t)mat*MXP_MATERIAL;
        if ((m[67]==2)!=sky) continue;
        size_t at=um32(m,0);
        const uint8_t *mesh=NULL;
        unsigned count=6;
        if (at) {
            if (!mxp_table(len,at,1,4)) continue;
            count=um32(file,at);
            if (!count || count>MXP_MAX_VERT || count%3 ||
                !mxp_table(len,at+4,count,MXP_VERTEX)) continue;
            mesh=file+at+4;
        }
        if (count>mxp.capacity) {
            UmVertex *more=(UmVertex*)realloc(mxp.stream,count*sizeof(UmVertex));
            if (!more) break;
            mxp.stream=more;mxp.capacity=count;
        }
        if (last!=m) {
            last=NULL;
            if (!mxp_material(file,len,m,frame%1248)) continue;
            last=m;
        }
        // The opening smoke has many coincident, red atlas quads.
        const bool sparks=grade && tick>=260 && tick<300 && !mesh && m[29]==1 && !m[64];
        mxp_instance(d,m,mesh,count,view,sparks?1.f:charge);
    }
    glActiveTexture(GL_TEXTURE0);
    glFrontFace((GLenum)winding);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
}

static void rb_max_storm(const uint8_t *file,size_t len,int frame,const float view[3][4]) {
    mxp_layer(file,len,frame,view,1);
}

static void rb_max_particles(const uint8_t *file,size_t len,int frame,const float view[3][4]) {
    mxp_layer(file,len,frame,view,0);
}
