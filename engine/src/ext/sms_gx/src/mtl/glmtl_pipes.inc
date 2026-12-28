// ---- pipelines made ahead of the draws that need them (included by glmtl_draw.mm) ----
// A pipeline is made when a draw first needs it, and the picture waits for that: 10 to 40 ms each, up to a dozen in one
// frame as a Pokemon with new materials comes in. Metal keeps what it has made, but starts over with every version of
// the system. What a pipeline consists of besides its program is little and the same each time. So the game brings a
// list of them (GXPC_SetPipelines: host/xd/pipelines.inc), and one that a draw still had
// to make is written into a file beside the program cache, for the next start. As soon as a program's functions are
// there, its pipelines are made on threads of low priority, long before a draw asks. They are the very ones a draw
// makes: the same functions, the same description. What does not fit (a list for other programs, a damaged file,
// something this device refuses) is left out without a word, and the draw makes its own as ever.
//   COLO_PIPELINES_AHEAD=0     off: each is made by the draw that needs it, nothing is read or written
//   SMS_GX_PIPELINES_OUT=file  written there instead (to make such a list)
struct PipeRecord {
    uint64_t source;  // Program::source: its Metal source
    PipeKey key;      // (its layout is VertexLayout::hash, the same in every session)
    struct { uint16_t format, offset, buffer; } attribs[kMaxAttribs];
    struct { uint16_t stride; uint8_t step, rate; } layouts[kMaxAttribs + 1];  // from kSlotVertex0 on
    uint32_t check;   // of all before it
};
static_assert(sizeof(PipeRecord) == 208, "a new magic for a new record");
const char kPipesMagic[12] = {'S', 'M', 'S', 'G', 'X', 'P', 'L', '2', char(sizeof(PipeRecord)), 0, 0, 0};
struct PipesKnown {
    std::unordered_map<uint64_t, std::vector<PipeRecord>> of;  // a program's, by its source; not changed once read
    std::unordered_set<uint64_t> have;                         // each one's check with its source and key (GL thread)
    FILE* out = nullptr;                                       // (GL thread)
};
PipesKnown* s_pipes = nullptr;  // set before the first program goes to the compile threads, then theirs to read

uint32_t pipeCheck(const PipeRecord& r) { return uint32_t(fnv(&r, offsetof(PipeRecord, check))); }
uint64_t pipeId(const PipeRecord& r) { return fnv(&r.key, sizeof r.key, fnv(&r.source, 8)); }

// Takes a list's (the game's own or the file's). Whether it is whole: one that is not is written anew.
bool pipesTake(const void* data, size_t size, std::vector<PipeRecord>* kept) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    if (!p || size < sizeof kPipesMagic || memcmp(p, kPipesMagic, sizeof kPipesMagic)) return false;
    bool whole = !((size - sizeof kPipesMagic) % sizeof(PipeRecord));
    for (size_t at = sizeof kPipesMagic; at + sizeof(PipeRecord) <= size; at += sizeof(PipeRecord)) {
        PipeRecord r;
        memcpy(&r, p + at, sizeof r);
        if (r.check != pipeCheck(r)) {
            whole = false;
            continue;
        }
        if (kept) kept->push_back(r);
        if (s_pipes->have.insert(pipeId(r)).second) s_pipes->of[r.source].push_back(r);
    }
    return whole;
}
// GL thread, before the first program is queued (setCompileThreads).
void pipesRead() {
    if (s_pipes) return;
    s_pipes = new PipesKnown;  // (never freed)
    const char *on = getenv("COLO_PIPELINES_AHEAD"), *out = getenv("SMS_GX_PIPELINES_OUT"), *cache = getenv("SMS_GX_SHADER_CACHE");
    if (on && !strcmp(on, "0")) return;
    pipesTake(gx::g_pipeList, gx::g_pipeListSize, nullptr);
    const size_t came = s_pipes->have.size();
    std::string path;  // where the programs are kept, or nowhere
    if (out && *out) path = out;
    else if (cache && *cache) path = strcmp(cache, "0") ? std::string(cache) + ".mtl-pipelines" : std::string();
    else if (!(path = gx::userCacheDir()).empty()) path += "/gx-pipelines-mtl.bin";
    std::vector<PipeRecord> kept;
    bool whole = false;
    if (FILE* f = path.empty() ? nullptr : fopen(path.c_str(), "rb")) {
        std::vector<uint8_t> all(size_t(2) << 20);  // (ten thousand; what is more is left out, and the file begun anew)
        const size_t got = fread(all.data(), 1, all.size(), f);
        fclose(f);
        whole = pipesTake(all.data(), got, &kept) && got < all.size();
    }
    if (!path.empty()) s_pipes->out = fopen(path.c_str(), whole ? "ab" : "wb");
    if (s_pipes->out) {
        setvbuf(s_pipes->out, nullptr, _IONBF, 0);  // (each record one append)
        if (!whole) {
            fwrite(kPipesMagic, sizeof kPipesMagic, 1, s_pipes->out);
            if (!kept.empty()) fwrite(kept.data(), sizeof(PipeRecord), kept.size(), s_pipes->out);
        }
    }
    logmsg("Metal: %zu pipelines known to the game, %zu more from earlier sessions", came, s_pipes->have.size() - came);
}

PipeRecord pipeRecord(const Program* p, const VertexLayout* vl, const PipeKey& k) {
    PipeRecord r;
    memset(&r, 0, sizeof r);
    r.source = p->source;
    memcpy(&r.key, &k, sizeof k);
    for (uint32_t i = 0; i < kMaxAttribs; i++) {
        MTLVertexAttributeDescriptor* a = vl->desc.attributes[i];
        if (a.format != MTLVertexFormatInvalid) r.attribs[i] = {uint16_t(a.format), uint16_t(a.offset), uint16_t(a.bufferIndex)};
    }
    for (uint32_t b = 0; b < vl->narray + (vl->hasConst ? 1 : 0); b++) {
        MTLVertexBufferLayoutDescriptor* l = vl->desc.layouts[kSlotVertex0 + b];
        r.layouts[b] = {uint16_t(l.stride), uint8_t(l.stepFunction), uint8_t(l.stepRate)};
    }
    r.check = pipeCheck(r);
    return r;
}
MTLVertexDescriptor* pipeLayout(const PipeRecord& r) {
    MTLVertexDescriptor* d = [MTLVertexDescriptor vertexDescriptor];
    for (uint32_t i = 0; i < kMaxAttribs; i++) {
        if (!r.attribs[i].format) continue;
        d.attributes[i].format = MTLVertexFormat(r.attribs[i].format);
        d.attributes[i].offset = r.attribs[i].offset;
        d.attributes[i].bufferIndex = r.attribs[i].buffer;
    }
    for (uint32_t b = 0; b <= kMaxAttribs; b++) {
        if (!r.layouts[b].stride) continue;
        d.layouts[kSlotVertex0 + b].stride = r.layouts[b].stride;
        d.layouts[kSlotVertex0 + b].stepFunction = MTLVertexStepFunction(r.layouts[b].step);
        d.layouts[kSlotVertex0 + b].stepRate = r.layouts[b].rate;
    }
    return d;
}
// GL thread: a draw had to make this one.
void pipeRemember(const Program* p, const VertexLayout* vl, const PipeKey& k) {
    if (!s_pipes || !s_pipes->out || !p->source || s_pipes->have.size() >= 8192) return;
    const PipeRecord r = pipeRecord(p, vl, k);
    if (s_pipes->have.insert(pipeId(r)).second) fwrite(&r, sizeof r, 1, s_pipes->out);
}
