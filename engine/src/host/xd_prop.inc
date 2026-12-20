/* Move-only Sword skins. The idle actor is deliberately left intact.
 * The active move’s DMMD word 7 points to this frame's low-memory triangle stream. */
typedef struct { u32 rgb; u8 bone[4]; f32 point[4][4]; } XdpVertex;
#include "xd_prop_data.inc"
static void xdprop_update(int r,const XdWideMove *m,int frame)
{
    static gptr stash[DX_RUNS];
    if(!dmh.on || (m->dex!=3 && m->dex!=849))return;
    dmh_w(r,7,0);
    /* GuitarSkin visibility keys are frames 66..128, corresponding to
     * BSEQ ticks 76..201 at its variable playback speed. */
    if(m->dex==849 && (frame<76 || frame>=202))return;
    if(m->dex==3 && frame>=164)return;
    const int vines=m->dex==3;
    if(m->count!=(vines?172u:182u))return;
    const XdpVertex *verts=vines?xdp_v3:xdp_v849;
    const u16 *indices=vines?xdp_t3:xdp_t849;
    const u32 nv=vines?sizeof(xdp_v3)/sizeof(*verts):sizeof(xdp_v849)/sizeof(*verts);
    const u32 ni=vines?sizeof(xdp_t3)/sizeof(*indices):sizeof(xdp_t849)/sizeof(*indices);
    if(!stash[r])stash[r]=colo_low_alloc(16+16*2800);
    const gptr data=stash[r];
    if(!data || nv>560 || ni>2800)return;
    f32 pos[560][3];
    for(u32 i=0;i<nv;i++){
        const XdpVertex *v=&verts[i];
        for(int k=0;k<3;k++)pos[i][k]=0;
        for(int j=0;j<4;j++){
            const f32 *q=v->point[j];
            if(q[3]==0)break;
            const gptr matrix=xdw.nodes[v->bone[j]]+0x44;
            for(int k=0;k<3;k++){
                const gptr a=matrix+16*k;
                pos[i][k]+=rdf32(a)*q[0]+rdf32(a+4)*q[1]+rdf32(a+8)*q[2]+rdf32(a+12)*q[3];
            }
        }
    }
    wr32(data,ni);
    wr32(data+4,m->dex);
    wr32(data+8,(u32)frame);
    for(u32 i=0;i<ni;i++){
        const u32 ix=indices[i];
        const gptr out=data+16+16*i;
        for(int k=0;k<3;k++)wrf32(out+4*k,pos[ix][k]);
        wr32(out+12,verts[ix].rgb);
    }
    dmh_w(r,7,data);
}
