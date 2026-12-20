/* The original GuitarSkin and BodyDSkin, skinned on the host in the
 * same draw as the HSD actor. Their RGB comes from Sword’s own Col0Tex. */
static void xdprop_draw(u32 ri,u8 *st,DxRun *run,f32 view[3][4])
{
    u8 *key=dm_key(ri),*p,*q;
    u32 i,ni,dex,t;
    f32 v[3];
    if(!key || SW(st,DX_W_MODE)!=3)return;
    if(!dx_prefix(key,"gmax-vinelash") && !dx_prefix(key,"gmax-stunshock"))return;
    if(SW(dm_stage(ri),7)<4096u)return;
    p=(u8*)SW(dm_stage(ri),7);
    ni=SW(p,0);dex=SW(p,1);t=SW(p,2);
    if((dex!=3 && dex!=849) || ni>2800 || ni%3 || run->frame+2<t || run->frame>t+2)return;
    if(!dx_prefix(key,dex==3?"gmax-vinelash":"gmax-stunshock"))return;
    mc_begin(0);
    GXSetZMode(1,3,1);
    GXBegin(0x90,7,ni);
    for(i=0;i<ni;i++){
        q=p+16+16*i;
        dx_xform(view,(f32*)q,v);
        mc_vertex(v,SW(q,3),1.f);
    }
    GXEnd();
    GXSetZMode(1,3,0);
    if(dex==849){
        mc_begin(1);
        for(i=7;i<ni;i+=41){
            q=p+16+16*i;
            dx_xform(view,(f32*)q,v);
            v[2]+=.9f;
            mc_glow(v,.046f*SF(st,DX_W_HFULL),0xfff697,0xf33aa7,.22f,1.2f);
        }
    }
}
