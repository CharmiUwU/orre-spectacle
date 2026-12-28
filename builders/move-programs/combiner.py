"""Programs that are the effect system's ordinary combiner with one more step, and pictures on the floor, written from their switches.

The ordinary combiner joins the pictures' colours and alphas slot by slot, mixes two colours by the result and shapes the alpha; slot 0 may
bend slot 1. A picture on the floor does the same with coordinates out of the scene: box is the point of the scene behind the pixel in the
space of the drawn cube, -0.5 to 0.5 (gx_layer.inc works it out), and nothing is drawn outside of it."""
import math

COLOURS = {0: '{0}.rgb', 3: 'vec3({0}.a)'}
ALPHAS = {0: '{0}.a', 1: '{0}.r', 2: '1.0', 3: '(1.0 - {0}.a)'}
MIXES = {1: '{t}*C0', 2: 'mix(C1, C0, {t})', 3: '{t}*C0 + C1'}
OUTPUTS = {0: 'rgb, a', 1: 'rgb, a', 2: 'rgb*a, a', 4: 'rgb*a, 0', 8: '-rgb*a, 0'}
LUMA = 'vec3(0.299, 0.587, 0.114)'
INSIDE = 'float(max(abs(box.x), max(abs(box.y), abs(box.z))) < 0.5)*'
RING, LOW = '0.15915', 0x2000       # a program that works with angles has 1/(2 pi) in it; the switch for fading away from the middle height
# a fresnel over the bulge of a card that is not brought to length 1
RIM = ('vec3 n0 = N/dot(N, axisZ);', 'float n1 = clamp((abs(dot(n0, V)) - fresnel.x)/(fresnel.y - fresnel.x), 0.0, 1.0);')
RIMMED = '(n1*n1*(3.0 - 2.0*n1))'


def slots(e):
    return [s for s in range(3) if e['samplers'][s]['texture_id'] != 2 ** 64 - 1]


def joined(parts, blends):
    """a, b, c joined by the slots' operations: 0 product, 1 sum"""
    out = parts[0]
    for part, blend in zip(parts[1:], blends):
        out = '%s*%s' % (out, part) if blend == 0 else '(%s + %s)' % (out, part)
    return out


def output(e):
    """which part of the picture the colour goes out with"""
    return OUTPUTS[e['shader']['custom_switch'] & 15]


def tail(e):
    return ['fade'] + ['soft'] * (e['color']['soft'] == 2) + ['fresnel'] * bool(e['color']['fresnel'])


def ordinary(emitter):
    """the ordinary combiner"""
    e = emitter.e
    c, used, lines = e['combiner'], slots(e), []
    where = ['uv0', 'uv1', 'uv2']
    if c['shader_type'] == 2:                               # slot 0 bends slot 1
        lines = ['vec4 s0 = texture(tex0, uv0);',
                 'vec2 b1 = uv1 + (2.0*vec2(s0.rgb.x, %s) - 1.0)*coef*param.x;' % ALPHAS[c['tex_alpha0_input']].format('s0')]
        where[1] = 'b1'
        used.remove(0)
    lines += ['vec4 s%d = texture(tex%d, %s);' % (s, s, where[s]) for s in used]
    colour = joined([COLOURS[c['tex_color%d_input' % s]].format('s%d' % s) for s in used] or ['vec3(1.0)'],
                    [c['tex%d_color_blend' % s] for s in used[1:]])
    alpha = joined([ALPHAS[c['tex_alpha%d_input' % s]].format('s%d' % s) for s in used] or ['1.0'], [c['tex%d_alpha_blend' % s] for s in used[1:]])
    rgb = MIXES[c['color_process']].format(t=colour)
    if 'sysVertexColor0Attr' in emitter.inputs:
        rgb, alpha = '(%s)*P.rgb' % rgb, '(%s)*P.a' % alpha
    shaped = {0: '%s*A0', 1: '%s*A0*A1', 2: '(%s + A0)*2.0 - 2.0'}[c['alpha_process']] % alpha
    return lines + ['rgb = %s;' % rgb, 'a = clamp(%s, 0.0, 1.0);' % shaped]


def capped(emitter):
    """its brightness is cut at K[20]; the differences between the channels stay"""
    lines = ordinary(emitter)
    if output(emitter.e) == 'rgb, a':
        return lines + ['rgb = max(rgb, 0.0);', 'float Y = dot(rgb, %s);' % LUMA, 'rgb = rgb + min(Y, K[20]) - Y;'], tail(emitter.e)
    soft = '*clamp(gap/softDist, 0.0, 1.0)' * ('soft' in tail(emitter.e))        # rgb*alpha is cut, with the finished alpha
    return lines + ['float A = max(a*fade%s, 0.000001);' % soft, 'vec3 q = max(rgb, 0.0)*A;', 'float Y = dot(q, %s);' % LUMA,
                    'rgb = (q + min(Y, K[20]) - Y)/A;'], tail(emitter.e)


def tinted(emitter):
    """it takes on the scene's colours"""
    lines, ends = ordinary(emitter), tail(emitter.e)
    lines += ['rgb = mix(rgb, sceneGain*sceneRgb*rgb, K[24]);', 'rgb = mix(rgb, rgb*vec3(scene[0], scene[1], scene[2]), K[27]);']
    if 'fresnel' in ends and 'sysPosAttr' not in emitter.inputs:
        lines += [*RIM, 'a = a*%s;' % RIMMED]
        ends.remove('fresnel')
    return lines, ends


def near(emitter):
    """it fades out between K[22] and K[21] metres from the camera"""
    lines = ordinary(emitter)
    lines[-1] = lines[-1].replace('a = ', 'a = clamp((viewDist - K[21])/(K[22] - K[21]), 0.0, 1.0)*')
    return lines, tail(emitter.e)


# ---------------------------------------------------------------------------------------------------- on the floor
def moved(v, switches, numbers, part):
    """a coordinate with its slot's scroll and scale"""
    parts = [v]
    if switches['scroll']:
        start, step = round(numbers['scroll'][part], 6), round(numbers['scroll_add'][part], 6)
        parts += [repr(start)] * (start != 0) + ['%r*age' % step] * (step != 0)
    out = parts[0] if len(parts) == 1 else '(%s)' % ' + '.join(parts)
    if switches['scale']:
        if numbers['scale_add'][part]:
            raise ValueError('A picture on the floor that changes its scale.')
        out += '*%r' % round(numbers['scale'][part], 6) if numbers['scale'][part] != 1 else ''
    return out


def floor(emitter):
    """a picture on the floor, flat or laid around the middle as a ring (slots 0 and 1; slot 2 stays flat)"""
    e = emitter.e
    c, used, lines, name = e['combiner'], slots(e), [], {}
    turn = e['static']['rotate_init'][1]                    # the program applies it the other way round than the drawn cube
    if turn and abs(turn + 0.75 * math.pi) > 1e-3:
        raise ValueError('A picture on the floor with an unknown turn.')
    at = 'vec2(box.z, -box.x)' if turn else 'box.xz'
    ring = RING in emitter.pixel
    if ring:
        lines = ['vec2 t0 = 2.0*%s;' % at, 'float t1 = 1.0 - length(t0);', 'float t2 = 0.15915494*atan(t0.y, t0.x);']
    bends = c['shader_type'] == 2 and 1 in used
    reads = {}
    for s in used:
        name[s] = 't%d' % (len(lines) + len(reads))
        if ring and s < 2:
            u, v = (moved(w, e['tex_anim'][s], e['static']['tex_scroll'][s], part) for w, part in (('t2', 1), ('t1', 0)))
            bend = ' + (2.0*vec2({0}.r, {0}.a) - 1.0)*coef*param.x'.format(name[0]) if bends and s else ''
            reads[s] = 'textureLod(tex%d, vec2(%s, %s)%s, 0.0)' % (s, u, v, bend)
        else:
            reads[s] = 'texture(tex%d, sphere(%d, %s + 0.5))' % (s, s, at)
        if c['shader_type'] == 2 and s == 0 and not bends:
            reads[s] = '2.0*%s - 1.0' % reads[s]
    if all(c['tex_color%d_input' % s] == 3 and c['tex_alpha%d_input' % s] == 0 for s in used):      # only alpha is read
        lines.append('float t0 = %s;' % '*'.join(reads[s] + '.a' for s in used))
        colour, alpha = 'vec3(t0)', ['t0']
    else:
        lines += ['vec4 %s = %s;' % (name[s], reads[s]) for s in used]
        used = used[1:] if bends else used
        colour = joined([COLOURS[c['tex_color%d_input' % s]].format(name[s]) for s in used], [c['tex%d_color_blend' % s] for s in used[1:]])
        alpha = [ALPHAS[c['tex_alpha%d_input' % s]].format(name[s]) for s in used]
        if len(used) > 1 and c['tex%d_alpha_blend' % used[1]] == 1:
            alpha = ['(%s)' % ' + '.join(alpha)]
        alpha = [a for a in alpha if a != '1.0']
    rgb = {1: 'C0*%s', 2: 'mix(C1, C0, %s)'}[c['color_process']] % colour.strip('()' if colour[0] == '(' else ' ')
    alpha = '*'.join(alpha + ['P.a'])
    shaped = {0: 'clamp(A0*%s, 0.0, 1.0)', 1: 'clamp(A0*A1*%s, 0.0, 1.0)',
              4: 'clamp(clamp(4.0*(%s - A0), 0.0, 1.0)*A1, 0.0, 1.0)'}[c['alpha_process']] % alpha
    low = '(1.0 - 2.0*abs(box.y))*' * bool(e['shader']['custom_flag'] & LOW)
    return lines + ['rgb = %s*P.rgb;' % rgb, 'a = %s%s%s;' % (INSIDE, low, shaped)], ['fade']
