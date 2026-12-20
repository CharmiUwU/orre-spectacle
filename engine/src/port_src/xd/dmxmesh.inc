/* Indexed Max mesh particles. Each unique vertex carries both colour channels
 * and all three UV pairs. References in the FIFO cost 12 bytes instead of 44.
 * The direct path is still used for sprites and by packs without a DMOD table. */
static u32 dx_page_no[DX_RUNS], dx_vcount, dx_icount, dx_hdr_vertices, dx_hdr_indices;
static u8 dx_indexed;
typedef struct { u16 pi, nv, ni, rank; } DxCandidate;
static DxCandidate dx_candidates[DX_POOL];
static u8 dx_keep[DX_POOL];
static u32 dx_candidates_n;

static void dx_new_page(u32 ri, u32 mode)
{
    u8* ms = dm_stage(ri);
    dx_page = 0;
    dx_indexed = 0;
    dx_candidates_n = dx_vcount = dx_icount = 0;
    if (mode == 3 && ms && SW(ms, DM_ON) && SW(ms, DM_PARTICLE_RING))
        dx_page = (u8*)SW(ms, DM_PARTICLE_RING) + (dx_page_no[ri]++ % DX_VERTEX_PAGES) * DX_PAGE_SIZE;
}

static void dx_set_indexed(u32 on)
{
    if (dx_indexed == on) return;
    dx_indexed = on;
    if (on && !dx_vcount) {
        GXSetArray(9, dx_page, DX_VERTEX_BYTES);
        GXSetArray(11, dx_page + 12, DX_VERTEX_BYTES);
        GXSetArray(12, dx_page + 16, DX_VERTEX_BYTES);
        GXSetArray(13, dx_page + 20, DX_VERTEX_BYTES);
        GXSetArray(14, dx_page + 28, DX_VERTEX_BYTES);
        GXSetArray(15, dx_page + 36, DX_VERTEX_BYTES);
    }
    GXSetVtxDesc(9, on ? 3 : 1);
    GXSetVtxDesc(11, on ? 3 : 1);
    GXSetVtxDesc(12, on ? 3 : 1);
    GXSetVtxDesc(13, on ? 3 : 1);
    GXSetVtxDesc(14, on ? 3 : 1);
    GXSetVtxDesc(15, on ? 3 : 1);
}

static void dx_store_vertex(u32 i, const f32* v, const u8* c0, const u8* c1, f32 uv[3][2])
{
    u8* dst = dx_page + DX_VERTEX_BYTES * (dx_vcount + i);
    u32 k;
    for (k = 0; k < 3; ++k) F32(dst, 4 * k) = v[k] * dx_zpull;
    for (k = 0; k < 4; ++k) { dst[12 + k] = c0[k]; dst[16 + k] = c1[k]; }
    for (k = 0; k < 3; ++k) { F32(dst, 20 + 8 * k) = uv[k][0]; F32(dst, 24 + 8 * k) = uv[k][1]; }
}

static void dx_send_indices(u32 nv, u32 ni, const u16* id, u32 hdr_pass)
{
    u32 base = 0;
    DCFlushRange(dx_page + DX_VERTEX_BYTES * dx_vcount, DX_VERTEX_BYTES * nv);
    while (base < ni) {
        u32 cnt = ni - base, i;
        if (cnt > 63000) cnt = 63000;
        GXBegin(0x90, 7, (u16)cnt);
        for (i = 0; i < cnt; ++i) {
            u32 vi = id[base + i];
            u32 pair = (dx_vcount + (vi < nv ? vi : 0)) * 0x10001u;
            GXCmd1u32(pair); GXCmd1u32(pair); GXCmd1u32(pair);
        }
        GXEnd();
        base += cnt;
    }
    dx_vcount += nv;
    dx_icount += ni;
    dx_dbg_verts += ni;
    if (hdr_pass) { dx_hdr_vertices -= nv; dx_hdr_indices -= ni; }
}

/* Reserve principal silhouettes before debris. Stable particle order within a
 * class avoids reselecting the entire field whenever a global stride changes.
 * Always submit in the original traversal order to preserve transparency. */
static u32 dx_mesh_priority(u8* r)
{
    if (dx_prefix(r, "hand01") || dx_prefix(r, "storm_core") || dx_prefix(r, "storm_trans") ||
        dx_prefix(r, "steelpillar") || dx_prefix(r, "Big_steelpillar") || dx_prefix(r, "main_koban") || dx_prefix(r, "koban") || dx_prefix(r, "kinomi") ||
        dx_prefix(r, "LightParam") || (dx_prefix(r, "bom") && !r[3]) || (dx_prefix(r, "core") && !r[4]))
        return 0;
    if (dx_prefix(r, "butterfly") || dx_prefix(r, "worm") || dx_prefix(r, "head") || dx_prefix(r, "ground") ||
        dx_prefix(r, "beam_core") || dx_prefix(r, "fresnel_dorm") || dx_prefix(r, "bom_center")) return 1;
    return 2;
}
static void dx_queue_mesh(s16 pi, u8* me, u32 priority, u32 ordinal)
{
    u32 nv = U32(me, 0), ni = U32(me, 4);
    DxCandidate* q;
    dx_keep[pi] = 0;
    if (!nv || !ni || nv > DX_VERTEX_COUNT || ni > 65535 || dx_candidates_n >= DX_POOL) return;
    q = dx_candidates + dx_candidates_n++;
    q->nv = nv; q->ni = ni; q->pi = pi;
    q->rank = priority == 0 ? 0 : priority == 1 && ordinal < 2 ? 1 : !ordinal ? 2 : ordinal < 4 ? 3 : 4;
}
static void dx_select_meshes(void)
{
    u32 rank, i;
    dx_hdr_vertices = DX_VERTEX_COUNT;
    dx_hdr_indices = DX_INDEX_COUNT;
    for (rank = 0; rank < 5; ++rank) for (i = 0; i < dx_candidates_n; ++i) {
        const DxCandidate* q = dx_candidates + i;
        if (q->rank != rank || q->nv > dx_hdr_vertices || q->ni > dx_hdr_indices) continue;
        dx_keep[q->pi] = 1;
        dx_hdr_vertices -= q->nv;
        dx_hdr_indices -= q->ni;
    }
}
