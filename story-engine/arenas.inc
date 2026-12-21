/* Each campaign arena uses the local kit's native scene archive. Leave
 * encounter data, room scripts, battle music and exits on their stock floor. */
#include "colo.h"
#include "story_trainers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern u32 __real_fightEncountDataBiosGetFightFloorDataId(gptr);
extern u16 fightEncountDataBiosGetFightTrainerDataId(gptr,u8);
extern gptr fightFloorDataBiosGetPtr(u16);
extern u16 fightFloorDataBiosGetFloorDataId(gptr);
extern gptr floorDataBiosGetPtr(u32);
extern gptr floorDataBiosGetCurrentPtr(void);
extern gptr HSD_ArchiveGetPublicAddress(gptr,gptr);
extern s32 __real_HSD_ArchiveParse(gptr,gptr,u32);
extern void colo_gx_invalidate(gptr,u32);
enum { STAGE_LIMIT=64, SCENE_BYTES=16*1024*1024 };
typedef struct { long offset; u32 len; char name[49]; } Stage;
static struct { Stage stage[STAGE_LIMIT]; int count,attempted,pick; gptr room,active; u32 trainer, camera; gptr memory; FILE *file; } maps;
/* The shared camera clearance table uses XD indices for the 53 imported
 * scenes. Native Colosseum rooms retain the conservative camera distance. */
u16 story_camera_room(gptr floor) {
    (void)floor;
    return maps.active && floorDataBiosGetCurrentPtr()==maps.active ? maps.camera : 0xffff;
}
static u32 be(const u8* s) {return ((u32)s[0]<<24)|((u32)s[1]<<16)|((u32)s[2]<<8)|s[3];}
static void catalog(void) {
    if (maps.attempted) return;
    maps.attempted=1;
    const char* path=getenv("XD_STAGES");
    FILE* f=path && *path ? fopen(path,"rb") : NULL;
    if(!f) return;
    u8 row[96];
    if(fread(row,1,12,f)!=12 || memcmp(row,"XDSTAGE1",8)) goto fail;
    u32 count=be(row+8);
    if(!count || count>STAGE_LIMIT) goto fail;
    for(u32 i=0;i<count;i++) {
        if(fread(row,1,sizeof row,f)!=sizeof row) goto fail;
        Stage* s=&maps.stage[i];
        memcpy(s->name,row,48);
        s->len=be(row+56);
        s->offset=ftell(f);
        u32 rel=be(row+60);
        if(s->offset<0 || s->len<32 || s->len>SCENE_BYTES || rel>1048576) goto fail;
        if(fseek(f, ((s->len+31)&~31u)+((rel+31)&~31u),SEEK_CUR))goto fail;
    }
    maps.file=f;maps.count=count;
    colo_log("Story stadiums: indexed %u scenes\n",count);
    return;
fail:
    fclose(f);
    colo_log("Story stadiums: invalid catalog, keeping original floors\n");
}
u32 __wrap_fightEncountDataBiosGetFightFloorDataId(gptr data) {
    u32 row=__real_fightEncountDataBiosGetFightFloorDataId(data);
    maps.pick=-1;
    if(!row || !data) return row;
    catalog();
    if(!maps.count) return row;
    const u32 trainer=fightEncountDataBiosGetFightTrainerDataId(data,1);
    if(trainer!=maps.trainer) maps.active=0;
    for(unsigned i=0; i<sizeof(story_colosseum_venues)/sizeof(*story_colosseum_venues); ++i) {
        if(trainer==story_colosseum_venues[i][0]) {
            gptr battle=fightFloorDataBiosGetPtr(row);
            maps.room=battle ? floorDataBiosGetPtr(fightFloorDataBiosGetFloorDataId(battle)) : 0;
            if(maps.room) {
                maps.trainer=trainer;
                maps.pick=story_colosseum_venues[i][1];
            }
            break;
        }
    }
    return row;
}
/* floorReadMapPostFunc registers the models before floorInitMap. Replace
 * only the scene lists, before registration, leaving the original archive,
 * camera, fog, script and allocation ownership intact. */
s32 __wrap_HSD_ArchiveParse(gptr archive,gptr src,u32 len) {
    s32 result=__real_HSD_ArchiveParse(archive,src,len);
    int i=maps.pick;
    if(result || !archive || src!=archive+0x60 || i<0 || i>=maps.count) return result;
    gptr room=floorDataBiosGetCurrentPtr();
    if(!room || room!=maps.room) return result;
    gptr prev=HSD_ArchiveGetPublicAddress(archive,0x802720B0u);
    if(!prev || !rd32(prev)) return result;
    maps.pick=-1;
    Stage* s=&maps.stage[i];
    if(!maps.memory) maps.memory=colo_low_alloc(SCENE_BYTES+0x100);
    if(!maps.memory) return result;
    gptr buf=maps.memory+0x100;
    if(!fseek(maps.file,s->offset,SEEK_SET) && fread(G(buf),1,s->len,maps.file)==s->len && rd32(buf)==s->len) {
        colo_gx_invalidate(buf,s->len);
        if(!__real_HSD_ArchiveParse(maps.memory,buf,s->len)) {
            gptr next=HSD_ArchiveGetPublicAddress(maps.memory,0x802720B0u);
            if (next && rd32(next)) {
                maps.active=room; maps.camera=66u+i;
                wr32(prev,rd32(next));
                if(rd32(next+8))wr32(prev+8,rd32(next+8));
                colo_log("Story stadium: trainer %u, %s, row %d\n",maps.trainer,s->name,i);
            }
        }
    }
    return result;
}
