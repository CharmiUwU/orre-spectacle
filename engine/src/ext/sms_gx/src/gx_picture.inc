// What a move does to the whole picture (part of gx_render.cpp, after gx_layer.inc).
//
// The newer games' move scripts ask for four things over everything drawn so far: streaks towards a point (a blow), the
// last picture laid over the new one (speed, dizziness), red and blue drawn apart (a jolt), and other colours or the
// negative for a few ticks (a hit). The game's stream says so with the layer's own words, word 0 = 2, and any draw: that
// draw is not made, the pass is. The words from [4] on, as vec4s:
//   0  bits (1 trail, 2 streaks, 4 apart, 8 colours, 16 negative), the script's tick, which run of a move it is
//   1  trail: the last picture's share, its turn (degrees) and size - a picture of the games' 30 a second
//   2  trail: the last picture's colour
//   3  streaks: the point (0..1 across and down the view), how much of the way to it, their share
//   4  apart: red's and blue's, as a share of the way from the middle; the streaks' samples (1: a single ghost)
//   5  colours: gain, saturation     6 offset, contrast     7 the white, exposure
// All of it in linear light, as those games do it before their last step to display values.
static GLuint s_picHist[2], s_picHistFbo[2], s_picTmp, s_picTmpFbo;
static int s_picW = 0, s_picH = 0;
static GLuint s_picTrailProg, s_picBlurProg, s_picOutProg;
static GLint s_picTrailU[4], s_picBlurU[3], s_picOutU[7];
static int s_picCur = 0;
static float s_picTick = -1.0f, s_picRun = -1.0f, s_picStep = 1.0f;
static bool s_picHave[2] = {false, false};
static uint32_t s_picFrame = 0;   // the frame it was last asked for: a history from long ago is none

static inline bool pictureWanted() { return g_layerReg[0] == 2u; }

static const char* kPicTrailFs = R"(#version 330 core
uniform sampler2D u_tex;     // the frame, display values
uniform sampler2D u_last;    // the last picture, linear light
uniform vec4 u_rect;         // the view in the frame, 0..1: from, to
uniform vec4 u_mix;          // share, cos, sin, 1 / size
uniform vec4 u_tint;         // colour, width / height
in vec2 v_uv;
out vec4 o_color;
void main() {
  vec3 now = pow(texture(u_tex, v_uv).rgb, vec3(2.2));
  vec2 size = u_rect.zw - u_rect.xy;
  vec2 p = (v_uv - u_rect.xy) / size - 0.5;
  if (u_mix.x <= 0.0 || abs(p.x) > 0.5 || abs(p.y) > 0.5) { o_color = vec4(now, 1.0); return; }
  p.x *= u_tint.w;
  p = vec2(u_mix.y * p.x + u_mix.z * p.y, u_mix.y * p.y - u_mix.z * p.x) * u_mix.w;
  p.x /= u_tint.w;
  vec2 q = clamp(p + 0.5, vec2(0.0011), vec2(0.9989));
  vec3 was = texture(u_last, u_rect.xy + q * size).rgb * u_tint.rgb;
  o_color = vec4(mix(now, was, u_mix.x), 1.0);
}
)";
// the first half of the streaks: sixteen steps along the way, the second takes sixteen between two of them
static const char* kPicBlurFs = R"(#version 330 core
uniform sampler2D u_tex;
uniform vec4 u_rect;
uniform vec4 u_blur;         // the point in the frame, how much of the way, 1: display values
in vec2 v_uv;
out vec4 o_color;
void main() {
  vec3 sum = vec3(0.0);
  vec2 d = v_uv - u_blur.xy;
  for (int i = 0; i < 16; i++) {
    vec3 c = texture(u_tex, clamp(u_blur.xy + d * (1.0 - u_blur.z * float(i) / 16.0), u_rect.xy, u_rect.zw)).rgb;
    sum += u_blur.w > 0.5 ? exp2(2.2 * log2(c)) : c;    // (to the power of 2.2; with pow these sixteen take the chip 2.5 ms)
  }
  o_color = vec4(sum / 16.0, 1.0);
}
)";
static const char* kPicOutFs = R"(#version 330 core
uniform sampler2D u_tex;     // the picture (u_blur.w 1: display values)
uniform sampler2D u_streak;  // its streaks' first half
uniform vec4 u_rect;
uniform vec4 u_blur;         // the point, how much of the way, 1: display values
uniform vec4 u_how;          // the streaks' share, a single ghost, bits, width / height
uniform vec4 u_apart;        // red's, blue's
uniform vec4 u_col[3];
in vec2 v_uv;
out vec4 o_color;
vec3 plain(vec2 at) {
  vec3 c = texture(u_tex, clamp(at, u_rect.xy, u_rect.zw)).rgb;
  return u_blur.w > 0.5 ? pow(c, vec3(2.2)) : c;
}
vec3 pic(vec2 at) {
  vec3 c = plain(at);
  if (u_how.x <= 0.0) return c;
  vec2 d = at - u_blur.xy;
  vec3 s = vec3(0.0);
  if (u_how.y > 0.5) s = plain(u_blur.xy + d * (1.0 - u_blur.z));
  else {
    for (int i = 0; i < 16; i++) s += texture(u_streak, clamp(u_blur.xy + d * (1.0 - u_blur.z * float(i) / 256.0), u_rect.xy, u_rect.zw)).rgb;
    s /= 16.0;
  }
  return mix(c, s, u_how.x);
}
void main() {
  int bits = int(u_how.z + 0.5);
  vec3 c = pic(v_uv);
  if ((bits & 4) != 0) {
    vec2 mid = 0.5 * (u_rect.xy + u_rect.zw), d = v_uv - mid;
    c.r = pic(mid + d * (1.0 - u_apart.x)).r;
    c.b = pic(mid + d * (1.0 + u_apart.y)).b;
  }
  if ((bits & 8) != 0) {
    c = max(c * u_col[0].rgb + u_col[1].rgb, vec3(0.0));
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = max(mix(vec3(l), c, u_col[0].a), vec3(0.0)) * u_col[2].rgb * u_col[2].a;
    if (u_col[1].a != 1.0) c = pow(max((pow(c, vec3(1.0 / 2.2)) - 0.5) * u_col[1].a + 0.5, vec3(0.0)), vec3(2.2));
  }
  if ((bits & 16) != 0) c = vec3(1.0) - clamp(c, 0.0, 1.0);
  o_color = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
)";

static void picturePasses() {   // GL thread (with the layer's: layerPasses)
    s_picTrailProg = compileProgram(kLayerQuadVs, kPicTrailFs);
    s_picBlurProg = compileProgram(kLayerQuadVs, kPicBlurFs);
    s_picOutProg = compileProgram(kLayerQuadVs, kPicOutFs);
}
// what they draw into, said before the first of them (layerReady): `half` a half-float frame, `efb` the EFB
static void pictureWishes(void (*wish)(GLuint fbo, GLuint prog), GLuint half, GLuint efb) {
    if (half) wish(half, s_picTrailProg);
    if (half) wish(half, s_picBlurProg);
    if (efb) wish(efb, s_picOutProg);
}
static bool picturePrograms() {
    static int made = -1;
    if (made >= 0) return made != 0;
    glt::sync([&] {
        auto slot = [](GLuint p, const char* name, int unit) { glUniform1i(glGetUniformLocation(p, name), unit); };
        glUseProgram(s_picTrailProg);
        slot(s_picTrailProg, "u_tex", 0);
        slot(s_picTrailProg, "u_last", 1);
        s_picTrailU[0] = glGetUniformLocation(s_picTrailProg, "u_rect");
        s_picTrailU[1] = glGetUniformLocation(s_picTrailProg, "u_mix");
        s_picTrailU[2] = glGetUniformLocation(s_picTrailProg, "u_tint");
        glUseProgram(s_picBlurProg);
        slot(s_picBlurProg, "u_tex", 0);
        s_picBlurU[0] = glGetUniformLocation(s_picBlurProg, "u_rect");
        s_picBlurU[1] = glGetUniformLocation(s_picBlurProg, "u_blur");
        glUseProgram(s_picOutProg);
        slot(s_picOutProg, "u_tex", 0);
        slot(s_picOutProg, "u_streak", 1);
        static const char* const names[5] = {"u_rect", "u_blur", "u_how", "u_apart", "u_col"};
        for (int i = 0; i < 5; i++) s_picOutU[i] = glGetUniformLocation(s_picOutProg, names[i]);
    });
    glcInvalidate();
    made = s_picTrailProg && s_picBlurProg && s_picOutProg;
    if (!made) logmsg("picture pass: its programs could not be made");
    return made != 0;
}

static void pictureFree() {
    if (!s_picTmp) return;
    glDeleteTextures(2, s_picHist);
    glDeleteTextures(1, &s_picTmp);
    glDeleteFramebuffers(2, s_picHistFbo);
    glDeleteFramebuffers(1, &s_picTmpFbo);
    s_picTmp = s_picTmpFbo = 0;
    memset(s_picHist, 0, sizeof s_picHist);
    memset(s_picHistFbo, 0, sizeof s_picHistFbo);
    s_picHave[0] = s_picHave[1] = false;
}

static bool pictureBuffers() {
    if (!layerBuffers()) return false;
    const int W = s_layerW, H = s_layerH;
    if (s_picTmp && s_picW == W && s_picH == H) return true;
    pictureFree();
    glActiveTexture(GL_TEXTURE0);
    s_picW = W;
    s_picH = H;
    bool ok = true;
    auto make = [&](GLuint& tex, GLuint& fbo) {
        tex = layerTexture(GL_RGBA16F, W, H, GL_LINEAR);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };
    make(s_picTmp, s_picTmpFbo);
    make(s_picHist[0], s_picHistFbo[0]);
    make(s_picHist[1], s_picHistFbo[1]);
    if (!ok) pictureFree();
    return ok;
}

// The picture as it is now, changed: called in the place of a draw while word 0 is 2 (the layer is closed by then).
static void layerPicture() {
    static int on = -1;
    if (on < 0) on = layerEnv("COLO_FX_PICTURE", 1.0f) != 0.0f;
    const int bits = int(layerF(0, 0) + 0.5f);
    if (!on || !bits || s_layerBroken || !layerPrograms() || !picturePrograms()) return;
    glcInvalidate();
    if (!pictureBuffers()) return;
    const int W = s_layerW, H = s_layerH;

    // the 3D view's rectangle in the frame
    float cx = xff(XFR_VIEWPORT + 3) - 342.0f, cy = xff(XFR_VIEWPORT + 4) - 342.0f, hw = fabsf(xff(XFR_VIEWPORT)), hh = fabsf(xff(XFR_VIEWPORT + 1));
    if (s_efbW != EFB_W) { cx = cx * s_xmap.a + s_xmap.b; hw *= s_xmap.a; }
    if (s_split.on) { cx = splitX(cx); hw *= s_split.sx; cy = splitY(cy); hh *= s_split.sy; }
    const float x0 = std::max(0.0f, cx - hw), x1 = std::min(float(s_efbW), cx + hw), y0 = std::max(0.0f, cy - hh), y1 = std::min(float(EFB_H), cy + hh);
    if (x1 - x0 < 8.0f || y1 - y0 < 8.0f) return;
    const float rect[4] = {x0 / float(s_efbW), y0 / float(EFB_H), x1 / float(s_efbW), y1 / float(EFB_H)};
    const float aspect = (x1 - x0) / (y1 - y0);
    // (half a pixel inside: what is read at the very edge would mix with what lies outside the view)
    const float inside[4] = {rect[0] + 0.5f / float(W), rect[1] + 0.5f / float(H), rect[2] - 0.5f / float(W), rect[3] - 0.5f / float(H)};

    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_efbFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_layerCopyFbo);
    glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    layerPassState();
    glViewport(0, 0, W, H);
    GLuint src = s_layerScene;
    float display = 1.0f;

    if (bits & 1) {
        const float tick = layerF(0, 1), run = layerF(0, 2);
        if (run != s_picRun || tick < s_picTick || s_frameNo - s_picFrame > 12) {   // another move: nothing lies in its last picture
            s_picHave[0] = s_picHave[1] = false;
            s_picRun = run;
            s_picTick = tick;
            s_picStep = 1.0f;
        } else if (tick > s_picTick) {       // (the same tick drawn again starts from the same last picture)
            s_picStep = std::min(tick - s_picTick, 6.0f);
            s_picTick = tick;
            s_picCur ^= 1;
        }
        s_picFrame = s_frameNo;
        const int cur = s_picCur, last = cur ^ 1;
        // the scripts' numbers are a picture's of 30 a second; between two of ours `s_picStep` ticks of 60 went by
        const float e = 0.5f * s_picStep, s = std::min(layerF(1, 0), 0.95f);
        const float share = s > 0.0f && s_picHave[last] ? powf(s, e) : 0.0f;
        const float turn = layerF(1, 1) * e * 0.017453293f, size = powf(std::max(layerF(1, 2), 0.05f), e);
        float tint[4] = {1, 1, 1, aspect};
        if (share > 0.0f) for (int i = 0; i < 3; i++) tint[i] = std::max(0.0f, (1.0f - (1.0f - share) * (1.0f - s * layerF(2, i)) / (1.0f - s)) / share);
        const float mixv[4] = {share, cosf(turn), sinf(turn), 1.0f / size};
        glBindFramebuffer(GL_FRAMEBUFFER, s_picHistFbo[cur]);
        glUseProgram(s_picTrailProg);
        glUniform4fv(s_picTrailU[0], 1, rect);
        glUniform4fv(s_picTrailU[1], 1, mixv);
        glUniform4fv(s_picTrailU[2], 1, tint);
        layerPassTexture(0, s_layerScene);
        layerPassTexture(1, s_picHist[last]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        s_picHave[cur] = true;
        src = s_picHist[cur];
        display = 0.0f;
    }
    const float px = rect[0] + layerF(3, 0) * (rect[2] - rect[0]), py = rect[1] + layerF(3, 1) * (rect[3] - rect[1]);
    const float blur[4] = {px, py, std::min(layerF(3, 2), 1.0f), display};
    // (six moves ask for one step only, which would be one large ghost for half a second: they get the streaks of the others)
    const bool ghost = false;
    if ((bits & 2) && !ghost) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_picTmpFbo);
        glUseProgram(s_picBlurProg);
        glUniform4fv(s_picBlurU[0], 1, inside);
        glUniform4fv(s_picBlurU[1], 1, blur);
        layerPassTexture(0, src);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    if ((bits & ~1) || display == 0.0f) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_efbFbo);
        glEnable(GL_SCISSOR_TEST);
        const int sx0 = int(floorf(rect[0] * float(W) + 0.5f)), sx1 = int(floorf(rect[2] * float(W) + 0.5f));
        const int sy0 = int(floorf(rect[1] * float(H) + 0.5f)), sy1 = int(floorf(rect[3] * float(H) + 0.5f));
        glScissor(sx0, sy0, sx1 - sx0, sy1 - sy0);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        glUseProgram(s_picOutProg);
        const float how[4] = {bits & 2 ? layerF(3, 3) : 0.0f, ghost ? 1.0f : 0.0f, float(bits), aspect};
        const float apart[4] = {layerF(4, 0), layerF(4, 1), 0, 0};
        float col[12];
        for (int i = 0; i < 12; i++) col[i] = layerF(5 + i / 4, i % 4);
        glUniform4fv(s_picOutU[0], 1, inside);
        glUniform4fv(s_picOutU[1], 1, blur);
        glUniform4fv(s_picOutU[2], 1, how);
        glUniform4fv(s_picOutU[3], 1, apart);
        glUniform4fv(s_picOutU[4], 3, col);
        layerPassTexture(0, src);
        layerPassTexture(1, s_picTmp);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisable(GL_SCISSOR_TEST);
    }
    glBindVertexArray(s_vao);
    glActiveTexture(GL_TEXTURE0);
    glcInvalidate();
    s_drawGen++;
    static bool told = false;
    if (!told) logmsg("picture pass: the view is %.0f..%.0f by %.0f..%.0f of %dx%d", x0, x1, y0, y1, s_efbW, EFB_H);
    told = true;
}
