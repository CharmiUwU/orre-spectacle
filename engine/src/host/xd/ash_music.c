/* Battle Bond's cue belongs to the current appearance on the battlefield.
 * The game thread tracks ownership, the mixer alone advances its read head.
 * Assets are immutable for this process. Nothing is decoded on the mixer. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
extern void colo_harness_ash_music(int on,const char* reason);
extern u32 colo_retrace_count(void);
extern int colo_volume_group(int music);
enum { ASH_FRAME=160, ASH_RATE=32000, ASH_MAX=6 };
static gptr singers[ASH_MAX];
static _Atomic unsigned command;
static s16 *theme;
static u32 length, lead;
static int tried;
static s32 frameMix[2*ASH_FRAME];
static int gain=256;

static int load_theme(void)
{
    if(tried) return theme!=NULL;
    tried=1;
    const char *path=getenv("XD_ASH_THEME");
    FILE *file=path && *path ? fopen(path,"rb"):NULL;
    if(!file)return 0;
    unsigned h[4];
    if(fread(h,sizeof h,1,file)!=1 || memcmp(h,"ASH1",4) || h[1]!=ASH_RATE ||
       h[2]<ASH_RATE || h[2]>ASH_RATE*600 || h[3]>h[2]-ASH_RATE)goto malformed;
    s16 *data=malloc((size_t)h[2]*4);
    if(!data || fread(data,4,h[2],file)!=h[2] || fgetc(file)!=EOF) {
        free(data);
        goto malformed;
    }
    fclose(file);
    length=h[2];lead=h[3];theme=data;
    return 1;
malformed:
    fclose(file);
    colo_log("Battle Bond: unreadable theme, retaining battle music\n");
    return 0;
}

int xd_ash_music_on(void)
{
    for(int i=0;i<ASH_MAX;i++) if(singers[i])return 1;
    return 0;
}
static void ash_change(int on,const char* reason)
{
    unsigned old=atomic_load_explicit(&command,memory_order_relaxed);
    if(on){
        /* Only the Music volume controls this song. The broadcast overlay
         * gets the same event even when the game's music channel is muted. */
        if(load_theme())atomic_store_explicit(&command,((old+2u)|1u),memory_order_release);
    }else atomic_store_explicit(&command,old&~1u,memory_order_release);
    colo_harness_ash_music(on,reason);
    colo_log("Battle Bond: theme %s, %s, music volume %d/256, retrace %u\n",
        on?"start":"stop",reason,colo_volume_group(1),colo_retrace_count());
}
void xd_ash_music_start(gptr out)
{
    if(!out)return;
    int empty=-1, first=!xd_ash_music_on();
    for(int i=0;i<ASH_MAX;i++){
        if(singers[i]==out)return;
        if(!singers[i])empty=i;
    }
    if(empty<0)return;
    singers[empty]=out;
    if(first)ash_change(1,"transform");
}
void xd_ash_music_leave(gptr out,const char* reason)
{
    if(!out)return;
    for(int i=0;i<ASH_MAX;i++) if(singers[i]==out){
        singers[i]=0;
        if(!xd_ash_music_on())ash_change(0,reason);
        return;
    }
}
void xd_ash_music_reset(void)
{
    if(!xd_ash_music_on())return;
    memset(singers,0,sizeof singers);
    ash_change(0,"battle_end");
}

/* Equal-duration attack and short release. Unmodified native voices
 * continue to advance under the theme, so returning never restarts a song.
 * Fractional buffer edges use a sample-accurate ramp. */
int colo_ash_theme_frame(void)
{
    static unsigned active,pos;
    static f32 mix;
    unsigned cmd=atomic_load_explicit(&command,memory_order_acquire);
    if(!(cmd&1u) && mix<=0.f) {gain=256;return 0;}
    if((cmd&1u) && active!=cmd){
        active=cmd;pos=lead;
    }
    if(!theme)return 0;
    const f32 vol=colo_volume_group(1)/256.f;
    const f32 slope=(cmd&1u)?1.f/(.045f*ASH_RATE):-1.f/(.125f*ASH_RATE);
    for(int i=0;i<ASH_FRAME;i++){
        mix+=slope;
        if(mix<0.f)mix=0.f;
        if(mix>1.f)mix=1.f;
        f32 k=mix*mix*(3.f-2.f*mix);
        frameMix[2*i]=(s32)(theme[2*pos]*k*vol);
        frameMix[2*i+1]=(s32)(theme[2*pos+1]*k*vol);
        if(++pos>=length)pos=lead;
    }
    gain=256-(int)(256.f*mix*mix*(3.f-2.f*mix)+.5f);
    return 1;
}
int colo_ash_bgm_gain(void){return gain;}
s32 colo_ash_theme_sample(int i,int ch)
{
    return (unsigned)i<ASH_FRAME ? frameMix[2*i+(ch&1)] : 0;
}
