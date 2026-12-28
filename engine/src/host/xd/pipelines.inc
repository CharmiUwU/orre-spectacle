// The Metal render pipelines to make ahead of the draws (GXPC_SetPipelines, host/gx_glue.cpp), as records of the renderer's
// (ext/sms_gx/src/mtl/glmtl_pipes.inc). None: what a draw had to make itself is kept beside the program cache for the next start.
static const uint32_t kPipelines[] = {0x47534d53, 0x324c5058, 0xd0};   // the head of the list: its mark and the size of a record
