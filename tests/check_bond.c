/* Exercise the actual mixer without opening a game window or playing audio. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef uint32_t gptr;
typedef int32_t s32;
int xd_ash_music_on(void), colo_ash_theme_frame(void), colo_ash_bgm_gain(void);
s32 colo_ash_theme_sample(int i,int ch);
void xd_ash_music_start(gptr),xd_ash_music_leave(gptr,const char*),xd_ash_music_reset(void);
static int starts, stops, volume=256;
static const char *last;
void colo_harness_ash_music(int on,const char *reason){
    if(on)starts++;else stops++;
    last=reason;
}
void colo_log(const char *format,...){(void)format;}
uint32_t colo_retrace_count(void){return 200;}
int colo_volume_group(int music){assert(music==1);return volume;}

static void fade_in(void){
    int previous=256;
    for(int i=0;i<10;i++){
        assert(colo_ash_theme_frame());
        int gain=colo_ash_bgm_gain();
        assert(gain<=previous && gain>=0);
        previous=gain;
    }
    assert(previous==0);
}
static void fade_out(const char *event){
    assert(!xd_ash_music_on() && !strcmp(last,event));
    int previous=0;
    for(int i=0;i<27;i++){
        int playing=colo_ash_theme_frame();
        int gain=colo_ash_bgm_gain();
        assert(gain>=previous && gain<=256);
        if(i<23)assert(playing);
        previous=gain;
    }
    assert(!colo_ash_theme_frame() && colo_ash_bgm_gain()==256);
}
int main(int argc,char **argv){
    assert(!xd_ash_music_on() && !colo_ash_theme_frame() && colo_ash_bgm_gain()==256);
    xd_ash_music_start(0);
    assert(!starts);
    xd_ash_music_start(1);
    assert(starts==1 && xd_ash_music_on() && !strcmp(last,"transform"));
    if(argc==1){
        assert(!colo_ash_theme_frame() && colo_ash_bgm_gain()==256);
        xd_ash_music_leave(1,"switch");
        assert(stops==1 && !xd_ash_music_on());
        return 0;
    }
    FILE *f=fopen(argv[1],"rb");assert(f);
    uint32_t h[4];assert(fread(h,sizeof h,1,f));
    int16_t *samples=malloc(h[2]*4);assert(samples && fread(samples,4,h[2],f)==h[2]);
    fclose(f);
    fade_in();
    xd_ash_music_start(1);
    xd_ash_music_start(2);
    xd_ash_music_leave(2,"faint");
    assert(starts==1 && !stops && xd_ash_music_on());
    const unsigned size=h[2]-h[3];
    int peak=0;
    for(unsigned start=1600;start<size+3200;start+=160){
        assert(colo_ash_theme_frame() && colo_ash_bgm_gain()==0);
        for(int i=0;i<160;i++)for(int ch=0;ch<2;ch++){
            int sample=colo_ash_theme_sample(i,ch);
            assert(sample==samples[2*(h[3]+(start+i)%size)+ch]);
            if(abs(sample)>peak)peak=abs(sample);
        }
    }
    assert(peak>0);
    volume=0;
    assert(colo_ash_theme_frame());
    for(int i=0;i<160;i++)assert(!colo_ash_theme_sample(i,0) && !colo_ash_theme_sample(i,1));
    volume=256;
    xd_ash_music_leave(1,"switch");fade_out("switch");
    xd_ash_music_start(1);fade_in();xd_ash_music_leave(1,"faint");fade_out("faint");
    xd_ash_music_start(2);fade_in();xd_ash_music_reset();fade_out("battle_end");
    xd_ash_music_reset();assert(starts==3 && stops==3);
    free(samples);
    puts("Battle Bond mixer passed for the full track, loop, music volume, two owners, switch, faint and battle end");
}
