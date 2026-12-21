/* The same perspective matrix is used for both particle and actor passes. */
extern void story_shot(u32,const f32*,const f32*,f32);
void colo_dmxfx_camera(void) {
    if(!colo_dmxfx_stage()) return;
    int clear=0, chosen=-1;
    for(u32 i=0;i<DX_RUNS;i++) {
        u8 *st=dx_stage(i);
        if(SW(st,DX_W_CAM_ON)==2) { SW(st,DX_W_CAM_ON)=0;clear=1; }
        else if(SW(st,DX_W_CAM_ON)==1) chosen=i;
    }
    if(chosen>=0) {
        u8 *st=dx_stage(chosen);
        story_shot(1,&SF(st,DX_W_CAM_EYE),&SF(st,DX_W_CAM_AT),SF(st,DX_W_CAM_FOV));
    } else if(clear) story_shot(0,NULL,NULL,0);
}
