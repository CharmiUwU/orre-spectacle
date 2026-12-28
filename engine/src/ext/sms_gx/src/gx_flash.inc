// Not more than three flashes in any second (part of gx_render.cpp, after gx_picture.inc).
//
// The broadcasters' rule (ITU-R BT.1702): a flash is the light of more than a quarter of the picture going up and down
// again by a tenth of white or more, the darker side under .8 of it; more than three in a second are not to be shown.
// The newer games' scripts keep to it, the effects of this game can break it. So the frame that is about to be shown,
// with everything in it, is looked at here on 16 x 12 fields, on the graphics chip alone (nothing is read back):
//
//   mean   the frame's light (display values to the power of 2.2), 160 x 120: 16 samples each, at 640 x 480 every pixel
//   field  the mean light of each field, and its darkest and brightest since its last change as it was SHOWN: a field has got
//          lighter once it is brighter by .1 than its darkest, darker once it is darker by .1 than its brightest; the two take
//          turns (after a second without a change it may go either way)
//   ctrl   `part` = the fields that got lighter less those that got darker: up by more than 48 of the 192 since its lowest, and
//          the picture has got lighter; down by more than 48, darker. A thing that moves lights some fields as it leaves others:
//          no change. While the picture got lighter three times within the last second it may not do so again: it is shown at
//          the largest exposure at which it does not. As soon as there is room, or the picture does not ask for it any more, the
//          exposure goes back to 1, .02 of the display's values a frame and faster by as much as the picture's own light changes
//          (so at once at a cut).
//          In a few moves small flashes come so close before the great one that this one would have to be shown at half its light and
//          less. There the game asks for room (GXPC_FlashRoom, host/move_halves.inc): since a certain tick the picture may get lighter
//          only so many times, so that one of the small ones is held instead; or it may not get much lighter from one picture to the
//          next, so that what flickers stays near its darker side and what grows still grows.
//   out    the frame times the exposure, by blending; its four corners fall together while the exposure is 1, so that
//          with three flashes or fewer no pixel is touched
//
// COLO_FX_FLASH=0 turns it off, COLO_FX_FLASH_LOG=1 says
// when it acts (that reads four numbers back every frame: for tests only).
static GLuint s_flashMean, s_flashMeanFbo, s_flashField[2], s_flashFieldFbo[2], s_flashCtrl[2], s_flashCtrlFbo[2];
static GLuint s_flashSay, s_flashSayFbo;                    // four numbers as bytes, for the log
static GLuint s_flashMeanProg, s_flashFieldProg, s_flashCtrlProg, s_flashOutProg, s_flashSayProg;
static GLint s_flashMeanU, s_flashFieldU, s_flashCtrlU, s_flashRoomU;
static int s_flashCur = 0;
static uint32_t s_flashAt = 0;         // when it saw the last frame
extern "C" __attribute__((weak)) uint32_t VIGetRetraceCount(void);   // (the runtime's) 60 a second, however many frames the game shows
bool copyNotShown();                   // (gx_platform.cpp) the frame before this one stays: this one is neither counted nor dimmed
static bool s_flashRan = false, s_flashWanted = false;
static int s_flashMost = -1;           // the picture may get lighter so many times (-1: as often as the rule allows) ...
static int s_flashAgo = 0;             // ... since so many ticks ago. The game says it before every picture that it goes for, and the picture uses it up

enum { kFlashW = 16, kFlashH = 12, kFlashFine = 10, kFlashCtrl = 4 };

static const char* kFlashMeanFs = R"(#version 330 core
// quick arithmetic
uniform sampler2D u_tex;      // the frame to be shown
uniform vec4 u_step;          // a quarter of one of these pixels in the frame, 0..1; the first sample's place
out vec4 o_color;
void main() {
  vec2 at = floor(gl_FragCoord.xy) * 4.0 * u_step.xy + u_step.zw;
  vec3 sum = vec3(0.0);
  for (int i = 0; i < 16; i++) {
    vec3 c = textureLod(u_tex, at + vec2(float(i & 3), float(i >> 2)) * u_step.xy, 0.0).rgb;
    sum += c * (-0.008584 + c * (0.660832 + c * (0.618417 + c * (-0.389905 + c * 0.119332))));      // c to the power of 2.2, .0001 off at most
  }
  o_color = vec4(dot(sum, vec3(0.2126, 0.7152, 0.0722)) / 16.0);
}
)";
// A field: the darkest and brightest it was since its last change; 4 x the time of that change + which way it went + 1 (0: either); its light now.
#define FLASH_FIELD \
"const vec3 kExact = vec3(0.1, 0.1, 0.8), kCareful = vec3(0.092, 0.108, 0.792);   // so much lighter; so much darker; the darker side under this\n" \
"float change(vec4 q, float now, float light, vec3 least) {   // is the field, shown at this exposure, lighter (1) or darker (-1)?\n" \
"  float at = floor(q.z * 0.25), way = now - at > 60.0 ? 0.0 : q.z - 4.0 * at - 1.0, v = q.w * light;\n" \
"  return way >= 0.0 && q.y - v >= least.y && v < least.z ? -1.0 : way <= 0.0 && v - q.x >= least.x && q.x < 0.8 ? 1.0 : 0.0;\n" \
"}\n"
static const char* kFlashFieldFs = "#version 330 core\n" FLASH_FIELD R"(
uniform sampler2D u_mean;
uniform sampler2D u_field;    // a frame ago
uniform sampler2D u_ctrl;     // a frame ago
uniform vec4 u_time;          // now (60 a second), 1: begin anew, how far the exposure goes back by itself, when the last frame was
out vec4 o_color;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy);
  vec2 m = vec2(p) * 10.0 + 1.0, s = 1.0 / vec2(160.0, 120.0);
  float y = 0.0;
  for (int i = 0; i < 5; i++) {                    // (every sample is the mean of two by two)
    float x = m.x + 2.0 * float(i);
    y += textureLod(u_mean, vec2(x, m.y) * s, 0.0).r + textureLod(u_mean, vec2(x, m.y + 2.0) * s, 0.0).r + textureLod(u_mean, vec2(x, m.y + 4.0) * s, 0.0).r
       + textureLod(u_mean, vec2(x, m.y + 6.0) * s, 0.0).r + textureLod(u_mean, vec2(x, m.y + 8.0) * s, 0.0).r;
  }
  y = max(y / 25.0, 0.000001);
  vec4 q = texelFetch(u_field, p, 0);
  float light = exp2(2.2 * log2(texelFetch(u_ctrl, ivec2(3, 0), 0).x)), then = u_time.w, v = q.w * light, way = change(q, then, light, kExact);
  o_color = u_time.y > 0.5 ? vec4(y, y, 4.0 * u_time.x + 1.0, y) : way != 0.0 ? vec4(v, v, 4.0 * then + way + 1.0, y) : vec4(min(q.x, v), max(q.y, v), q.z, y);
}
)";
// 0: part, its lowest and highest since the picture's last change (fields), which way that went
// 1, 2: when the last eight changes were       3: the exposure (display values), when the picture last had to be held, whether it has to be now, the time
static const char* kFlashCtrlFs = "#version 330 core\n" FLASH_FIELD R"(
uniform sampler2D u_field;
uniform sampler2D u_was;      // a frame ago
uniform sampler2D u_ctrl;     // a frame ago
uniform vec4 u_time;
uniform vec2 u_room;          // since when, how often at most (0 to 2; 3: never much lighter than the picture before; -1: no such wish)
out vec4 o_color;
float changes(float light, vec3 least) {          // the fields that get lighter less those that get darker at this exposure
  float n = 0.0;
  for (int i = 0; i < 48; i++) {
    ivec2 p = ivec2(i & 15, i >> 4);
    n += change(texelFetch(u_field, p, 0), u_time.x, light, least) + change(texelFetch(u_field, p + ivec2(0, 3), 0), u_time.x, light, least)
       + change(texelFetch(u_field, p + ivec2(0, 6), 0), u_time.x, light, least) + change(texelFetch(u_field, p + ivec2(0, 9), 0), u_time.x, light, least);
  }
  return n;
}
void main() {
  vec4 a = texelFetch(u_ctrl, ivec2(0, 0), 0), t = texelFetch(u_ctrl, ivec2(1, 0), 0), o = texelFetch(u_ctrl, ivec2(2, 0), 0);
  vec4 e = texelFetch(u_ctrl, ivec2(3, 0), 0);
  if (u_time.y > 0.5) { a = vec4(0.0); t = o = vec4(-1000.0); e = vec4(1.0, -1000.0, 0.0, 0.0); }
  float now = u_time.x, shown = e.x, held = 0.0;
  bool first = shown > 0.9999 && now - e.y > 60.0;      // it begins at the very limits; from then on, for a second, it stays a little
  if (shown <= 0.9999) {                                // under them: the display's eight bits make the light another by up to .003
    vec2 moved = vec2(0.0, 0.000001);
    for (int i = 0; i < 192; i++) {
      ivec2 p = ivec2(i & 15, i >> 4);
      float y = texelFetch(u_field, p, 0).w, w = texelFetch(u_was, p, 0).w;
      moved += vec2(abs(y - w), max(y, w));
    }
    shown = min(1.0, shown + u_time.z + max(0.0, moved.x / moved.y - 0.05));
  }
  float light = exp2(2.2 * log2(shown));
  // six changes in the last second, and the next one goes up: the fourth time; or it went up as often as it may since the time the game says
  bool full = now - o.y < (first ? 60.0 : 62.0) || (u_room.y >= 0.0 && u_room.y < 2.5 && (u_room.y < 0.5 || (u_room.y < 1.5 ? t.y : t.w) >= u_room.x));
  if (a.w <= 0.0 && full) {
    float lo = 0.0, hi = light, tried = light;
    for (int k = 0; k < 11; k++) {                 // the largest exposure at which the picture does not get lighter
      bool edge = first && k == 0;
      if (changes(tried, edge ? kExact : kCareful) <= max(0.0, a.y + (edge ? 48.0 : 40.0) - a.x)) { lo = tried; if (k == 0) break; } else hi = tried;
      held = 1.0;
      tried = 0.5 * (lo + hi);
    }
    light = lo;
    if (held > 0.5) shown = exp2(log2(light) / 2.2);
  }
  if (u_room.y > 2.5) {                            // (the largest exposure at which not many fields get much lighter than they were shown a frame ago)
    float last = exp2(2.2 * log2(e.x)), lo = 0.0, hi = light, tried = light, less = 0.0;
    for (int k = 0; k < 11; k++) {
      float n = 0.0;
      for (int i = 0; i < 192; i++) {
        ivec2 p = ivec2(i & 15, i >> 4);
        float v = texelFetch(u_field, p, 0).w * tried, w = texelFetch(u_was, p, 0).w * last;
        n += v - w >= kCareful.x && w < 0.8 ? 1.0 : w - v >= kCareful.y && v < kCareful.z ? -1.0 : 0.0;
      }
      if (n <= 40.0) { lo = tried; if (k == 0) break; } else hi = tried;
      less = 1.0;
      tried = 0.5 * (lo + hi);
    }
    light = lo;
    if (less > 0.5) { held = 1.0; shown = exp2(log2(light) / 2.2); }
  }
  a.x += changes(light, kExact);                   // what the picture does as it is shown
  a.y = min(a.y, a.x);
  a.z = max(a.z, a.x);
  float way = a.z - a.x > 48.5 ? -1.0 : a.x - a.y > 48.5 ? 1.0 : 0.0;
  if (way != 0.0) {
    if (way == a.w) t.x = now;                     // (it goes on the same way: one change, that lasts longer)
    else { o = vec4(t.w, o.xyz); t = vec4(now, t.xyz); }
    a = vec4(a.xxx, way);
  }
  int at = int(gl_FragCoord.x);
  o_color = at == 0 ? a : at == 1 ? t : at == 2 ? o : vec4(shown, held > 0.5 ? now : e.y, held, now);
}
)";
static const char* kFlashOutVs = R"(#version 330 core
uniform sampler2D u_ctrl;
flat out float v_shown;
void main() {
  vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
  v_shown = texelFetch(u_ctrl, ivec2(3, 0), 0).x;
  gl_Position = v_shown >= 0.9999 ? vec4(2.0, 2.0, 0.0, 1.0) : vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
static const char* kFlashOutFs = R"(#version 330 core
flat in float v_shown;
out vec4 o_color;
void main() { o_color = vec4(vec3(v_shown), 1.0); }
)";
static const char* kFlashSayFs = R"(#version 330 core
uniform sampler2D u_ctrl;
out vec4 o_color;
void main() {
  vec4 a = texelFetch(u_ctrl, ivec2(0, 0), 0), s = texelFetch(u_ctrl, ivec2(3, 0), 0);
  float n = 0.0;              // changes in the last second
  for (int i = 0; i < 8; i++) if (s.w - texelFetch(u_ctrl, ivec2(1 + (i >> 2), 0), 0)[i & 3] < 60.0) n += 1.0;
  o_color = vec4(floor(s.x * 255.0 + 0.5), n, a.w + 1.0, s.z) / 255.0;
}
)";

static void flashPasses() {   // GL thread (with the layer's: layerPasses)
    s_flashMeanProg = compileProgram(kLayerQuadVs, kFlashMeanFs);
    s_flashFieldProg = compileProgram(kLayerQuadVs, kFlashFieldFs);
    s_flashCtrlProg = compileProgram(kLayerQuadVs, kFlashCtrlFs);
    s_flashOutProg = compileProgram(kFlashOutVs, kFlashOutFs);
    s_flashSayProg = compileProgram(kLayerQuadVs, kFlashSayFs);
}
static bool flashPrograms() {
    static int made = -1;
    if (made >= 0) return made != 0;
    glt::sync([] {
        auto slot = [](GLuint p, const char* name, int unit) {
            glUseProgram(p);
            glUniform1i(glGetUniformLocation(p, name), unit);
        };
        slot(s_flashMeanProg, "u_tex", 0);
        slot(s_flashFieldProg, "u_mean", 0);
        slot(s_flashFieldProg, "u_field", 1);
        slot(s_flashFieldProg, "u_ctrl", 2);
        slot(s_flashCtrlProg, "u_field", 0);
        slot(s_flashCtrlProg, "u_was", 1);
        slot(s_flashCtrlProg, "u_ctrl", 2);
        slot(s_flashOutProg, "u_ctrl", 0);
        slot(s_flashSayProg, "u_ctrl", 0);
        s_flashMeanU = glGetUniformLocation(s_flashMeanProg, "u_step");
        s_flashFieldU = glGetUniformLocation(s_flashFieldProg, "u_time");
        s_flashCtrlU = glGetUniformLocation(s_flashCtrlProg, "u_time");
        s_flashRoomU = glGetUniformLocation(s_flashCtrlProg, "u_room");
    });
    glcInvalidate();
    made = s_flashMeanProg && s_flashFieldProg && s_flashCtrlProg && s_flashOutProg && s_flashSayProg;
    if (!made) logmsg("flash limit: its programs could not be made");
    return made != 0;
}

static void flashFree() {
    if (!s_flashMean) return;
    const GLuint tex[] = {s_flashMean, s_flashField[0], s_flashField[1], s_flashCtrl[0], s_flashCtrl[1], s_flashSay};
    const GLuint fbo[] = {s_flashMeanFbo, s_flashFieldFbo[0], s_flashFieldFbo[1], s_flashCtrlFbo[0], s_flashCtrlFbo[1], s_flashSayFbo};
    glDeleteTextures(6, tex);
    glDeleteFramebuffers(6, fbo);
    s_flashMean = 0;
    s_flashRan = false;
}
static bool flashBuffers() {
    if (s_flashMean) return true;
    glActiveTexture(GL_TEXTURE0);
    bool ok = true;
    auto make = [&](GLuint& tex, GLuint& fbo, GLint ifmt, int w, int h, GLint filter = GL_NEAREST) {
        tex = layerTexture(ifmt, w, h, filter);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };
    make(s_flashMean, s_flashMeanFbo, GL_RGBA16F, kFlashW * kFlashFine, kFlashH * kFlashFine, GL_LINEAR);
    for (int i = 0; i < 2; i++) {
        make(s_flashField[i], s_flashFieldFbo[i], GL_RGBA32F, kFlashW, kFlashH);
        make(s_flashCtrl[i], s_flashCtrlFbo[i], GL_RGBA32F, kFlashCtrl, 1);
    }
    make(s_flashSay, s_flashSayFbo, GL_RGBA8, 1, 1);
    s_flashRan = false;
    if (!ok) {
        logmsg("flash limit: framebuffer incomplete");
        flashFree();
    }
    return ok;
}
// Room for a great flash that is to come: since `ago` ticks ago the picture may get lighter `most` times (0 to 2), or (3) it may not get much lighter from one
// picture to the next. It goes for the next picture that is shown; said every step as long as it is wanted.
extern "C" void GXPC_FlashRoom(int most, int ago) {
    s_flashMost = most;
    s_flashAgo = ago;
}
// The layer is ready (layerReady): from now on every frame is looked at.
static void flashReady() {
    s_flashWanted = layerEnv("COLO_FX_FLASH", 1.0f) != 0.0f && flashPrograms() && flashBuffers();
}
// what its passes draw into, said before the first of them
static void flashWishes(void (*wish)(GLuint fbo, GLuint prog)) {
    if (!s_flashWanted) return;
    layerPassState();
    wish(s_flashMeanFbo, s_flashMeanProg);
    wish(s_flashFieldFbo[0], s_flashFieldProg);
    wish(s_flashCtrlFbo[0], s_flashCtrlProg);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    wish(s_flashSayFbo, s_flashOutProg);          // (a frame to be shown is of the same kind)
    layerPassState();
}

// The frame `tex` is about to be shown. Called for every display copy, from the moment on that the layer is ready: the Z-Moves and the moves
// of the older games are not drawn in the layer, and what was shown in the second before an effect counts as well.
static void flashLimit(GLuint tex, int w, int h) {
    static const bool say = layerEnv("COLO_FX_FLASH_LOG", 0.0f) != 0.0f;
    if (!s_flashWanted || w < 256 || h < 192 || copyNotShown() || !flashBuffers()) return;
    const uint32_t kClock = 0x3FFFFF;             // (four times the clock is still a whole number to a float)
    const uint32_t clock = VIGetRetraceCount ? VIGetRetraceCount() : s_frameNo;
    const float now = float(clock & kClock), then = float(s_flashAt & kClock);
    const bool anew = !s_flashRan || clock - s_flashAt > 60 || now < then;
    const float time[4] = {now, anew ? 1.0f : 0.0f, 0.02f * std::min(now - then, 3.0f), then};
    const int last = s_flashCur, cur = s_flashCur ^ 1;
    s_flashCur = cur;
    s_flashAt = clock;
    s_flashRan = true;
    layerPassState();
    auto pass = [](GLuint fbo, int pw, int ph, GLuint prog) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, pw, ph);
        glUseProgram(prog);
    };
    pass(s_flashMeanFbo, kFlashW * kFlashFine, kFlashH * kFlashFine, s_flashMeanProg);
    // four by four samples a pixel: at 640 x 480 its four by four pixels, at more than that each between four of them
    const float sx = 0.25f / float(kFlashW * kFlashFine), sy = 0.25f / float(kFlashH * kFlashFine), odd = (w / 640) % 2 && w > 640 ? 0.5f : 0.0f;
    const float step[4] = {sx, sy, 0.5f * sx + odd / float(w), 0.5f * sy + odd / float(h)};
    glUniform4fv(s_flashMeanU, 1, step);
    layerPassTexture(0, tex);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    pass(s_flashFieldFbo[cur], kFlashW, kFlashH, s_flashFieldProg);
    glUniform4fv(s_flashFieldU, 1, time);
    layerPassTexture(0, s_flashMean);
    layerPassTexture(1, s_flashField[last]);
    layerPassTexture(2, s_flashCtrl[last]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    pass(s_flashCtrlFbo[cur], kFlashCtrl, 1, s_flashCtrlProg);
    glUniform4fv(s_flashCtrlU, 1, time);
    glUniform2f(s_flashRoomU, float((clock - uint32_t(s_flashAgo)) & kClock), float(s_flashMost));
    s_flashMost = -1;
    layerPassTexture(0, s_flashField[cur]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    // the exposure
    glBindFramebuffer(GL_FRAMEBUFFER, s_tmpFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glViewport(0, 0, w, h);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glUseProgram(s_flashOutProg);
    layerPassTexture(0, s_flashCtrl[cur]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (say) {
        static uint32_t since = 0;
        static int least = 255;
        pass(s_flashSayFbo, 1, 1, s_flashSayProg);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        uint8_t b[4] = {255, 0, 0, 0};
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, b);
        if (b[0] < 255) {
            if (!since) {
                since = s_frameNo;
                least = 255;
                logmsg("flash limit: frame %u: %d changes of light in the last second, held at %.2f", s_frameNo, b[1], b[0] / 255.0);
            }
            least = std::min(least, int(b[0]));
        } else if (since) {
            logmsg("flash limit: frame %u: let go after %u frames, the darkest at %.2f", s_frameNo, s_frameNo - since, least / 255.0);
            since = 0;
        }
    }
    glBindVertexArray(s_vao);
    glActiveTexture(GL_TEXTURE0);
    glcInvalidate();
}
