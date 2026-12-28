// The particle layer (part of gx_render.cpp).
//
// The battle effects taken from the newer games were made for a renderer that blends in linear light in a frame that
// goes past white, that lets a particle fade out where it meets the scene behind it, that bends the picture behind a
// particle, and whose materials are small programs. The EFB can do none of it: 8 bits, display space, a hard depth
// test, sixteen TEV stages. So while the game's stream says so (GXPC_Layer: the port-only words from XF 0x1200), draws
// go through one program of their own into a half-float copy of the frame, in linear light, that shares the EFB's own
// depth buffer. The first draw, copy, clear or read that is not the layer's puts it back into the EFB: light past
// white rolls off through a soft shoulder and glows a little around itself; pixels no particle touched keep their
// bytes. Nothing has to mark the end of a layer, and layers and ordinary draws keep the game's order.
//
// The words (gx_internal.h XF_LAYER_BASE): [0] 1: the next draws are the layer's; [2] not 0: the draws of a pass in which something bends
// the picture, another number for each such pass; [4 + 4 i ...] vec4 i of u_m:
//   0  blend (0 over, 1 add, 2 subtract, 3 multiply, 4 screen, 5 premultiplied), flags (1 opaque: no blending,
//      2 alpha test, 4 writes depth, 8 no depth test, 16 its colour may be negative, 512 the Pokemon stay whole in the picture it
//      bends: 21-24 where they stand, 29 up and the most they waver by), alpha reference,
//      bits: 1 2 4 texture slots present, 8 the vertices have a colour
//   1  colour process, alpha process, shader (0 plain, 1 refraction, 2 distortion, 3 a lamp's light on the scene: 19 its
//      light, the world units in a metre, 20 its place, its reach), the program (0: this combiner, 1.. one that has a
//      text of its own: gx_layer_programs.inc)
//   2  colour input of slots 0-2, of the vertex colour      3  alpha input of slots 0-2, of the vertex colour
//   4  colour blend of slots 1, 2, alpha blend of slots 1, 2
//   5  what slots 0-2 hold (0 linear light, 1 display values, 2 square them, 3 both), 1: a mesh (2: it sways, 3: it melts), one particle a draw
//      (its constants in 10-18, its matrix in 25-27)
//   6  highest mip level of slots 0-2, fade against the scene on
//   7  that fade's distance, what a custom program does last (bits: 1 no colour below 0, 2 a light's shade, 4 no brighter
//      than, 8 the sun's light and shade, 16 a colour over all), -, how much nearer the eye the depth test sees it (world
//      units along the view axis)
//   8  distortion x, y, the distance at which the bent picture is bent by just that (0: any), fresnel on
//   9  fresnel's two edges, sphere mapped slots (bits), vertex colour blend
//   10-15  the uv matrix of slots 0-2 (rows; w of the first row: the mesh's second uv set)
//   16 colour 0, alpha 0   17 colour 1, alpha 1   18 distortion's present strength, fade, vertex alpha blend, depth pull
//      (a share of the view distance; 0: none)
//   19 a mesh's way (camera space, length 1) and how much longer it is along it (0: not), 20 its centre
//   25-27 the mesh's matrix into the camera's space (rows)
//   and only for a program of its own (or what a custom program does last): 21 age, life, age / life, 22 the particle's
//   randoms, 23 how bright at most, the colour in the sun's shade (for a program of its own: the scene's sun), 24 the colour
//   over all, 28 its light in the camera's space (for a program of its own: its emitter's place) and the world units in one
//   of the source's, 29-31 the camera's right, up and back in the source's world, w: the three numbers of the param curve
//   after them the 40 numbers of its block (u_k)
// Without 5.w a quad's vertices carry them: texture coordinates 0-2 the slots', 3-4 colour 0, 5-6 colour 1, 7 strength,
// fade; the normal of a program of its own holds the param curve's other two numbers and age / life (+ 2: seen from behind).
//
// The maths are the effect programs' own (NintendoWare VFX): read from the packs and compared with them, number by number.
enum { kLayerVecs = 32, kLayerNums = 40 };

static bool s_layerOpen = false;
static bool s_layerBroken = false;     // its buffers could not be made: the draws go on as nothing
static int s_layerW = 0, s_layerH = 0, s_layerMsaa = -1;
static GLuint s_layerFbo, s_layerColor, s_layerMsColor, s_layerResolveFbo;   // the half-float frame
static GLuint s_layerCopyFbo, s_layerScene, s_layerDepth;                     // the frame as it was when the layer began
enum { kGlowLevels = 6 };
static GLuint s_glowTex[kGlowLevels], s_glowFbo[kGlowLevels];
static int s_glowW[kGlowLevels], s_glowH[kGlowLevels];
static GLuint s_layerInProg, s_layerOutProg, s_layerFloorProg, s_glowDownProg, s_glowUpProg;
static GLint s_layerOutUParam, s_layerOutURcp, s_glowDownURcp, s_glowDownUFirst, s_glowUpURcp, s_glowUpUGain;
static uint32_t s_layerDraws = 0, s_layerCount = 0;
static GLuint s_layerAgainFbo, s_layerAgain, s_layerAgainProg;                // the picture as a later pass finds it
static uint32_t s_layerAgainPass = 0, s_layerAgainAt = 0;                     // (the pass it was taken for, and after how many draws)
static bool s_layerBelow = false;      // a draw may have taken light below black: the games' frames cannot hold that

static inline bool layerWanted() { return g_layerReg[0] == 1u; }
static inline float layerF(int vec, int k) {
    float f;
    memcpy(&f, &g_layerReg[4 + 4 * vec + k], 4);
    return f;
}

static const char* kLayerVs = R"(
layout(std140) uniform XFBlock { uvec4 xf[184]; };
uniform vec4 u_proj[2];
uniform vec4 u_vfix[3];
uniform vec4 u_vp[2];
uniform vec2 u_efb;
uniform vec4 u_m[32];
in vec3 a_pos; in vec3 a_nrm; in vec4 a_clr0;
in vec2 a_tex0; in vec2 a_tex1; in vec2 a_tex2; in vec2 a_tex3;
in vec2 a_tex4; in vec2 a_tex5; in vec2 a_tex6; in vec2 a_tex7;
in uvec3 a_mtx;
out vec4 v_p0; out vec4 v_p1; out vec4 v_p2; out vec4 v_vc;
out vec4 v_uva; out vec2 v_uvb; out vec3 v_nrm; out vec3 v_pos;
#ifdef OWN
out vec3 v_par; out vec3 v_when;
#endif
#ifdef CORNERS
uniform vec4 u_k[10];
out vec2 v_lit;
#endif
float X(int i) { return uintBitsToFloat(xf[i >> 2][i & 3]); }
vec4 R4(int w) { return vec4(X(w), X(w + 1), X(w + 2), X(w + 3)); }
vec2 slotUv(int s, vec2 a, vec2 b) {
  vec4 r0 = u_m[10 + 2 * s], r1 = u_m[11 + 2 * s];
  vec3 t = vec3(r0.w > 0.5 ? b : a, 1.0);
  return vec2(dot(r0.xyz, t), dot(r1.xyz, t));
}
void main() {
  bool mesh = u_m[5].w > 0.5;
  vec4 p = vec4(a_pos, 1.0);
  vec4 r0, r1, r2;
  if (mesh) { r0 = u_m[25]; r1 = u_m[26]; r2 = u_m[27]; }
  else {
    int pm = int(a_mtx.x & 255u);
    r0 = R4(pm * 4); r1 = R4(pm * 4 + 4); r2 = R4(pm * 4 + 8);
  }
  vec3 vpos = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
  vec3 line = vpos;
  if (mesh && u_m[19].w != 0.0) {   // longer along its way, by its speed
    vec3 q = vpos - u_m[20].xyz;
    float l = length(q);
    if (l > 1e-9) vpos += u_m[19].xyz * (u_m[19].w * dot(q, u_m[19].xyz) / l);
  }
  // the source's programs only turn a normal, whatever the sizes along the axes are: the matrix's columns at length 1
  vec3 cx = vec3(r0.x, r1.x, r2.x), cy = vec3(r0.y, r1.y, r2.y), cz = vec3(r0.z, r1.z, r2.z);
  vec3 n = cx * (a_nrm.x / max(length(cx), 1e-12)) + cy * (a_nrm.y / max(length(cy), 1e-12)) + cz * (a_nrm.z / max(length(cz), 1e-12));
  v_nrm = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, 0.0, 1.0);
  if (mesh && u_m[7].z > 0.5) vpos -= line * min(u_m[7].w / max(length(u_m[20].xyz), 1e-9), 0.98);   // nearer along this corner's own line to the eye, by the share the centre moves
  if (u_m[5].w > 2.5) {             // it melts: its red corners sink to the floor, all of it by a step more or less each tick
    vec3 up = u_m[24].xyz;
    vpos += up * ((dot(vpos, up) - u_m[24].w) * (clamp(1.0 - u_m[20].w * a_clr0.r, 0.0, 1.0) - 1.0) + u_m[21].w);
  } else if (u_m[5].w > 1.5) {      // it sways: every corner along its normal, in waves
    vec3 d = u_m[24].xyz * (u_m[29].xyz * v_nrm.x + u_m[30].xyz * v_nrm.y + u_m[31].xyz * v_nrm.z);
    d *= u_m[28].w * (sin(u_m[20].w - u_m[23].w * dot(u_m[31].xyz, a_nrm)) + sin(u_m[21].w - u_m[24].w * a_tex0.y));
    vpos += vec3(dot(u_m[29].xyz, d), dot(u_m[30].xyz, d), dot(u_m[31].xyz, d));
  }
  v_pos = vpos;
  vec4 clip;
  if (u_proj[1].z == 0.0) {
    vec4 vp4 = vec4(vpos, 1.0);
    vec3 cpos = vec3(dot(u_vfix[0], vp4), dot(u_vfix[1], vp4), dot(u_vfix[2], vp4));
    clip = vec4(u_proj[0].x * cpos.x + u_proj[0].y * cpos.z, u_proj[0].z * cpos.y + u_proj[0].w * cpos.z,
                u_proj[1].x * cpos.z + u_proj[1].y, -cpos.z);
    // the depth the test sees may stand nearer the eye than the picture does (never past the near plane)
    float pull = u_m[18].w > 0.0 ? u_m[18].w : 1.0;
    float nearer = u_m[7].z > 0.5 ? 0.0 : u_m[7].w;
    if (pull != 1.0 || nearer != 0.0) {
      float near = u_proj[1].y / (1.0 - u_proj[1].x);
      float z = min(vpos.z * pull + nearer, near * 1.001);
      // (a corner at or behind the eye keeps the straight line: with a depth of its own the clipping took nearly the whole
      // triangle away, so a beam that passes the camera was not drawn at all)
      clip.z = vpos.z < near ? clip.w * (u_proj[1].x * z + u_proj[1].y) / -z : u_proj[1].x * cpos.z + u_proj[1].y / pull;
    }
  } else {
    clip = vec4(u_proj[0].x * vpos.x + u_proj[0].y, u_proj[0].z * vpos.y + u_proj[0].w, u_proj[1].x * vpos.z + u_proj[1].y, 1.0);
  }
  gl_Position.x = ((u_vp[1].x - 342.0) * clip.w + u_vp[0].x * clip.x) * (2.0 / u_efb.x) - clip.w;
  gl_Position.y = ((u_vp[1].y - 342.0) * clip.w + u_vp[0].y * clip.y) * (2.0 / u_efb.y) - clip.w;
  float zw = u_vp[1].z * clip.w + u_vp[0].z * clip.z;
  gl_Position.z = zw * (2.0 / 16777215.0) - clip.w;
  gl_Position.w = clip.w;
  // A mesh that passes the lens is cut just before the eye and not at the game's near plane, a tenth of a unit off: the wall of a beam ended
  // there in a straight edge right through the picture (Core Enforcer). What lies nearer than that plane gets its depth (GL_DEPTH_CLAMP is on).
  // A card keeps the near plane: one that flies through the lens would fill half of the picture (Sky Attack's streaks). So does what bends
  // the picture behind it: it bends the more, the nearer it is
  bool atEye = mesh && u_proj[1].z == 0.0 && !(u_m[1].z > 0.5 && u_m[1].z < 1.5);
  gl_ClipDistance[0] = atEye ? clip.w - 0.001 : clip.z + clip.w;
  gl_ClipDistance[1] = -clip.z;
  v_vc = a_clr0;
#ifdef OWN
  if (mesh) { v_par = vec3(u_m[29].w, u_m[30].w, u_m[31].w); v_when = vec3(u_m[21].xz, 0.0); }
  else {   // the normal's place holds other numbers: the pixels find it themselves
    v_par = vec3(a_tex7.x, a_nrm.xy);
    float back = floor(a_nrm.z * 0.5 + 0.25);   // (0 seen from its front, 1 from behind, 2 it faces the view's plane, though its speed draws it aslant)
    v_when = vec3(0.0, a_nrm.z - 2.0 * back, back);
    v_nrm = vec3(0.0);
  }
#ifdef DOME
  if (!mesh) {   // a card lit as if it bulged: its corners bring a normal each
    v_par = vec3(a_tex7.x, 0.0, 0.0); v_when = vec3(0.0);
    v_nrm = vec3(dot(r0.xyz, a_nrm), dot(r1.xyz, a_nrm), dot(r2.xyz, a_nrm));
  }
#endif
#endif
#ifdef CORNERS
  // these programs work the light out at the corners, floor and all, and spread the result (a flat card's normal is found by its pixels)
  v_lit = vec2(-1.0);
  if (dot(v_nrm, v_nrm) > 1e-12) {
    vec3 wn = normalize(u_m[29].xyz * v_nrm.x + u_m[30].xyz * v_nrm.y + u_m[31].xyz * v_nrm.z);
    vec3 L = LIGHT;
    L = dot(L, L) > 1e-18 ? normalize(L) : vec3(0.0);   // (without a light the source ends at its floor, 0.3)
    v_lit = vec2(clamp(max(-dot(wn, L), 0.3), 0.0, 1.0), clamp(dot(wn, L), 0.0, 1.0));
  }
#endif
  if (mesh) {
    v_p0 = u_m[16]; v_p1 = u_m[17]; v_p2 = vec4(u_m[18].xy, 0.0, 0.0);
    if (u_m[8].w > 0.5 && u_m[8].w < 1.5) {   // the edge fade of kind 1 is a number of the corners, spread between them
      float w = u_m[9].y - u_m[9].x, f = clamp((abs(dot(v_nrm, normalize(vpos))) - u_m[9].x) / (abs(w) > 1e-5 ? w : 1e-5), 0.0, 1.0);
      v_p2.z = f * f * (3.0 - 2.0 * f);
    }
    v_uva = vec4(slotUv(0, a_tex0, a_tex1), slotUv(1, a_tex0, a_tex1));
    v_uvb = slotUv(2, a_tex0, a_tex1);
    if (u_m[9].z > 0.5) {   // the picture of a ball as this corner mirrors it, in the uv's place
      vec3 nb = vec3(v_nrm.xy, clamp(v_nrm.z, 0.2, 1.0)), R = reflect(normalize(vpos), nb);
      float M = 2.0 * sqrt(R.x * R.x + R.y * R.y + (R.z + 1.0) * (R.z + 1.0));
      vec2 at = vec2(R.x / M + 0.5, 0.5 - R.y / M);
      if (mod(u_m[9].z, 2.0) > 0.5) v_uva.xy = vec2(dot(u_m[10].xyz, vec3(at, 1.0)), dot(u_m[11].xyz, vec3(at, 1.0)));
      if (mod(floor(u_m[9].z / 2.0), 2.0) > 0.5) v_uva.zw = vec2(dot(u_m[12].xyz, vec3(at, 1.0)), dot(u_m[13].xyz, vec3(at, 1.0)));
      if (u_m[9].z > 3.5) v_uvb = vec2(dot(u_m[14].xyz, vec3(at, 1.0)), dot(u_m[15].xyz, vec3(at, 1.0)));
    }
  } else {
    v_p0 = vec4(a_tex3, a_tex4); v_p1 = vec4(a_tex5, a_tex6); v_p2 = vec4(a_tex7, 0.0, 0.0);
    v_uva = vec4(a_tex0, a_tex1);
    v_uvb = a_tex2;
  }
}
)";

static const char* kLayerFsHead = R"(
in vec4 v_p0; in vec4 v_p1; in vec4 v_p2; in vec4 v_vc;
in vec4 v_uva; in vec2 v_uvb; in vec3 v_nrm; in vec3 v_pos;
uniform sampler2D u_tex[8];
uniform sampler2D u_scene;   // the frame behind, display values
uniform sampler2D u_depth;   // its depth
uniform vec4 u_m[32];
uniform vec4 u_frame;        // 1 / size, projection z scale and offset
uniform vec4 u_seen;         // the view's rectangle in the frame: below it lie lines nobody sees, with old pictures in them
uniform vec4 u_vp[2];
out vec4 o_color;
vec3 lin(vec3 c) { return exp2(2.2 * log2(max(c, vec3(0.0)))); }   // c to the power of 2.2 (Metal's pow does the same, but takes the chip many times as long)
bool bit(float v, float b) { return mod(floor(v / b), 2.0) > 0.5; }
vec4 held(float how, vec4 t) {
  if (how > 3.5) return vec4((t.rg * 255.0 - 128.0) / 127.0, t.ba);      // signed numbers (byte = 128 + 127 v)
  if (how > 2.5) { vec3 l = lin(t.rgb); return vec4(l * l, t.a); }
  if (how > 1.5) return vec4(t.rgb * t.rgb, t.a);
  if (how > 0.5) return vec4(lin(t.rgb), t.a);
  return t;
}
vec3 colourIn(float m, vec4 t) {
  if (m < 0.5) return t.rgb;
  if (m < 1.5) return vec3(1.0);
  if (m < 2.5) return vec3(1.0) - t.rgb;
  if (m < 3.5) return t.aaa;
  return vec3(1.0 - t.a);
}
float alphaIn(float m, vec4 t) {
  if (m < 0.5) return t.a;
  if (m < 1.5) return t.r;
  if (m < 2.5) return 1.0;
  if (m < 3.5) return 1.0 - t.a;
  return 1.0 - t.r;
}
vec3 op3(float o, vec3 a, vec3 b) { return o < 0.5 ? a * b : o < 1.5 ? a + b : a - b; }
float op1(float o, float a, float b) { return o < 0.5 ? a * b : o < 1.5 ? a + b : a - b; }
vec2 sphere(int s, vec2 m) {
  vec4 r0 = u_m[10 + 2 * s], r1 = u_m[11 + 2 * s];
  return vec2(dot(r0.xyz, vec3(m, 1.0)), dot(r1.xyz, vec3(m, 1.0)));
}
// the camera's space into the world's and back
vec3 toWorld(vec3 v) { return u_m[29].xyz * v.x + u_m[30].xyz * v.y + u_m[31].xyz * v.z; }
vec3 toCamera(vec3 v) { return vec3(dot(u_m[29].xyz, v), dot(u_m[30].xyz, v), dot(u_m[31].xyz, v)); }
// the scene's distance from the eye at a pixel of the depth buffer
float sceneDist(ivec2 at) {
  float z = texelFetch(u_depth, at, 0).r * 16777215.0;
  float ndc = (z - u_vp[1].z) / u_vp[0].z;            // clip z / clip w, -1 (near) to 0 (far)
  float d = ndc + u_frame.z;
  return abs(d) > 1e-9 ? u_frame.w / d : 1e9;         // = -view z
}
float fresnelFade(vec3 N, vec3 V) {
  if (u_m[8].w < 0.5) return 1.0;
  if (u_m[8].w < 1.5 && u_m[5].w > 0.5) return v_p2.z;   // (a mesh's of kind 1: found at its corners)
  float w = u_m[9].y - u_m[9].x;
  float f = clamp((abs(dot(N, V)) - u_m[9].x) / (abs(w) > 1e-5 ? w : 1e-5), 0.0, 1.0);
  return f * f * (3.0 - 2.0 * f);
}
// how far the scene lies behind the depth this pixel is tested at (the pulled and shifted one)
float roomBehind() { return sceneDist(ivec2(gl_FragCoord.xy)) + v_pos.z * (u_m[18].w > 0.0 ? u_m[18].w : 1.0) + (u_m[7].z > 0.5 ? 0.0 : u_m[7].w); }
float softFade() {
  if (u_m[6].w < 0.5) return 1.0;
  return clamp(roomBehind() / max(u_m[7].x, 1e-4), 0.0, 1.0);
}
void finish(vec3 col, float al) {
  vec4 m0 = u_m[0];
  if (bit(m0.y, 2.0) && al <= m0.z) discard;
  if (bit(m0.y, 1.0)) { o_color = vec4(max(bit(m0.y, 64.0) ? col * al : col, vec3(0.0)), 1.0); return; }
  if (al <= 0.0) discard;
  if (m0.x > 2.5 && m0.x < 3.5) o_color = vec4(mix(vec3(1.0), col, al), 1.0);        // multiply
  else if (m0.x > 3.5 && m0.x < 4.5) o_color = vec4(min(col * al, vec3(1.0)), al);   // screen
  else o_color = vec4(col, al);
}
)";
// the combiner most emitters use
static const char* kLayerFsMain = R"(
// A lamp: what it adds is the scene's own colour, lit once more. How the scene's faces stand is read from its depth: each way
// from the neighbour that lies nearer in depth, so that no edge between two things counts as a face.
void lamp() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec2 ray = v_pos.xy / max(-v_pos.z, 1e-6), rx = dFdx(ray) * 2.0, ry = dFdy(ray) * 2.0;
  float d = sceneDist(at);
  vec3 P = vec3(ray * d, -d), L = u_m[20].xyz - P;
  float q = dot(L, L) / (u_m[20].w * u_m[20].w);
  if (q >= 1.0) discard;
  float l = sceneDist(at - ivec2(2, 0)), r = sceneDist(at + ivec2(2, 0)), b = sceneDist(at - ivec2(0, 2)), t = sceneDist(at + ivec2(0, 2));
  vec3 X = abs(l - d) < abs(r - d) ? P - vec3((ray - rx) * l, -l) : vec3((ray + rx) * r, -r) - P;
  vec3 Y = abs(b - d) < abs(t - d) ? P - vec3((ray - ry) * b, -b) : vec3((ray + ry) * t, -t) - P;
  vec3 N = cross(X, Y);
  N *= (dot(N, P) > 0.0 ? -1.0 : 1.0) / max(length(N), 1e-20);
  float side = 0.5 + 0.5 * dot(N, L) / max(length(L), 1e-6);            // (light goes round a little: the models have few faces)
  float fall = 1.0 - q * q, near = dot(L, L) / (u_m[19].w * u_m[19].w);
  vec3 was = lin(texelFetch(u_scene, at, 0).rgb);
  float y = max(was.r, max(was.g, was.b)), room = max(1.0 - y, 0.0);
  // the scene's own paint, out of a picture that is already lit: what is dark is not all paint
  vec3 add = was * pow(max(y, 1e-4), -0.3) * u_m[19].rgb * (0.3183 * side * side * fall * fall / (near + 0.25));
  float m = max(add.r, max(add.g, add.b));
  if (m < 0.0005) discard;
  add *= room * (1.0 - exp(-m / max(room, 1e-3))) / m;                  // (it alone burns nothing white)
  o_color = vec4(add, 1.0);
}
// The Pokemon in the picture (21-24): how far the one reaches that the scene shows at a pixel, seen along `ray`, 0: none of them.
float bodyHere(vec3 P, vec4 b) {
  vec3 v = P - b.xyz;
  float h = dot(v, u_m[29].xyz);
  return b.w > 0.0 && h > 0.0 && dot(v, v) - h * h < b.w * b.w ? b.w : 0.0;
}
float bodyAt(ivec2 at, vec2 ray) {
  float d = sceneDist(at);
  vec3 P = vec3(ray * d, -d);
  return max(max(bodyHere(P, u_m[21]), bodyHere(P, u_m[22])), max(bodyHere(P, u_m[23]), bodyHere(P, u_m[24])));
}
void main() {
  vec4 m0 = u_m[0], m1 = u_m[1];
  if (m1.z > 2.5) { lamp(); return; }
  float strength = v_p2.x;
  vec2 uv0 = v_uva.xy, uv1 = v_uva.zw, uv2 = v_uvb;
  vec3 N = dot(v_nrm, v_nrm) > 0.0 ? normalize(v_nrm) : vec3(0.0, 0.0, 1.0);
  vec3 V = normalize(-v_pos);
  bool has0 = bit(m0.w, 1.0), has1 = bit(m0.w, 2.0), has2 = bit(m0.w, 4.0);
  vec4 t0 = has0 ? texture(u_tex[0], uv0) : vec4(1.0);
  bool alone = m1.z > 1.5 && has0 && !has1;   // (no slot 1 to bend: slot 0 itself is drawn, as input * 2 - 1)
  if (m1.z > 1.5 && has0) {          // slot 0 bends slot 1
    vec4 h = held(u_m[5].x, t0);
    uv1 += (vec2(colourIn(u_m[2].x, h).r, alphaIn(u_m[3].x, h)) * 2.0 - 1.0) * u_m[8].xy * strength;
  } else if (m1.z > 1.5) {
    uv1 += 0.5 * u_m[8].xy * strength;   // (an empty slot 0 moves it by a fixed half: 705)
  }
  vec4 t1 = has1 ? texture(u_tex[1], uv1) : vec4(1.0);
  vec4 t2 = has2 ? texture(u_tex[2], uv2) : vec4(1.0);

  // the slots, one after the other; nothing is clamped between them
  vec3 c = vec3(1.0);
  float a = 1.0;
  bool bc = false, ba = false;
  if (has0 && (m1.z < 0.5 || alone)) {
    t0 = held(u_m[5].x, t0);
    c = colourIn(u_m[2].x, t0);
    a = alphaIn(u_m[3].x, t0);
    if (alone) { c = c * 2.0 - 1.0; a = a * 2.0 - 1.0; }
    bc = ba = true;
  } else if (has0 && m1.z < 1.5) {   // the picture behind, bent, stands in slot 0's place
    vec4 h = held(u_m[5].x, t0);
    vec2 push = (colourIn(u_m[2].x, h).rg * 2.0 - 1.0) * u_m[8].xy * strength * alphaIn(u_m[3].x, h);
    if (u_m[8].z > 0.0) push *= u_m[8].z / max(-v_pos.z, 1e-3);       // (the farther, the less)
    if (bit(m0.y, 32.0)) {
      if (has1) push *= alphaIn(u_m[3].y, t1);
      if (has2) push *= alphaIn(u_m[3].z, t2);
    }
    if (bit(m0.y, 512.0)) {        // a body, and what would be taken from one, moves by a small part of its reach at most, all of the card alike: nothing is torn
      float w = max(-v_pos.z, 1e-3);
      vec2 ray = v_pos.xy / w, rx = dFdx(ray), ry = dFdy(ray);
      vec2 to = clamp(gl_FragCoord.xy * u_frame.xy + push, u_seen.xy, u_seen.zw) / u_frame.xy - gl_FragCoord.xy;
      float r = max(bodyAt(ivec2(gl_FragCoord.xy), ray), bodyAt(ivec2(gl_FragCoord.xy + to), ray + rx * to.x + ry * to.y));
      vec2 most = abs(u_m[8].xy * strength) / u_frame.xy * vec2(length(rx), length(ry)) * (u_m[8].z > 0.0 ? u_m[8].z : w);   // (the farthest that this card moves anything, as a length there)
      if (r > 0.0) push *= min(1.0, u_m[29].w * r / max(max(most.x, most.y), 1e-6));
    }
    c = lin(texture(u_scene, clamp(gl_FragCoord.xy * u_frame.xy + push, u_seen.xy, u_seen.zw)).rgb);
    bc = ba = true;                  // (its alpha counts as 1: a slot that is added to it, or taken from it, finds that 1)
  } else if (has0 && !has1) {        // (slot 0 bends nothing: it is drawn itself)
    vec4 h = held(u_m[5].x, t0);
    c = colourIn(u_m[2].x, h) * 2.0 - 1.0;
    a = alphaIn(u_m[3].x, h) * 2.0 - 1.0;
    bc = ba = true;
  }
  if (has1) {
    t1 = held(u_m[5].y, t1);
    vec3 ci = colourIn(u_m[2].y, t1);
    float ai = alphaIn(u_m[3].y, t1);
    c = bc ? op3(u_m[4].x, c, ci) : ci;
    a = ba ? op1(u_m[4].z, a, ai) : ai;
    bc = ba = true;
  }
  if (has2) {
    t2 = held(u_m[5].z, t2);
    vec3 ci = colourIn(u_m[2].z, t2);
    float ai = alphaIn(u_m[3].z, t2);
    c = bc ? op3(u_m[4].y, c, ci) : ci;
    a = ba ? op1(u_m[4].w, a, ai) : ai;
  }

  // the particle's two colours and alphas, the mesh's own colour
  vec3 C0 = v_p0.rgb, C1 = v_p1.rgb;
  float A0 = v_p0.a, A1 = v_p1.a;
  vec3 col = m1.x < 0.5 ? C0 : m1.x < 1.5 ? c * C0 : m1.x < 2.5 ? mix(C1, C0, c) : c * C0 + C1;
  if (bit(m0.w, 8.0)) {
    col = op3(u_m[9].w, col, colourIn(u_m[2].w, v_vc));
    a = op1(u_m[18].z, a, alphaIn(u_m[3].w, v_vc));
  }
  float al;
  if (m1.y < 0.5) al = a * A0;
  else if (m1.y < 1.5) al = a * A0 * A1;
  else if (m1.y < 2.5) al = (a + A0) * 2.0 - 2.0;
  else if (m1.y < 3.5) al = (a - A0) * A1;
  else al = clamp((a - A0) * 4.0, 0.0, 1.0) * A1;
  al = clamp(al, 0.0, 1.0);
  float last = u_m[7].y;
  if (last > 0.5) {
    if (bit(last, 16.0)) col *= u_m[24].rgb;
    if (bit(last, 2.0)) col *= clamp(max(-dot(u_m[28].xyz, N), 0.3), 0.0, 1.0);
    if (bit(last, 8.0)) {
      float lit = clamp(max(-dot(u_m[28].xyz, N), 0.3), 0.0, 1.0), back = clamp(dot(u_m[28].xyz, N), 0.0, 1.0);
      col = mix(col * lit, u_m[23].yzw, back);
    }
    if (bit(last, 1.0)) col = max(col, vec3(0.0));
  }
  // (the edge fade takes a mesh's normal as it comes between the corners, shorter than 1)
  al *= fresnelFade(dot(v_nrm, v_nrm) > 0.0 ? v_nrm : N, V) * softFade() * v_p2.y;
  if (bit(last, 4.0)) {              // its brightness has a limit, as it goes out
    float g = bit(m0.y, 128.0) ? max(al, 1e-6) : 1.0, y = g * dot(col, vec3(0.299, 0.587, 0.114));
    col += (min(y, u_m[23].x) - y) / g;
  }

  finish(col, al);
}
)";
// The programs that have a text of their own (gx_layer_programs.inc): the names those texts use, then the text, then what
// of the common ending it has. Directions and places are the source's world's, lengths its units.
static const char* kLayerFsOwn = R"(
in vec3 v_par; in vec3 v_when;
uniform vec4 u_k[10];
vec4 T0(vec2 uv) { if (!bit(u_m[0].w, 1.0)) return vec4(1.0); vec4 t = texture(u_tex[0], uv); return u_m[5].x > 3.5 ? held(4.0, t) : bit(u_m[5].x, 1.0) ? held(1.0, t) : t; }
vec4 T1(vec2 uv) { if (!bit(u_m[0].w, 2.0)) return vec4(1.0); vec4 t = texture(u_tex[1], uv); return u_m[5].y > 3.5 ? held(4.0, t) : bit(u_m[5].y, 1.0) ? held(1.0, t) : t; }
vec4 T2(vec2 uv) { if (!bit(u_m[0].w, 4.0)) return vec4(1.0); vec4 t = texture(u_tex[2], uv); return u_m[5].z > 3.5 ? held(4.0, t) : bit(u_m[5].z, 1.0) ? held(1.0, t) : t; }
vec4 L0(vec2 uv, float lod) { if (!bit(u_m[0].w, 1.0)) return vec4(1.0); vec4 t = textureLod(u_tex[0], uv, lod); return u_m[5].x > 3.5 ? held(4.0, t) : bit(u_m[5].x, 1.0) ? held(1.0, t) : t; }
vec4 L1(vec2 uv, float lod) { if (!bit(u_m[0].w, 2.0)) return vec4(1.0); vec4 t = textureLod(u_tex[1], uv, lod); return u_m[5].y > 3.5 ? held(4.0, t) : bit(u_m[5].y, 1.0) ? held(1.0, t) : t; }
vec4 L2(vec2 uv, float lod) { if (!bit(u_m[0].w, 4.0)) return vec4(1.0); vec4 t = textureLod(u_tex[2], uv, lod); return u_m[5].z > 3.5 ? held(4.0, t) : bit(u_m[5].z, 1.0) ? held(1.0, t) : t; }
vec4 frame(vec2 uv) { if (bit(u_m[0].y, 256.0)) uv.y = 2.0 * (gl_FragCoord.xy * u_frame.xy).y - uv.y; vec4 t = texture(u_scene, clamp(uv, u_seen.xy, u_seen.zw)); return vec4(lin(t.rgb), t.a); }
vec3 ownNormal;
vec3 unitOf(vec3 v) { float l = length(v); return l > 1e-9 ? v / l : vec3(0.0, -1.0, 0.0); }
#ifdef CORNERS
in vec2 v_lit;
float lit(vec3 L) { return v_lit.x > -0.5 ? v_lit.x : clamp(max(-dot(ownNormal, unitOf(L)), 0.3), 0.0, 1.0); }
float back(vec3 L) { return v_lit.x > -0.5 ? v_lit.y : clamp(dot(ownNormal, unitOf(L)), 0.0, 1.0); }
#else
float lit(vec3 L) { return clamp(max(-dot(ownNormal, unitOf(L)), 0.3), 0.0, 1.0); }
float back(vec3 L) { return clamp(dot(ownNormal, unitOf(L)), 0.0, 1.0); }
#endif
// a mesh's own axis, turned as its normals are
vec3 axisOf(int k) {
  vec3 x = vec3(u_m[25].x, u_m[26].x, u_m[27].x), y = vec3(u_m[25].y, u_m[26].y, u_m[27].y), z = vec3(u_m[25].z, u_m[26].z, u_m[27].z);
  return toWorld(unitOf(k == 0 ? x : k == 1 ? y : z));
}
// the scene's point behind this pixel in a mesh's own space (a box laid on the floor: inside it from -0.5 to 0.5)
float onFloor = 1.0;
vec3 boxPoint() {
  vec3 at = v_pos * (sceneDist(ivec2(gl_FragCoord.xy)) / max(-v_pos.z, 1e-6));
  // the game leaves the characters out by a stencil: a floor picture lies on what is low, or level and not far above the floor
  // (in metres: all the floor programs are Scarlet's)
  float high = abs(toWorld(at - u_m[28].xyz).y) / max(u_m[28].w, 1e-9);
  vec3 n = cross(dFdx(at), dFdy(at));
  float level = dot(n, n) > 0.0 ? abs(toWorld(normalize(n)).y) : 0.0;
  onFloor = max(1.0 - smoothstep(0.05, 0.10, high), smoothstep(0.75, 0.95, level) * (1.0 - smoothstep(0.25, 0.40, high)));
  vec3 p = at - vec3(u_m[25].w, u_m[26].w, u_m[27].w);
  return inverse(mat3(u_m[25].x, u_m[26].x, u_m[27].x, u_m[25].y, u_m[26].y, u_m[27].y, u_m[25].z, u_m[26].z, u_m[27].z)) * p;
}
void own(vec2 uv0, vec2 uv1, vec2 uv2, vec3 N, vec3 V, vec4 P, out vec3 rgb, out float a) {
  vec3 C0 = v_p0.rgb, C1 = v_p1.rgb, param = v_par;
  float A0 = v_p0.a, A1 = v_p1.a, fade = v_p2.y, age = v_when.x, t = v_when.y;
  float unit = max(u_m[28].w, 1e-9), w = -v_pos.z / (u_m[8].z > 0.0 ? u_m[8].z : unit);   // (from the eye it counts the units of the shot)
  vec4 r = u_m[22];
  vec3 camBack = u_m[31].xyz, worldPos = toWorld(v_pos) / unit, eye = vec3(0.0), place = toWorld(u_m[28].xyz) / unit;
  vec3 centre = toWorld(u_m[20].xyz) / unit, light = vec3(u_k[0].xyz), sun = u_m[23].xyz, sceneRgb = vec3(1.0);
  vec3 axisX = axisOf(0), axisY = axisOf(1), axisZ = axisOf(2);
#ifdef DOME
  axisZ = N / max(length(v_nrm), 1e-6);   // (a card hands over no axes; its normal is z + the bulge, not made to length 1: N / dot(N, axisZ) is that again)
#endif
  vec2 coef = u_m[8].xy, fresnel = u_m[9].xy, screenUv = gl_FragCoord.xy * u_frame.xy;
  float gap = roomBehind() / unit, softDist = u_m[7].x / unit, viewDist = w, sceneGain = 1.0;
#ifdef BOX
  vec3 box = boxPoint();
#endif
  rgb = vec3(0.0);
  a = 0.0;
)";
static const char* kLayerFsOwnMain = R"(
}
void main() {
  vec2 uv0 = v_uva.xy, uv1 = v_uva.zw, uv2 = v_uvb;
  vec3 V = normalize(-v_pos), N = v_nrm;
#ifdef NORMAL
  if (v_when.z > 1.5) N = vec3(0.0, 0.0, 1.0);
  else if (dot(N, N) < 1e-6) {         // a card's: as it lies, to the side it is seen from
    N = cross(dFdx(v_pos), dFdy(v_pos));
    N = dot(N, N) > 0.0 ? normalize(N) : vec3(0.0, 0.0, 1.0);
    if ((dot(N, V) < 0.0) != (v_when.z > 0.5)) N = -N;
  } else if (u_m[5].w <= 0.5) N = normalize(N);   // (a mesh's comes as it is between the corners, shorter than 1: no program makes it 1 long)
#else
  if (dot(N, N) < 1e-6) {              // (a card's, only for the edge fade that was found at its corners)
    N = u_m[8].w > 0.5 && u_m[8].w < 1.5 && v_when.z < 1.5 ? cross(dFdx(v_pos), dFdy(v_pos)) : vec3(0.0);
    if (dot(N, N) <= 0.0) N = vec3(0.0, 0.0, 1.0);
  }
  if (u_m[5].w <= 0.5) N = normalize(N);
#endif
  ownNormal = toWorld(N);
  vec3 col;
  float al;
  own(uv0, uv1, uv2, ownNormal, toWorld(V), bit(u_m[0].w, 8.0) ? v_vc : vec4(1.0), col, al);
  al = clamp(al, 0.0, 1.0);
#ifdef FLOOR
  col = max(col, vec3(0.0));
#endif
#ifdef WHOLE
  al = 1.0;
#endif
#ifdef FRESNEL
  al *= fresnelFade(N, V);
#else
  if (u_m[8].w > 0.5 && u_m[8].w < 1.5) al *= fresnelFade(N, V);
#endif
#ifdef SOFT
  al *= softFade();
#endif
#ifdef BOX
  al *= onFloor;
#endif
#ifdef FADE
  al *= v_p2.y;
#endif
  finish(col, al);
}
)";

// into the layer: the frame in linear light
static const char* kLayerInFs = R"(#version 330 core
uniform sampler2D u_tex;
in vec2 v_uv;
out vec4 o_color;
void main() { o_color = vec4(exp2(2.2 * log2(texelFetch(u_tex, ivec2(gl_FragCoord.xy), 0).rgb)), 0.0); }   // (as lin)
)";
// and out of it: what is past white rolls off, from the scene's own brightness up, and glows around itself
static const char* kLayerOutFs = R"(#version 330 core
uniform sampler2D u_tex;     // the layer
uniform sampler2D u_scene;   // the frame as it was
uniform sampler2D u_glow;
uniform vec4 u_param;        // knee, glow, cross-talk, debug view
uniform vec2 u_rcp;
in vec2 v_uv;
out vec4 o_color;
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec4 l = texelFetch(u_tex, at, 0);
  vec3 was = texelFetch(u_scene, at, 0).rgb;
  vec3 glow = u_param.y > 0.0 ? texture(u_glow, gl_FragCoord.xy * u_rcp).rgb * u_param.y : vec3(0.0);
  float g = max(glow.r, max(glow.g, glow.b));
  glow *= g / (g + 0.004);                                      // (it dies away: cut off where it is still seen, it drew an outline on a black stage)
  if (l.a <= 0.0 && g < 0.00008) discard;
  vec3 x = max(l.rgb, vec3(0.0)) + glow;
  float top = max(x.r, max(x.g, x.b));
  if (top > 1.0) x += (top - 1.0) * u_param.z * vec3(1.0);      // very bright light whitens
  vec3 w = pow(was, vec3(2.2));
  vec3 k = max(vec3(u_param.x), min(w, vec3(0.999)));
  vec3 r = vec3(1.0) - k;
  vec3 y = min(x, k + r * (vec3(1.0) - exp(-max(x - k, vec3(0.0)) / r)));    // (max: no overflow where the scene is white)
  o_color = vec4(pow(clamp(y, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
)";
// the glow: light past white, halved again and again, then added back up (each level a little wider)
static const char* kGlowDownFs = R"(#version 330 core
uniform sampler2D u_tex;
uniform vec2 u_rcp;    // 1 / the source's size
uniform int u_first;
in vec2 v_uv;
out vec4 o_color;
vec3 S(vec2 o) {
  vec3 c = texture(u_tex, v_uv + o * u_rcp).rgb;
  if (u_first == 0) return c;
  c = min(max(c, vec3(0.0)), vec3(64.0));
  float m = max(c.r, max(c.g, c.b));
  c *= max(m - 1.0, 0.0) / max(m, 1e-4);     // only what is past white
  return c / (1.0 + 0.05 * m);               // (a single hot pixel does not flicker)
}
void main() {
  vec3 c = S(vec2(0.0)) * 0.125;
  c += (S(vec2(-2.0, -2.0)) + S(vec2(2.0, -2.0)) + S(vec2(-2.0, 2.0)) + S(vec2(2.0, 2.0))) * 0.03125;
  c += (S(vec2(0.0, -2.0)) + S(vec2(-2.0, 0.0)) + S(vec2(2.0, 0.0)) + S(vec2(0.0, 2.0))) * 0.0625;
  c += (S(vec2(-1.0, -1.0)) + S(vec2(1.0, -1.0)) + S(vec2(-1.0, 1.0)) + S(vec2(1.0, 1.0))) * 0.125;
  o_color = vec4(c, 1.0);
}
)";
static const char* kGlowUpFs = R"(#version 330 core
uniform sampler2D u_tex;
uniform vec2 u_rcp;
uniform float u_gain;
in vec2 v_uv;
out vec4 o_color;
vec3 S(vec2 o) { return texture(u_tex, v_uv + o * u_rcp).rgb; }
void main() {
  vec3 c = S(vec2(0.0)) * 4.0;
  c += (S(vec2(-1.0, 0.0)) + S(vec2(1.0, 0.0)) + S(vec2(0.0, -1.0)) + S(vec2(0.0, 1.0))) * 2.0;
  c += S(vec2(-1.0, -1.0)) + S(vec2(1.0, -1.0)) + S(vec2(-1.0, 1.0)) + S(vec2(1.0, 1.0));
  o_color = vec4(c * u_gain / 16.0, 1.0);
}
)";
static const char* kLayerQuadVs = R"(#version 330 core
out vec2 v_uv;
void main() {
  vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
  v_uv = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// the layer so far, as the particles that bend it read it (they turn it back into linear light; past white stays past white)
static const char* kLayerAgainFs = R"(#version 330 core
uniform sampler2D u_tex;
in vec2 v_uv;
out vec4 o_color;
void main() { o_color = vec4(pow(max(texelFetch(u_tex, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0)), vec3(1.0 / 2.2)), 1.0); }
)";
static const char* kLayerFloorFs = R"(#version 330 core
in vec2 v_uv;
out vec4 o_color;
void main() { o_color = vec4(0.0); }
)";

static float layerEnv(const char* name, float dflt) {
    const char* e = getenv(name);
    return e && *e ? float(atof(e)) : dflt;
}

#include "gx_layer_programs.inc"

// Its programs: [0] the combiner's, [1..] those with a text of their own. The first is made when the layer is first
// opened; the others on the driver's compile threads from the first frames on (layerWarmFrame), and one that is drawn
// with before its turn is waited for.
enum { kLayerOwn = int(sizeof kLayerPrograms / sizeof kLayerPrograms[0]) };
struct LayerProgram {
    ShaderProgram sp;
    GLint uM = -1, uK = -1, uFrame = -1, uSeen = -1;
    GLuint v = 0, f = 0, p = 0;                      // while it is being made (GL thread)
    std::atomic<int> state{0};                       // 0 not begun, 1 being made, 2 ready, -1 failed
    bool init = false;                               // what its uniforms hold is known
    float m[kLayerVecs * 4], k[kLayerNums], frame[4], seen[4];
};
static LayerProgram s_layerPg[1 + kLayerOwn];

static GLuint layerCompile(GLenum type, const std::string& src) {  // GL thread; Metal's back end returns before it is done
    const GLuint sh = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(sh, 1, &p, nullptr);
    glCompileShader(sh);
    return sh;
}
// known-settings-begin
// Most of a draw's words are settings: small whole numbers that stay as they are for an emitter's whole life (what slots there are, what of a
// picture is colour and what alpha, how they meet, what is on). For each of the 32 vectors, which of its words are (1 x, 2 y, 4 z, 8 w):
static const uint8_t kSettled[kLayerVecs] = {11, 7, 15, 15, 15, 7, 8, 6, 8, 12, 0, 0, 0, 0, 0, 0, 0, 0, 4};
enum { kSettings = 28 };
struct LayerKey {        // a program for one emitter's settings
    uint16_t program, samples;
    uint32_t fmt;                      // its vertices' format
    uint16_t set[kSettings];           // the settings that its text asks for, in kSettled's order (the others 0)
    bool operator==(const LayerKey& o) const { return memcmp(this, &o, sizeof o) == 0; }
};
static_assert(sizeof(LayerKey) == 64, "compared and hashed as bytes");
static int layerSetting(int vec, int c) {              // a word's place among the settings, -1 if it is none
    if (!(kSettled[vec] >> c & 1)) return -1;
    int n = 0;
    for (int i = 0; i < 4 * vec + c; i++) n += kSettled[i / 4] >> i % 4 & 1;
    return n;
}
// A pixel program's text with the settings written in where it asks for them ("u_m[5].x", "u_m[0]"); `asked`: a bit for each that it asks for.
// The compiler then leaves out whatever cannot happen. The texts need not know of it: a word that is not in kSettled, or that a text gets
// at in another way, is looked up as ever.
static std::string layerSettle(const std::string& text, const uint16_t* set, uint32_t* asked) {
    static const char names[] = "xyzwrgba";
    std::string out;
    size_t at = 0;
    for (size_t m; (m = text.find("u_m[", at)) != std::string::npos;) {
        out.append(text, at, m - at);
        char* end;
        const long vec = strtol(text.c_str() + m + 4, &end, 10);
        size_t e = size_t(end - text.c_str());
        at = m + 4;
        if (e == at || text[e] != ']' || vec < 0 || vec >= kLayerVecs || !kSettled[vec]) {
            out += "u_m[";
            continue;
        }
        std::string words = "xyzw";
        if (text[++e] == '.') {
            const size_t n = text.find_first_not_of(names, e + 1);
            words = text.substr(e + 1, n - e - 1);
            e = n;
        }
        at = e;
        if (words.size() > 1) out += "vec" + std::to_string(words.size()) + "(";
        for (size_t i = 0; i < words.size(); i++) {
            const int c = int(strchr(names, words[i]) - names) & 3, n = layerSetting(int(vec), c);
            if (i) out += ", ";
            if (n < 0) out += "u_m[" + std::to_string(vec) + "]." + names[c];
            else out += std::to_string(set ? set[n] : 0) + ".0";
            if (n >= 0 && asked) *asked |= 1u << n;
        }
        if (words.size() > 1) out += ")";
    }
    out.append(text, at, std::string::npos);
    return out;
}
// a pixel program's text: the combiner's (0) or one of its own; `head`: what its vertex program begins with too
static std::string layerText(int i, std::string& head) {
    head = "#version 330 core\n";
    if (!i) return head + kLayerFsHead + kLayerFsMain;
    const int tail = kLayerPrograms[i - 1].tail, how = kLayerPrograms[i - 1].how;
    head += "#define OWN\n";
    if (tail & 1) head += "#define FADE\n";
    if (tail & 2) head += "#define SOFT\n";
    if (tail & 4) head += "#define FRESNEL\n";
    if (how & 1) head += "#define FLOOR\n";
    if (how & 2) head += "#define WHOLE\n";
    if (how & 4) head += "#define NORMAL\n";
    if (how & 8) head += "#define DOME\n";
    if (how & 16) head += "#define BOX\n";
    if (how & 32) head += strstr(kLayerPrograms[i - 1].body, "(sun)") ? "#define CORNERS\n#define LIGHT u_m[23].xyz\n" : "#define CORNERS\n#define LIGHT u_k[0].xyz\n";
    return head + kLayerFsHead + kLayerFsOwn + kLayerPrograms[i - 1].body + kLayerFsOwnMain;
}
// the settings among a draw's words, as far as its program asks for them; false where one is not a small whole number (then they are looked up
// at every pixel, as ever)
static bool layerKey(const float* w, uint32_t fmt, int samples, LayerKey& k) {
    static uint32_t asked[1 + kLayerOwn];
    memset(static_cast<void*>(&k), 0, sizeof k);
    const float own = w[4 * 1 + 3];
    if (!(own >= 0.0f && own <= float(kLayerOwn))) return false;
    k.program = uint16_t(own);
    k.samples = uint16_t(samples);
    k.fmt = fmt;
    uint32_t& need = asked[k.program];
    if (!need) {
        std::string head;
        layerSettle(layerText(k.program, head), nullptr, &need);
        need |= 1u << 31;              // (known, whatever it asks for)
    }
    for (int i = 0, n = 0; i < 4 * kLayerVecs; i++) {
        if (!(kSettled[i / 4] >> i % 4 & 1)) continue;
        if (need >> n & 1) {
            if (!(w[i] >= 0.0f && w[i] < 4096.0f) || float(int(w[i])) != w[i]) return false;
            k.set[n] = uint16_t(w[i]);
        }
        n++;
    }
    return true;
}
// known-settings-end
// GL thread. `ahead`: it is made before it is needed, for a draw as the state is set for now
static void layerIssue(LayerProgram& P, int i, const LayerKey* known, bool ahead) {
    std::string head, fs = layerText(i, head);
    if (known) fs = layerSettle(fs, known->set, nullptr);
    if (known && !i && known->set[layerSetting(1, 2)] == 3) fs.insert(fs.find('\n') + 1, "// quick arithmetic\n");   // (a lamp: glmtl_shader.mm)
    P.v = layerCompile(GL_VERTEX_SHADER, head + kLayerVs);
    P.f = layerCompile(GL_FRAGMENT_SHADER, fs);
    P.p = glCreateProgram();
    if (ahead && glPrepareDrawSGX) glPrepareDrawSGX(P.p, GL_TRUE);   // (said before its link: that gives way to others, and its pipeline follows at once)
    glAttachShader(P.p, P.v);
    glAttachShader(P.p, P.f);
    shaderBindAttributes(P.p);
    glLinkProgram(P.p);
}
static void layerFinish(LayerProgram& P, int i) {    // GL thread; waits until it is made
    if (P.state.load() != 1) return;
    GLint ok = 0;
    glGetProgramiv(P.p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLint c = 0;
        for (GLuint sh : {P.v, P.f}) {
            glGetShaderiv(sh, GL_COMPILE_STATUS, &c);
            if (c) continue;
            glGetShaderInfoLog(sh, sizeof log, nullptr, log);
            logmsg("particle layer: program %d: a shader failed: %s", i, log);
        }
        glGetProgramInfoLog(P.p, sizeof log, nullptr, log);
        logmsg("particle layer: program %d: link failed: %s", i, log);
        glDeleteProgram(P.p);
        P.p = 0;
    }
    glDeleteShader(P.v);
    glDeleteShader(P.f);
    if (!ok) { P.state.store(-1); return; }
    GLint bound = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &bound);       // (the game's thread may run on: it expects the one it bound)
    shaderSetupProgram(P.p, P.sp, true);
    P.uM = glGetUniformLocation(P.p, "u_m");
    P.uK = glGetUniformLocation(P.p, "u_k");
    P.uFrame = glGetUniformLocation(P.p, "u_frame");
    P.uSeen = glGetUniformLocation(P.p, "u_seen");
    glUseProgram(P.p);
    const GLint scene = glGetUniformLocation(P.p, "u_scene"), depth = glGetUniformLocation(P.p, "u_depth");
    if (scene >= 0) glUniform1i(scene, 8);
    if (depth >= 0) glUniform1i(depth, 9);
    glUseProgram(GLuint(bound));
    P.state.store(2);
}
// the program of a draw, waited for when it is still being made; the plain one where it cannot be had
static LayerProgram* layerProgram(int i) {
    if (i < 0 || i > kLayerOwn) i = 0;
    LayerProgram& P = s_layerPg[i];
    if (P.state.load() == 0) {
        P.state.store(1);
        glt::post([=] { layerIssue(s_layerPg[i], i, nullptr, false); });
    }
    if (P.state.load() == 1) glt::sync([&] { layerFinish(P, i); });
    return P.state.load() == 2 ? &P : i ? layerProgram(0) : nullptr;
}
// Once a frame: a few more of them on the way, those done taken over.
static void layerPasses();
static bool layerReady();
static void layerWarmOwn() {
    static int next = -1, frames = 0;
    static bool told = false;
    if (next < 0) {
        const char *fx = getenv("COLO_MOVES_FX"), *off = getenv("COLO_MOVES_FX_LAYER"), *w = getenv("COLO_FX_LAYER_WARMUP");
        next = fx && *fx && !(off && *off == '0') && !(w && *w == '0') ? 0 : 1 + kLayerOwn;
        told = next != 0;
        if (!told) glt::post([] { layerPasses(); });
    }
    if (told || ++frames < 30) return;
    int busy = 0, made = 0, failed = 0;
    for (int i = 0; i <= kLayerOwn; i++) {
        const int st = s_layerPg[i].state.load();
        busy += st == 1;
        made += st == 2;
        failed += st < 0;
    }
    for (int n = 0; n < 4 && busy < 12 && next <= kLayerOwn; next++) {
        LayerProgram& P = s_layerPg[next];
        if (P.state.load() != 0) continue;
        P.state.store(1);
        const int i = next;
        glt::post([=] { layerIssue(s_layerPg[i], i, nullptr, false); });
        n++;
        busy++;
    }
    if (busy) glt::post([] {
        for (int i = 0; i <= kLayerOwn; i++) {
            if (s_layerPg[i].state.load() != 1 || !s_layerPg[i].p) continue;
            GLint done = 0;
            glGetProgramiv(s_layerPg[i].p, 0x91B1 /* GL_COMPLETION_STATUS_KHR */, &done);
            if (done) layerFinish(s_layerPg[i], i);
        }
    });
    if (made + failed == 1 + kLayerOwn) {
        told = true;
        logmsg("particle layer: %d programs made%s", made, failed ? ", some failed" : "");
        layerReady();
    }
}

// ---- a program for one emitter's settings
// The combiner asks for every setting at every pixel, and so do the programs of their own for their slots: two thirds of what a pixel costs.
// So each set of settings gets a program that has them written into its text (layerSettle): the same picture to the bit. It is made on the
// compile threads, its pipeline on Metal's (glPrepareDrawSGX), as soon as the player says that an emitter is coming (layerPrepare) or else when
// it is first drawn; until all of it is there the draws go on with the program that asks, so nothing ever waits for one.
// COLO_FX_LAYER_VARIANTS: 0 none, 1 (or unset) where pipelines can be made aside (Metal), 2 waited for (tests: then every draw has its own).
struct LayerKeyHash {
    size_t operator()(const LayerKey& k) const {
        uint64_t q[8], h = 0x9E3779B97F4A7C15ull;
        memcpy(q, &k, sizeof q);
        for (uint64_t x : q) {
            h = (h ^ x) * 0xBF58476D1CE4E5B9ull;
            h ^= h >> 29;
        }
        return size_t(h);
    }
};
struct LayerVariant {
    LayerProgram P;                    // (its state: 3 once a draw finds everything ready)
    LayerKey key;
    uint32_t used = 0;                 // the frame it was last asked for
};
enum { kVariantsMost = 1024, kVariantAge = 1800 };
static std::unordered_map<LayerKey, LayerVariant*, LayerKeyHash> s_layerVariants;
static std::vector<LayerVariant*> s_layerMaking;       // begun, not ready
static LayerVariant* s_layerMissing = nullptr;         // the one that the draw on its way would have had

static int layerVariantMode() {
    static int mode = -1;
    if (mode < 0) {
        const char* e = getenv("COLO_FX_LAYER_VARIANTS");
        mode = e && *e ? atoi(e) : glPrepareDrawSGX ? 1 : 0;
    }
    return mode;
}
static void layerDrop(LayerVariant* V) {               // (its program's name may come back as another's)
    s_layerVariants.erase(V->key);
    if (g_glc.prog == V->P.sp.prog) g_glc.prog = ~0u;
    glt::post([V] {
        if (V->P.p) glDeleteProgram(V->P.p);
        delete V;
    });
}
// The one for the words as they are now and vertices of this format (its state 0: not begun); null where there cannot be one.
static LayerVariant* layerVariant(uint32_t fmt) {
    LayerKey k;
    float w[4 * kLayerVecs];
    memcpy(w, &g_layerReg[4], sizeof w);
    if (!layerKey(w, fmt, s_msaa, k)) return nullptr;
    auto it = s_layerVariants.find(k);
    if (it != s_layerVariants.end()) {
        it->second->used = g_displayFrames;
        return it->second;
    }
    if (s_layerVariants.size() >= kVariantsMost) {     // the one not asked for for longest makes room, if that is long
        LayerVariant* old = nullptr;
        for (auto& e : s_layerVariants) {
            const int st = e.second->P.state.load();
            if ((st == 3 || st < 0) && (!old || int32_t(e.second->used - old->used) < 0)) old = e.second;
        }
        if (!old || g_displayFrames - old->used < kVariantAge) return nullptr;
        layerDrop(old);
    }
    LayerVariant* V = new LayerVariant;
    V->key = k;
    V->used = g_displayFrames;
    return s_layerVariants[k] = V;
}
// begun, for a draw as the state is set for now
static void layerBegin(LayerVariant* V) {
    if (V->P.state.load() != 0) return;
    V->P.state.store(1);
    s_layerMaking.push_back(V);
    glt::post([V] { layerIssue(V->P, V->key.program, &V->key, true); });
}
static void layerCheck(LayerVariant* V) {              // GL thread
    if (V->P.state.load() == 1) {
        GLint done = 0;
        glGetProgramiv(V->P.p, 0x91B1 /* GL_COMPLETION_STATUS_KHR */, &done);
        if (!done) return;
        layerFinish(V->P, V->key.program);
    }
    if (V->P.state.load() == 2 && (!glPrepareDrawSGX || glPrepareDrawSGX(V->P.p, GL_FALSE))) V->P.state.store(3);
}
void layerWarmFrame() {
    layerWarmOwn();
    for (size_t i = 0; i < s_layerMaking.size();) {
        LayerVariant* V = s_layerMaking[i];
        const int st = V->P.state.load();
        if (st == 1 || st == 2) {
            glt::post([V] { layerCheck(V); });
            i++;
        } else {
            s_layerMaking[i] = s_layerMaking.back();
            s_layerMaking.pop_back();
        }
    }
}

// the layer's own passes (GL thread; compiled on the compile threads, all at once)
static void picturePasses();                              // (gx_picture.inc: its three programs, with these)
static void pictureWishes(void (*wish)(GLuint fbo, GLuint prog), GLuint half, GLuint efb);
static void flashPasses();                                // (gx_flash.inc)
static void flashReady();
static void flashWishes(void (*wish)(GLuint fbo, GLuint prog));
static void layerPasses() {
    if (s_layerInProg) return;
    picturePasses();
    flashPasses();
    s_layerInProg = compileProgram(kLayerQuadVs, kLayerInFs);
    s_layerOutProg = compileProgram(kLayerQuadVs, kLayerOutFs);
    s_layerFloorProg = compileProgram(kLayerQuadVs, kLayerFloorFs);
    s_layerAgainProg = compileProgram(kLayerQuadVs, kLayerAgainFs);
    s_glowDownProg = compileProgram(kLayerQuadVs, kGlowDownFs);
    s_glowUpProg = compileProgram(kLayerQuadVs, kGlowUpFs);
}
static bool layerPrograms() {
    static int made = -1;
    if (made >= 0) return made != 0;
    glt::post([] { layerPasses(); });
    made = layerProgram(0) != nullptr;
    if (!made) return false;
    glt::sync([&] {
        glUseProgram(s_layerInProg);
        glUniform1i(glGetUniformLocation(s_layerInProg, "u_tex"), 0);
        glUseProgram(s_layerAgainProg);
        glUniform1i(glGetUniformLocation(s_layerAgainProg, "u_tex"), 0);
        glUseProgram(s_layerOutProg);
        glUniform1i(glGetUniformLocation(s_layerOutProg, "u_tex"), 0);
        glUniform1i(glGetUniformLocation(s_layerOutProg, "u_scene"), 1);
        glUniform1i(glGetUniformLocation(s_layerOutProg, "u_glow"), 2);
        s_layerOutUParam = glGetUniformLocation(s_layerOutProg, "u_param");
        s_layerOutURcp = glGetUniformLocation(s_layerOutProg, "u_rcp");
        glUseProgram(s_glowDownProg);
        glUniform1i(glGetUniformLocation(s_glowDownProg, "u_tex"), 0);
        s_glowDownURcp = glGetUniformLocation(s_glowDownProg, "u_rcp");
        s_glowDownUFirst = glGetUniformLocation(s_glowDownProg, "u_first");
        glUseProgram(s_glowUpProg);
        glUniform1i(glGetUniformLocation(s_glowUpProg, "u_tex"), 0);
        s_glowUpURcp = glGetUniformLocation(s_glowUpProg, "u_rcp");
        s_glowUpUGain = glGetUniformLocation(s_glowUpProg, "u_gain");
    });
    glcInvalidate();
    return true;
}

static void pictureFree();
static void flashFree();
static void layerFree() {
    pictureFree();
    flashFree();
    s_layerOpen = false;
    if (!s_layerFbo && !s_layerColor) return;
    const GLuint tex[] = {s_layerColor, s_layerScene, s_layerDepth, s_layerAgain};
    const GLuint fbo[] = {s_layerFbo, s_layerResolveFbo, s_layerCopyFbo, s_layerAgainFbo};
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteTextures(4, tex);
    glDeleteTextures(kGlowLevels, s_glowTex);
    if (s_layerMsColor) glDeleteRenderbuffers(1, &s_layerMsColor);
    glDeleteFramebuffers(4, fbo);
    glDeleteFramebuffers(kGlowLevels, s_glowFbo);
    s_layerColor = s_layerScene = s_layerDepth = s_layerMsColor = s_layerFbo = s_layerResolveFbo = s_layerCopyFbo = 0;
    s_layerAgain = s_layerAgainFbo = 0;
    memset(s_glowTex, 0, sizeof s_glowTex);
    memset(s_glowFbo, 0, sizeof s_glowFbo);
    s_layerW = s_layerH = 0;
    s_layerMsaa = -1;
}

static GLuint layerTexture(GLint ifmt, int w, int h, GLint filter) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    if (ifmt == GL_DEPTH_COMPONENT24) glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    else glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, GL_RGBA, ifmt == GL_RGBA8 ? GL_UNSIGNED_BYTE : GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

// The layer's buffers, of the EFB's size and samples; false when they cannot be made.
static bool layerBuffers() {
    const int W = scaled(s_efbW), H = scaled(EFB_H);
    if (s_layerFbo && s_layerW == W && s_layerH == H && s_layerMsaa == s_msaa) return true;
    if (s_layerFbo) layerFree();
    glActiveTexture(GL_TEXTURE0);
    s_layerW = W;
    s_layerH = H;
    s_layerMsaa = s_msaa;
    s_layerScene = layerTexture(GL_RGBA8, W, H, GL_LINEAR);
    s_layerDepth = layerTexture(GL_DEPTH_COMPONENT24, W, H, GL_NEAREST);
    s_layerColor = layerTexture(GL_RGBA16F, W, H, GL_LINEAR);
    glGenFramebuffers(1, &s_layerCopyFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s_layerCopyFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_layerScene, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_layerDepth, 0);
    s_layerAgain = layerTexture(GL_RGBA16F, W, H, GL_LINEAR);
    glGenFramebuffers(1, &s_layerAgainFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s_layerAgainFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_layerAgain, 0);
    glGenFramebuffers(1, &s_layerFbo);
    if (s_msaa) {
        glGenRenderbuffers(1, &s_layerMsColor);
        glBindRenderbuffer(GL_RENDERBUFFER, s_layerMsColor);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, s_msaa, GL_RGBA16F, W, H);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glGenFramebuffers(1, &s_layerResolveFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, s_layerResolveFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_layerColor, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, s_layerFbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_layerMsColor);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_efbMsDepth);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, s_layerFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_layerColor, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_efbDepth, 0);
    }
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    int w = W, h = H;
    for (int i = 0; i < kGlowLevels; i++) {
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
        s_glowW[i] = w;
        s_glowH[i] = h;
        s_glowTex[i] = layerTexture(GL_RGBA16F, w, h, GL_LINEAR);
        glGenFramebuffers(1, &s_glowFbo[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, s_glowFbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_glowTex[i], 0);
    }
    logmsg("particle layer: %dx%d, %d samples%s", W, H, s_msaa, ok ? "" : ": framebuffer incomplete");
    if (!ok) {
        layerFree();
        s_layerBroken = true;
    }
    return ok;
}

// What a full-screen pass of the layer needs set, whatever was drawn before.
static void layerPassState() {
    glcInvalidate();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_COLOR_LOGIC_OP);
    glDisable(GL_CLIP_DISTANCE0);
    glDisable(GL_CLIP_DISTANCE0 + 1);
    glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindVertexArray(s_copyVao);
}
static void layerPassTexture(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBindSampler(GLuint(unit), 0);
}

// Its buffers and its passes' pipelines, before the first particle wants them.
static bool layerReady() {
    if (s_layerBroken || !layerPrograms()) return false;
    if (s_layerOpen || (s_layerFbo && s_layerW == scaled(s_efbW) && s_layerH == scaled(EFB_H) && s_layerMsaa == s_msaa)) return true;
    glcInvalidate();
    const bool ok = layerBuffers();
    if (ok) flashReady();
    if (ok && glPrepareDrawSGX) {
        layerPassState();
        void (*wish)(GLuint, GLuint) = [](GLuint fbo, GLuint prog) {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glt::post([prog] { glPrepareDrawSGX(prog, GL_TRUE); });
        };
        wish(s_layerFbo, s_layerInProg);
        wish(s_layerAgainFbo, s_layerAgainProg);
        wish(s_glowFbo[0], s_glowDownProg);
        pictureWishes(wish, s_glowFbo[0], 0);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        wish(s_efbFbo, s_layerOutProg);
        pictureWishes(wish, 0, s_efbFbo);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
        glBlendEquationSeparate(GL_MAX, GL_FUNC_ADD);
        wish(s_layerFbo, s_layerFloorProg);
        glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
        wish(s_glowFbo[0], s_glowUpProg);
        flashWishes(wish);
        glBindVertexArray(s_vao);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, drawTarget());
    glActiveTexture(GL_TEXTURE0);
    glcInvalidate();
    return ok;
}

// The layer begins: the frame so far is copied (colour and depth: what particles fade against and bend), and laid
// into the half-float frame in linear light.
static bool layerOpen() {
    if (s_layerOpen) return true;
    if (s_layerBroken || !layerPrograms()) return false;
    glcInvalidate();
    if (!layerBuffers()) return false;
    const int W = s_layerW, H = s_layerH;
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_efbFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_layerCopyFbo);
    glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    layerPassState();
    glBindFramebuffer(GL_FRAMEBUFFER, s_layerFbo);
    glViewport(0, 0, W, H);
    glUseProgram(s_layerInProg);
    layerPassTexture(0, s_layerScene);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(s_vao);
    // what the particles read besides their own textures: bound for as long as the layer is open (the draw path
    // binds units 0 to 7 only)
    layerPassTexture(8, s_layerScene);
    layerPassTexture(9, s_layerDepth);
    glActiveTexture(GL_TEXTURE0);
    glcInvalidate();
    s_layerOpen = true;
    s_layerBelow = false;
    s_layerDraws = 0;
    s_layerAgainPass = s_layerAgainAt = 0;
    s_layerCount++;
    return true;
}

// The games' effects blend into a frame of unsigned floats: what a subtracting particle takes below black is lost, and
// the light added next starts from black again. Here the frame has a sign, so black is put back as its floor.
static void layerFloor() {
    if (!s_layerBelow) return;
    s_layerBelow = false;
    layerPassState();
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_MAX, GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    glViewport(0, 0, s_layerW, s_layerH);
    glUseProgram(s_layerFloorProg);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(s_vao);
    glcInvalidate();
}

static void layerGlow(float strength) {
    if (strength <= 0.0f) return;
    GLuint src = s_layerColor;
    int sw = s_layerW, sh = s_layerH;
    glUseProgram(s_glowDownProg);
    for (int i = 0; i < kGlowLevels; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_glowFbo[i]);
        glViewport(0, 0, s_glowW[i], s_glowH[i]);
        layerPassTexture(0, src);
        glUniform2f(s_glowDownURcp, 1.0f / float(sw), 1.0f / float(sh));
        glUniform1i(s_glowDownUFirst, i == 0);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        src = s_glowTex[i];
        sw = s_glowW[i];
        sh = s_glowH[i];
    }
    glUseProgram(s_glowUpProg);
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    for (int i = kGlowLevels - 1; i > 0; i--) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_glowFbo[i - 1]);
        glViewport(0, 0, s_glowW[i - 1], s_glowH[i - 1]);
        layerPassTexture(0, s_glowTex[i]);
        glUniform2f(s_glowUpURcp, 1.0f / float(s_glowW[i]), 1.0f / float(s_glowH[i]));
        glUniform1f(s_glowUpUGain, 0.8f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glDisable(GL_BLEND);
}

// The layer ends: back into the EFB.
static void layerClose() {
    if (!s_layerOpen) return;
    s_layerOpen = false;
    if (!s_layerDraws) return;
    layerFloor();
    static float knee = -1.0f, glow, whiten, view;
    if (knee < 0.0f) {
        knee = layerEnv("COLO_FX_LAYER_KNEE", 0.86f);
        glow = layerEnv("COLO_FX_LAYER_GLOW", 0.10f);
        whiten = layerEnv("COLO_FX_LAYER_WHITEN", 0.0f);
        view = layerEnv("COLO_FX_LAYER_VIEW", 0.0f);
    }
    const int W = s_layerW, H = s_layerH;
    glcInvalidate();
    if (s_layerMsaa) {
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, s_layerFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_layerResolveFbo);
        glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    layerPassState();
    layerGlow(glow);
    glBindFramebuffer(GL_FRAMEBUFFER, s_efbFbo);
    glViewport(0, 0, W, H);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glUseProgram(s_layerOutProg);
    const float param[4] = {knee, glow, whiten, view};
    glUniform4fv(s_layerOutUParam, 1, param);
    glUniform2f(s_layerOutURcp, 1.0f / float(W), 1.0f / float(H));
    layerPassTexture(0, s_layerColor);
    layerPassTexture(1, s_layerScene);
    layerPassTexture(2, s_glowTex[0]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(s_vao);
    glActiveTexture(GL_TEXTURE0);
    glcInvalidate();
    s_drawGen++;
}

// The state of a layer's draw, over what applyGlState set from the registers.
static void layerGlState() {
    GlCache& c = g_glc;
    const uint32_t flags = uint32_t(layerF(0, 1));
    const int mode = int(layerF(0, 0));
    const bool opaque = flags & 1, zwrite = flags & 4, ztest = !(flags & 8);
    glcCap(GL_COLOR_LOGIC_OP, c.logic, false);
    glcCap(GL_DEPTH_TEST, c.depth, ztest);
    if (c.depthFunc != GL_LEQUAL) glDepthFunc(c.depthFunc = GL_LEQUAL);
    const GLboolean dm = ztest && zwrite ? GL_TRUE : GL_FALSE;
    if (c.depthMask != dm) glDepthMask(c.depthMask = dm);
    const GLboolean all[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    if (memcmp(all, c.cmask, sizeof all) != 0) {
        memcpy(c.cmask, all, sizeof all);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    glcCap(GL_BLEND, c.blend, !opaque);
    if (opaque) return;
    const GLenum eq = mode == 2 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD;
    GLenum s = GL_SRC_ALPHA, d = GL_ONE_MINUS_SRC_ALPHA;   // over
    if (mode == 1 || mode == 2) d = GL_ONE;                // add, subtract
    else if (mode == 3) { s = GL_ZERO; d = GL_SRC_COLOR; }  // multiply (the program lays the colour over white)
    else if (mode == 4) { s = GL_ONE; d = GL_ONE_MINUS_SRC_COLOR; }   // screen
    else if (mode == 5) s = GL_ONE;                        // premultiplied
    if (c.beq[0] != eq || c.beq[1] != GL_FUNC_ADD) {
        c.beq[0] = eq;
        c.beq[1] = GL_FUNC_ADD;
        glBlendEquationSeparate(eq, GL_FUNC_ADD);
    }
    if (c.bf[0] != s || c.bf[1] != d || c.bf[2] != GL_ONE || c.bf[3] != GL_ONE) {
        c.bf[0] = s;
        c.bf[1] = d;
        c.bf[2] = c.bf[3] = GL_ONE;
        glBlendFuncSeparate(s, d, GL_ONE, GL_ONE);   // alpha counts what was drawn on a pixel
    }
}

static uint32_t layerTextures() { return uint32_t(layerF(0, 3)) & 7u; }
// What bends the picture shows all that the passes before its own have laid down (a haze hung on the camera, a landscape, solid things): with
// the frame as it was before any effect its balls stood in such a haze as dark eggs. So the picture is taken anew when such a pass begins.
static void layerTakeAgain() {
    const uint32_t pass = g_layerReg[2];
    if (!pass || pass == s_layerAgainPass) return;
    s_layerAgainPass = pass;
    if (s_layerDraws == s_layerAgainAt) return;            // (nothing has come to it since)
    s_layerAgainAt = s_layerDraws;
    layerFloor();
    const int W = s_layerW, H = s_layerH;
    glcInvalidate();
    if (s_layerMsaa) {
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, s_layerFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_layerResolveFbo);
        glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    layerPassState();
    glBindFramebuffer(GL_FRAMEBUFFER, s_layerAgainFbo);
    glViewport(0, 0, W, H);
    glUseProgram(s_layerAgainProg);
    layerPassTexture(0, s_layerColor);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(s_vao);
    layerPassTexture(8, s_layerAgain);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, s_layerFbo);
    glcInvalidate();
}
// before a draw: black again, once whatever goes below it is done
static void layerBefore() {
    const bool below = int(layerF(0, 0)) == 2 || (uint32_t(layerF(0, 1)) & 16u);
    if (!below) layerFloor();
    layerTakeAgain();
}

// the 3D view's rectangle in the frame, half a pixel inside (as layerPicture has it)
static void layerSeen(float* r) {
    float cx = xff(XFR_VIEWPORT + 3) - 342.0f, cy = xff(XFR_VIEWPORT + 4) - 342.0f, hw = fabsf(xff(XFR_VIEWPORT)), hh = fabsf(xff(XFR_VIEWPORT + 1));
    if (s_efbW != EFB_W) { cx = cx * s_xmap.a + s_xmap.b; hw *= s_xmap.a; }
    if (s_split.on) { cx = splitX(cx); hw *= s_split.sx; cy = splitY(cy); hh *= s_split.sy; }
    const float px = 0.5f / float(s_layerW), py = 0.5f / float(s_layerH);
    r[0] = std::max(0.0f, (cx - hw) / float(s_efbW)) + px;
    r[1] = std::max(0.0f, (cy - hh) / float(EFB_H)) + py;
    r[2] = std::min(1.0f, (cx + hw) / float(s_efbW)) - px;
    r[3] = std::min(1.0f, (cy + hh) / float(EFB_H)) - py;
    if (r[2] <= r[0] || r[3] <= r[1]) { r[0] = r[1] = 0.0f; r[2] = r[3] = 1.0f; }
}
// The program of the draw that is on its way: the one for its settings, or the one that asks for them.
static LayerProgram* layerDrawProgram() {
    const int mode = layerVariantMode();
    s_layerMissing = nullptr;
    if (mode > 0) {
        LayerVariant* V = layerVariant(s_bfmt);
        if (V && mode > 1 && V->P.state.load() < 2) {
            if (V->P.state.load() == 0) {
                V->P.state.store(1);
                glt::post([V] { layerIssue(V->P, V->key.program, &V->key, false); });
            }
            glt::sync([V] { layerFinish(V->P, V->key.program); });
        }
        if (V && V->P.state.load() >= (mode > 1 ? 2 : 3)) return &V->P;
        s_layerMissing = V;
    }
    return layerProgram(int(layerF(1, 3) + 0.5f));
}
// Word 1: the player says that an emitter with the words as they are now is coming; `kind` is its vertices' shape (dxl_desc in
// port_src/xd/dmxlayer.inc: 1 cards, 2 cards with a normal, 3 a mesh, 4 a mesh with colours). What its draws will want is begun now: the
// program for its settings, and for as long as that takes the pipeline of the one that asks for them.
void layerPrepare(uint32_t kind) {
    static const uint32_t kCard = VF_TEX0 * 0xFFu, kMesh = VF_NRM | VF_TEX0 | VF_TEX0 << 1;
    static const uint32_t kFmt[4] = {kCard, kCard | VF_NRM, kMesh, kMesh | VF_CLR0};
    const int i = int(layerF(1, 3) + 0.5f);
    if (!glPrepareDrawSGX || kind - 1 > 3 || i < 0 || i > kLayerOwn || !layerReady()) return;
    glBindFramebuffer(GL_FRAMEBUFFER, g_glc.fbo = s_layerFbo);
    glcBindVertexArray(vaoForFormat(kFmt[kind - 1]));
    layerGlState();
    const int st = s_layerPg[i].state.load();
    if (st == 0) {
        s_layerPg[i].state.store(1);
        glt::post([i] { layerIssue(s_layerPg[i], i, nullptr, true); });
    } else if (st > 0) {
        glt::post([i] { glPrepareDrawSGX(s_layerPg[i].p, GL_TRUE); });
    }
    if (layerVariantMode() == 1)
        if (LayerVariant* V = layerVariant(kFmt[kind - 1])) layerBegin(V);
    glBindFramebuffer(GL_FRAMEBUFFER, g_glc.fbo = drawTarget());
}
static void layerDrawn() {                             // (the state is now what the missing one will have to draw with)
    if (s_layerMissing) layerBegin(s_layerMissing);
    s_layerMissing = nullptr;
}
static void layerUniforms(LayerProgram& P) {
    const bool own = &P != s_layerPg;
    if (!P.init || memcmp(P.m, &g_layerReg[4], sizeof P.m) != 0) {
        memcpy(P.m, &g_layerReg[4], sizeof P.m);
        glUniform4fv(P.uM, kLayerVecs, P.m);
    }
    if (own && P.uK >= 0 && (!P.init || memcmp(P.k, &g_layerReg[4 + 4 * kLayerVecs], sizeof P.k) != 0)) {
        memcpy(P.k, &g_layerReg[4 + 4 * kLayerVecs], sizeof P.k);
        glUniform4fv(P.uK, kLayerNums / 4, P.k);
    }
    // clip z = P4 z + P5, clip w = -z: z / w = -P4 - P5 / z, so -z = P5 / (z / w + P4)
    const float f[4] = {1.0f / float(s_layerW), 1.0f / float(s_layerH), xff(XFR_PROJ + 4), xff(XFR_PROJ + 5)};
    if (P.uFrame >= 0 && (!P.init || memcmp(f, P.frame, sizeof f) != 0)) {
        memcpy(P.frame, f, sizeof f);
        glUniform4fv(P.uFrame, 1, f);
    }
    if (P.uSeen >= 0) {
        float r[4];
        layerSeen(r);
        if (!P.init || memcmp(r, P.seen, sizeof r) != 0) {
            memcpy(P.seen, r, sizeof r);
            glUniform4fv(P.uSeen, 1, r);
        }
    }
    P.init = true;
    s_layerDraws++;
    if (int(layerF(0, 0)) == 2 || (uint32_t(layerF(0, 1)) & 16u)) s_layerBelow = true;
}
