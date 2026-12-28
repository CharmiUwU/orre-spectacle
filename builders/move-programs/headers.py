"""The headers of the special pixel programs: the renderer's texts (gx_layer_programs.inc) and the player's table (dmxprograms.inc)."""
import re
import zlib

# what a text may read, besides GLSL's own functions
NAMES = set('uv0 uv1 uv2 C0 C1 A0 A1 param P N V camBack worldPos eye centre place gap coef screenUv w fade t age r light sun fresnel axisX axisY '
            'axisZ K K3 lit back frame scene sceneGain sceneRgb softDist viewDist rgb a tex0 tex1 tex2 box sphere u_m'.split())
GLSL = set('texture textureLod float vec2 vec3 vec4 bool clamp mix pow dot floor ceil abs normalize max min length inversesqrt sqrt fract sin cos '
           'exp2 log2 atan true false'.split())
# what the player has to hand over for a name: bits
NEED = {'K': 1, 'K3': 1, 'light': 1, 'param': 2, 'place': 4, 'age': 8, 't': 8, 'r': 8, 'worldPos': 32, 'frame': 64}
TURNED, BULGE = {'N', 'lit', 'back', 'axisX', 'axisY', 'axisZ'}, 32
OUT = {'rgb, a': 0, 'rgb*a, a': 1, 'rgb*a, 0': 2, '-rgb*a, 0': 3}
TAIL = {'fade': 1, 'soft': 2, 'fresnel': 4}
TEXTS = '''// The effect packs' special pixel programs, made by builders/move-programs: do not edit.
// {what of the common ending it has (1 fade, 2 soft, 4 fresnel),
//  1 no colour below 0 | 4 reads a normal | 8 a card that bulges | 16 the scene inside a box | 32 its light comes from the corners, its text}
static const unsigned kLayerStamp = 0x%08xu;
static const struct { int tail, how; const char* body; } kLayerPrograms[] = {
%s};
'''
TABLE = '''/* The pixel programs that are not the ordinary combiner, made by builders/move-programs: do not edit. Their id (the first half
 * of the hash, word 40 of 'EMIT'), their number in ext/sms_gx/src/gx_layer_programs.inc | what they read << 16 (1 the block's
 * numbers, 2 the param curve, 4 the emitter's place, 8 age and randoms, 16 the normal, 32 a card that bulges, 64 the picture
 * behind) | their blend << 24 (0 the emitter's, 1 over, 2 add, 3 subtract). In the order of the ids. */
#define DXL_STAMP 0x%08xu
static const u32 dxl_programs[][2] = {
%s};
'''


def words(s):
    """the names in a text, without the parts of vectors"""
    s = re.sub(r'\.\s*[xyzwrgba]{1,4}\b', '', s)
    return set(re.findall(r'(?<![.\w])[A-Za-z_]\w*', s))


def body(s):
    """a text in the shader's own words"""
    def number(i):
        return 'u_k[%d].%s' % (i // 4, 'xyzw'[i % 4])
    s = re.sub(r'\btexture\(tex([012]),', r'T\1(', s)
    s = re.sub(r'\btextureLod\(tex([012]),', r'L\1(', s)    # around a ring: the coordinates jump where the circle closes
    s = re.sub(r'\bK\[(\d+)\]', lambda m: number(int(m.group(1))), s)
    s = re.sub(r'\bK3\((\d+)\)', lambda m: 'vec3(%s)' % ', '.join(number(int(m.group(1)) + i) for i in range(3)), s)
    return re.sub(r'\bscene\[\d+\]', '1.0', s)              # the scene's shade is neutral here


def make(programs):
    """programs: [(id, texts.Text)] in the order in which their texts are numbered -> (texts, table)"""
    numbers, table = {}, []
    for name, text in programs:
        s = '\n'.join(text.lines)
        read = words(s)
        strange = read - NAMES - GLSL - set(re.findall(r'^(?:float|vec[234]|bool) (\w+) =', s, re.M))
        if strange:
            raise ValueError('The program %s reads what the engine does not have: %s' % (name, ', '.join(sorted(strange))))
        turned, dome = bool(read & TURNED), bool(text.dome)
        need = 16 * turned | BULGE * dome
        for word in read & set(NEED):
            need |= NEED[word]
        tail = sum(TAIL[x] for x in text.tail)
        key = body(s), bool(text.clamped), tail, turned or 'fresnel' in text.tail, dome, 'box' in read, bool(text.corners)
        table.append((name, numbers.setdefault(key, len(numbers) + 1), need, OUT[text.out]))
    # one number in both files: the engine compares them, so that a build of two generations says so and draws nothing wrong
    stamp = zlib.crc32(repr((sorted(table), list(numbers.items()))).encode())
    texts = ''.join('    {%d, %d, R"(%s)"},   // %d\n' % (tail, clamped | 4 * normal | 8 * dome | 16 * box | 32 * corners, s, i)
                    for (s, clamped, tail, normal, dome, box, corners), i in numbers.items())
    rows = ''.join('    { 0x%s, 0x%02x%02x%04x },\n' % (name[:8], out, need, i) for name, i, need, out in sorted(table))
    return TEXTS % (stamp, texts), TABLE % (stamp, rows)
