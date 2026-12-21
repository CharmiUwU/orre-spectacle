/*
 * Offline regression check. Supply the generated host directory on the
 * include path, then run with the two files from your own full 11g build.
 * cc -O2 -I/path/to/local/source/host trainers.c -lm -o /tmp/trainers
 * /tmp/trainers /path/to/throw.bin /path/to/trainer-z3.bin
 */
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t gptr, u32;
typedef uint8_t u8;
static u8 ram[65536], original[sizeof ram];
static int lighting, calls;
#define G(x) (ram+(x))
#define colo_log(...) ((void)0)
static u32 rd32(gptr p) { u32 x; memcpy(&x,G(p),4); return x; }
static void wr32(gptr p,u32 x) { memcpy(G(p),&x,4); }
static float rdf32(gptr p) { float x; memcpy(&x,G(p),4); return x; }
static void wrf32(gptr p,float x) { memcpy(G(p),&x,4); }
static int xdmax_relight(int on) { assert(lighting!=on); lighting=on; return 1; }
static void __real_HSD_JObjDispAll(void*,void*,u32,u32);
#include "story_pose.inc"

#define COUNT(arr) (sizeof(arr)/sizeof(*(arr)))
static const TrActor *drawing;
static void __real_HSD_JObjDispAll(void *root,void *view,u32 pass,u32 mode) {
    assert(lighting && root == G(drawing->node[0]) && !view && pass==5 && mode==1);
    for (int i=0; i<drawing->profile->count; i++) {
        gptr j=drawing->node[i];
        assert(rd32(j+0x14)==(drawing->profile->joint[i].visibility>0 ? 0x10u : 0u));
        for (int c=0; c<12; c++) assert(isfinite(rdf32(j+0x44+c*4)));
    }
    calls++;
}

static gptr address(int i) { return (i+1)*256; }
static void bind_check(const TrProfile *p,int prop) {
    memset(ram,0,sizeof ram);
    gptr last[TR_LIMIT]={0};
    for (int i=0; i<p->count+prop; i++) {
        gptr j=address(i);
        if (i) {
            int parent=i==p->count ? 0 : p->joint[i].parent;
            assert(parent>=0 && parent<i);
            wr32(last[parent] ? last[parent]+8 : address(parent)+16,j);
            last[parent]=j;
        }
        if (i==p->count) continue;
        wr32(j+0x14,p->joint[i].visibility<0 ? 0x50 : 0x40);
        memset(G(j+0x44),0x3f,48);
        wr32(j+0x78,j+160);
        for (int k=0; k<3; k++) wrf32(j+160+16*k+12,p->joint[i].stamp[k]);
    }
    TrActor *a=prop ? &tr_max : &tr_z;
    assert(tr_bind(a,address(0)));
    /* Several costumes share all of their weighted joints. */
    assert(a->profile->count==p->count && a->profile->bodies==p->bodies);
    for (int i=0; i<p->count; i++) {
        assert(a->node[i]==address(i));
        assert(a->profile->joint[i].driver==p->joint[i].driver);
        assert(a->profile->joint[i].visibility==p->joint[i].visibility);
        assert(!memcmp(a->profile->joint[i].stamp,p->joint[i].stamp,12));
    }
}

static unsigned long long total;
static void run(FILE *f,int frames) {
    float keys[63*12], pose[TR_LIMIT][12];
    assert(frames>0 && frames<=516);
    for (int t=0; t<frames; t++) {
        assert(fread(keys,1,sizeof keys,f)==sizeof keys);
        for (size_t i=0; i<COUNT(tr_profiles); i++) {
            const TrProfile *p=&tr_profiles[i];
            tr_pose(p,keys,pose);
            for (int j=0; j<p->count; j++)
                for (int k=0; k<12; k++) assert(isfinite(pose[j][k]));
            for (int r=5; r<=8; r+=3)
                for (int c=3; c<12; c+=4)
                    assert(fabsf(pose[p->body[0][r]][c]-keys[tr_source[r]*12+c])<.0001f);
            total++;
            if (t!=0 && t!=frames-1) continue;
            float point[12];
            assert(tr_lens(32,p)>32 && tr_lens(32,p)<55);
            tr_head(p,keys,point);
            for (int c=3; c<12; c+=4)
                assert(fabsf(point[c]-pose[p->body[0][2]][c])<.0001f);
            const int prop=t==0;
            bind_check(p,prop);
            drawing=prop ? &tr_max : &tr_z;
            memcpy(original,ram,sizeof ram);
            const float axes[3][3]={{0,0,1},{0,1,0},{-1,0,0}}, org[3]={12,3,-40};
            int before=calls;
            tr_draw(drawing,keys,axes,org,prop?1.f:.8f,G(address(0)),NULL,5,1);
            assert(!lighting && calls==before+1 && !memcmp(original,ram,sizeof ram));
        }
    }
}

static unsigned word(FILE *f) {
    u32 n;
    assert(fread(&n,4,1,f)==1);
    return n;
}

int main(int argc,char **argv) {
    assert(argc==3 && sizeof(float)==4);
    FILE *f=fopen(argv[1],"rb");
    assert(f && word(f)==0x4f4d4458 && word(f)==1 && word(f)==2 && word(f)==450);
    fseek(f,16+4*85+450*85*48,SEEK_CUR);
    assert(word(f)==63 && word(f)==450);
    fseek(f,8+4*63,SEEK_CUR);
    run(f,450);
    assert(fgetc(f)==EOF);
    fclose(f);
    f=fopen(argv[2],"rb");
    assert(f && word(f)==0x434e445a && word(f)==3 && word(f)==51);
    fseek(f,12+32+4*(85+63),SEEK_CUR);
    for (int i=0; i<51; i++) {
        fseek(f,12,SEEK_CUR);
        unsigned frames=word(f), duration=word(f);
        assert(frames<=516 && duration<=3600);
        fseek(f,(i<35?28*duration:0)+48*85*frames,SEEK_CUR);
        run(f,frames);
    }
    assert(fgetc(f)==EOF);
    fclose(f);
    assert(!tr_bind(&tr_max,0) && !tr_max.profile);
    wr32(address(0)+8,address(0));
    assert(!tr_bind(&tr_z,address(0)) && !tr_z.profile);
    printf("%zu models, %llu frame checks, %d draw/restore checks\n",
           COUNT(tr_profiles),total,calls);
}
