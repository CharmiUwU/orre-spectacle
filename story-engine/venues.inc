
/* Only the battlefield changes. The encounter, reward, music, party data,
 * map, cutscenes and return position still belong to the original fight. */
#include "story_venues.h"
extern u16 __real_fightEncountDataBiosGetFightFloorDataId(gptr);
extern u16 fightEncountDataBiosGetFightTrainerDataId(gptr,u8);
extern u8 fightEncountDataBiosGetFightKind(gptr);
u16 __wrap_fightEncountDataBiosGetFightFloorDataId(gptr data)
{
    const u16 original=__real_fightEncountDataBiosGetFightFloorDataId(data);
    if (!data || nstages<=0) return original;
    const unsigned kind=fightEncountDataBiosGetFightKind(data);
    if (kind!=2 && kind!=8) return original;
    const unsigned trainer=fightEncountDataBiosGetFightTrainerDataId(data,1);
    unsigned k=(unsigned)nstages;
    if (kind==8 && trainer>=1 && trainer<=100) k=(trainer-1)%nstages;
    if (kind==2) for (unsigned i=0; i<sizeof(story_venues)/sizeof(*story_venues); ++i)
        if (trainer==story_venues[i][0]) { k=story_venues[i][1]; break; }
    if (k>=(unsigned)nstages) return original;
    colo_stages_sync();
    if (!stages[k].row) return original;
    static gptr last;
    if (last!=data) {
        colo_log("Story stadium: trainer %u, %s, battlefield %u\n",trainer,stages[k].name,stages[k].row);
        last=data;
    }
    return (u16)stages[k].row;
}
