typedef struct {
    uint32_t nframes,nverts,nidx,nparts,ntex;
    float unit,lo[3],hi[3];
    uint32_t size,pad[3];
} UmRig;
typedef struct {
    const UmRig *rig;
    const uint32_t *parts,*idx;
    const uint8_t *uv;
    const int16_t *poses;
    GLuint tex[256];
} UmActor;
static int um_rig(UmActor *a,const uint8_t *p,size_t n){
    if(n<64 || sizeof(UmRig)!=64)return 0;
    const UmRig *r=(const UmRig*)p;
    if(!r->nframes || r->nframes>1492 || !r->nverts || r->nverts>500000 ||
       r->ntex>256 || r->nparts>4000 || r->nidx>2000000 || r->size>n || r->size<64 ||
       64UL+16*r->nparts+4*r->nidx+(12UL+12*r->nframes)*r->nverts>r->size)return 0;
    a->rig=r;a->parts=(const uint32_t*)(p+64);a->idx=a->parts+4*r->nparts;
    a->uv=(const uint8_t*)(a->idx+r->nidx);a->poses=(const int16_t*)(a->uv+12*r->nverts);
    for(unsigned i=0;i<r->nparts;i++){
        const uint32_t *part=a->parts+4*i;
        if((size_t)part[0]+part[1]>r->nidx || part[2]>=r->ntex)return 0;
    }
    for(unsigned j=0;j<r->nidx;j++)if(a->idx[j]>=r->nverts)return 0;
    const uint8_t *tex=(const uint8_t*)(a->poses+6*r->nframes*r->nverts);
    const GLint wrap[]={GL_CLAMP_TO_EDGE,GL_REPEAT,GL_MIRRORED_REPEAT};
    glActiveTexture(GL_TEXTURE0);
    for(unsigned i=0;i<r->ntex;i++){
        if((size_t)(tex-p)+16>r->size)return 0;
        const uint32_t *h=(const uint32_t*)tex;
        if(!h[0] || !h[1] || h[0]>8192 || h[1]>8192 || h[2]>2 || h[3]>2)return 0;
        size_t bytes=4UL*h[0]*h[1];
        if(tex-p+16+bytes>r->size)return 0;
        glGenTextures(1,&a->tex[i]);glBindTexture(GL_TEXTURE_2D,a->tex[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap[h[2]]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap[h[3]]);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,h[0],h[1],0,GL_RGBA,GL_UNSIGNED_BYTE,tex+16);
        tex+=bytes+16;
    }
    return 1;
}
enum { MXS_FRAMES=495, MXS_COLS=8 };
typedef struct {
    uint32_t magic,version,frames,cols;
    float controls[MXS_FRAMES][MXS_COLS][4];
} MxShellKeys;

static GLuint mx_shell_shader(void) {
    static GLuint id;
    static int tried;
    if(tried)return id;
    tried=1;
    static const char *vs=
        "#version 330 core\n"
        "layout(location=0) in vec4 pos;layout(location=1) in vec4 normal;\n"
        "layout(location=2) in vec2 uv0;layout(location=3) in vec2 xy;layout(location=4) in vec2 zl;\n"
        "out vec3 N,E;out vec2 uv;out float light,ao;\n"
        "void main(){gl_Position=pos;N=normal.xyz;ao=normal.w;"
        "E=-vec3(xy,zl.x);light=zl.y;uv=uv0;}\n";
    static const char *fs=
        "#version 330 core\n"
        "in vec3 N,E;in vec2 uv;in float light,ao;out vec4 result;\n"
        "uniform sampler2D col,maskMap,gloss,environment,lightTable;\n"
        "uniform vec4 keys[8];uniform int outer,softLight;\n"
        "vec3 linearRGB(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),"
        "step(vec3(.04045),c));}\n"
        "vec3 srgb(vec3 c){c=clamp(c,0.,1.);return mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,"
        "step(vec3(.0031308),c));}\n"
        "void main(){"
        "vec4 raw=texture(col,uv);"
        "vec3 n=normalize(N),v=normalize(E);"
        "vec3 c=linearRGB(raw.rgb);"
        "vec2 lut=texture(lightTable,vec2(.5-.5*light,(keys[7].y+.5)/8.)).rg;"
        "vec3 diffuse=mix(vec3(1.),keys[5].rgb,lut.r)*keys[7].w;"
        "if(outer==1){"
        "vec3 mask=texture(maskMap,uv).rgb;"
        "vec3 dye=vec3(mask.r)+mask.g*keys[0].rgb+mask.b*keys[1].rgb;"
        "c*=dye*keys[2].rgb*diffuse;"
        "float facing=clamp(dot(n,v),0.,1.);"
        "float edge=pow(1.-facing,keys[6].x);"
        "vec3 rim=mix(keys[3].rgb,keys[4].rgb,lut.r)*keys[7].x;"
        "c+=rim*min(1.,edge*keys[6].y);"
        "vec3 reflected=reflect(-v,n);"
        "vec2 sphere=reflected.xy*vec2(.5,-.5)/sqrt(max(.001,2.*(1.+reflected.z)))+.5;"
        "vec3 shine=linearRGB(texture(environment,sphere).rgb);"
        "float gl=texture(gloss,uv).r;"
        "vec3 halfLight=normalize(v+normalize(vec3(-.32,.71,.62)));"
        "float spec=pow(max(0.,dot(n,halfLight)),keys[6].z)*keys[6].w;"
        "c+=gl*(shine*keys[7].z+vec3(spec));"
        "}else{c*=diffuse;}"
        "if(softLight!=0){"
        "float peak=max(c.r,max(c.g,c.b));"
        "float exposure=1./(1.+.34*max(0.,peak-.72));"
        "c*=exposure;}"
        "result=vec4(srgb(c*ao),raw.a);}\n";
    GLuint vertex=compile(GL_VERTEX_SHADER,vs),fragment=compile(GL_FRAGMENT_SHADER,fs);
    if(!vertex || !fragment) {
        if(vertex)glDeleteShader(vertex);
        if(fragment)glDeleteShader(fragment);
        return 0;
    }
    id=glCreateProgram();
    glAttachShader(id,vertex);glAttachShader(id,fragment);

    glBindAttribLocation(id,0,"pos");
    glBindAttribLocation(id,1,"normal");
    glBindAttribLocation(id,2,"uv0");
    glBindAttribLocation(id,3,"xy");
    glBindAttribLocation(id,4,"zl");
    glBindFragDataLocation(id,0,"result");
    glLinkProgram(id);
    glDeleteShader(vertex);glDeleteShader(fragment);
    GLint ok=0;
    glGetProgramiv(id,GL_LINK_STATUS,&ok);
    if(!ok) {
        char log[1024]={0};
        glGetProgramInfoLog(id,sizeof log,NULL,log);
        fprintf(stderr,"[Sword] Max Ball material %s\n",log);
        glDeleteProgram(id);id=0;
        return 0;
    }
    glUseProgram(id);
    const char *names[]={"col","maskMap","gloss","environment","lightTable"};
    for(int j=0;j<5;j++)glUniform1i(glGetUniformLocation(id,names[j]),j);
    return id;
}

static void mx_plain(const UmScene *,const UmActor *,int);
static void mx_shell_draw(const UmScene *s,const UmActor *a,int sample,unsigned tick) {
    const UmRig *r=a->rig;
    if(!r || (unsigned)sample>=r->nframes || tick>=MXS_FRAMES)return;
    const MxShellKeys *k=NULL;
    if(r->ntex==6 && r->size>=sizeof(MxShellKeys))
        k=(const MxShellKeys*)((const uint8_t*)r+r->size-sizeof(MxShellKeys));
    if(!k || memcmp(k,"RMSH",4) || k->version!=1 ||
       k->frames!=MXS_FRAMES || k->cols!=MXS_COLS || !mx_shell_shader()) {
        mx_plain(s,a,sample);
        return;
    }
    GLuint id=mx_shell_shader();
    UmVertex *stream=(UmVertex*)malloc(sizeof(UmVertex)*(r->nverts+r->nidx));
    if(!stream)return;
    /* Tex0 in the rig is the combined albedo for the standard actor path.
     * This path reads the uncolored original, then the four auxiliary maps. */
    glUseProgram(id);
    glUniform4fv(glGetUniformLocation(id,"keys"),MXS_COLS,&k->controls[tick][0][0]);
    glUniform1i(glGetUniformLocation(id,"softLight"),grade?1:0);
    for(int unit=0;unit<5;unit++) {
        glActiveTexture(GL_TEXTURE0+unit);
        glBindTexture(GL_TEXTURE_2D,a->tex[unit+1]);
    }
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
    /* The unfolding plates have coincident outer and reverse-wound inner
     * surfaces. Drawing both sides would cover the pink skin with its lining. */
    GLint winding;
    winding=GL_CCW;
    glEnable(GL_CULL_FACE);glFrontFace(GL_CW);glCullFace(GL_BACK);
    glEnable(GL_BLEND);glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
    const int16_t *pose=a->poses+(size_t)6*sample*r->nverts;
    for(unsigned i=0;i<r->nverts;i++){
        const int16_t *p=pose+6*i;
        const uint8_t *attr=a->uv+12*i;
        UmVertex *out=stream+i;
        float *eye=out->uv+2;
        memcpy(out->uv,attr,8);
        for(int axis=0;axis<3;axis++) {
            const float *m=s->view[axis];
            eye[axis]=m[3]+r->unit*(m[0]*p[0]+m[1]*p[1]+m[2]*p[2]);
            out->color[axis]=(m[0]*p[3]+m[1]*p[4]+m[2]*p[5])/32767.f;
        }
        um_clip(out->clip,eye);
        /* The upper/lower net primitives land on these same surfaces at 280.
         * RACT rounds positions to signed 16-bit while VFXB keeps floats.
         * Leave one quantization step in depth for those coplanar overlays,
         * using um_clip's perspective denominator. X/Y stay unchanged. */
        if(tick>=280 && eye[2]<0.f)
            out->clip[2]+=.200002f*r->unit/(r->unit-eye[2]);
        out->color[3]=attr[8]/255.f;
        out->uv[5]=(-.32f*p[3]+.71f*p[4]+.62f*p[5])/32767.f;
    }
    UmVertex *triangles=stream+r->nverts;
    for(unsigned j=0;j<r->nidx;j++)triangles[j]=stream[a->idx[j]];
    GLint outer=glGetUniformLocation(id,"outer");
    for(unsigned i=0;i<r->nparts;i++) {
        const uint32_t *part=a->parts+4*i;
        glUniform1i(outer,part[2]==0);
        um_submit(triangles+part[0],part[1]);
    }
    glDisable(GL_CULL_FACE);glFrontFace((GLenum)winding);
    free(stream);
}
