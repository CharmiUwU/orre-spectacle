"""What a model material's own pixel program computes: its assembly folded into expressions, with the material's numbers put in.

The leaves are the program's inputs (a0.x ... by their number), the light's direction L, the camera's place Eye and, where the material has
a relief map, the normal after it, Np. Comparisons are 1 or 0. Of an IF the ELSE side counts: a colour above the linear foot of sRGB, and no
shadow of another model."""
import math
import re
import struct
import sys

import gmm
import nvtext

sys.setrecursionlimit(100000)
AXES = 'xyzw'


class E:
    """op 'c' a number, 's' a named input, 'tex' a picture's channel at two coordinates, else an operation on a"""
    __slots__ = ('op', 'a', 'v')

    def __init__(self, op, a=(), v=None):
        self.op, self.a, self.v = op, a, v

    def key(self):
        return self.op, tuple(x.key() for x in self.a), self.v


FOLD = {'sat': lambda x: min(1, max(0, x)), 'min': min, 'max': max, 'pow': lambda x, y: x ** y, 'sin': math.sin, 'cos': math.cos,
        '/': lambda x, y: x / y, 'floor': math.floor, 'trunc': math.trunc, 'frac': lambda x: x - math.floor(x), 'abs': abs,
        'rsq': lambda x: 1 / math.sqrt(x), 'exp2': lambda x: 2 ** x, 'log2': lambda x: math.log2(x),
        'ne': lambda x, y: x != y, 'eq': lambda x, y: x == y, 'gt': lambda x, y: x > y, 'ge': lambda x, y: x >= y,
        'lt': lambda x, y: x < y, 'le': lambda x, y: x <= y}


def C(v):
    return E('c', (), float(v))


def isc(x, v=None):
    return x.op == 'c' and (v is None or x.v == v)


def add(a, b):
    if isc(a) and isc(b):
        return C(a.v + b.v)
    if isc(a, 0):
        return b
    if isc(b, 0):
        return a
    if b.op == 'neg' and b.a[0].key() == a.key() or a.op == 'neg' and a.a[0].key() == b.key():
        return C(0)
    return E('+', (a, b))


def neg(a):
    return C(-a.v) if isc(a) else a.a[0] if a.op == 'neg' else E('neg', (a,))


def mul(a, b):
    if isc(a) and isc(b):
        return C(a.v * b.v)
    if isc(a, 0) or isc(b, 0):
        return C(0)
    if isc(a, 1):
        return b
    if isc(b, 1):
        return a
    return E('*', (a, b))


def fn(name, *a):
    if name in FOLD and all(isc(x) for x in a):
        return C(FOLD[name](*[x.v for x in a]))
    if name == 'pow' and isc(a[1], 0):
        return C(1)
    if name in ('pow', '/') and isc(a[1], 1) or name == 'sat' and a[0].op == 'sat':
        return a[0]
    return E(name, a)


def show(x):
    """an expression as text"""
    if x.op == 'c':
        return '%.4g' % x.v
    if x.op == 's':
        return x.v
    if x.op == '+':
        minus = x.a[1].op == 'neg'
        return '(%s %s %s)' % (show(x.a[0]), '-' if minus else '+', show(x.a[1].a[0] if minus else x.a[1]))
    if x.op == '*':
        return '%s*%s' % (show(x.a[0]), show(x.a[1]))
    if x.op == 'neg':
        return '-' + show(x.a[0])
    if x.op == 'tex':
        return '%s(%s, %s).%s' % (x.v[0], show(x.a[0]), show(x.a[1]), x.v[1])
    return '%s(%s)' % (x.op, ', '.join(show(q) for q in x.a))


def split(text):
    """the operands of an instruction: commas inside brackets do not count"""
    out, depth, word = [], 0, ''
    for c in text:
        depth += (c in '{[(') - (c in '}])')
        if c == ',' and not depth:
            out.append(word.strip())
            word = ''
        else:
            word += c
    return out + [word.strip()]


SCALAR = {'RSQ': 'rsq', 'SIN': 'sin', 'COS': 'cos', 'EX2': 'exp2', 'LG2': 'log2', 'RCP': 'rcp', 'EXP': 'exp', 'LOG': 'log'}
VECTOR = {'ADD': add, 'SUB': lambda a, b: add(a, neg(b)), 'MUL': mul, 'MAD': lambda a, b, c: add(mul(a, b), c), 'MOV': lambda a: a,
          'I2F': lambda a: a, 'ROUND': lambda a: a, 'MIN': lambda a, b: fn('min', a, b), 'MAX': lambda a, b: fn('max', a, b),
          'AND': mul, 'OR': lambda a, b: fn('max', a, b), 'DIV': lambda a, b: fn('/', a, b), 'FLR': lambda a: fn('floor', a),
          'FRC': lambda a: fn('frac', a), 'TRUNC': lambda a: fn('trunc', a), 'DDX': lambda a: C(0), 'DDY': lambda a: C(0)}
COMPARE = ('SNE', 'SEQ', 'SGT', 'SGE', 'SLT', 'SLE')


def run(lines, constants, samplers):
    """the program's registers at its end; constants: {buffer: {byte: expression}}, samplers: {slot: picture}"""
    registers, handles = {}, {}

    def source(word, k, scalar=False):
        minus = word.startswith('-')
        word = word[minus:]
        whole = word.startswith('|')
        word = word.replace('|', '')
        name, swizzle = re.match(r'^(\{[^}]*\}|\w+(?:\.attrib)?(?:\[[^\]]*\])?)(?:\.([xyzw]+))?$', word).groups()
        swizzle = swizzle or ('x' if scalar else AXES)
        c = AXES.index((swizzle + swizzle[-1] * 4)[k])
        if name.startswith('{'):
            values = [float(x) for x in name[1:-1].split(',')]
            e = C((values + [0] * 4)[c])
        elif name.startswith('fragment.attrib'):
            e = E('s', (), 'a%s.%s' % (re.search(r'\[(\d+)\]', name).group(1), AXES[c]))
        elif name.startswith('fragment'):
            e = E('s', (), name + '.' + AXES[c])
        else:
            e = registers.setdefault(name, [C(0)] * 4)[c]
        e = fn('abs', e) if whole else e
        return neg(e) if minus else e
    skip = []
    for line in lines:
        word = line.split()[0]
        if word == 'IF':
            skip.append(True)
        elif word == 'ELSE':
            skip[-1] = False
        elif word == 'ENDIF':
            skip.pop()
        if word in ('IF', 'ELSE', 'ENDIF', 'REP', 'REP.S', 'ENDREP') or any(skip):
            continue
        match = re.match(r'^(\w[\w.]*)\s+(.*)$', line)
        if not match:
            continue
        op, args = match.group(1), split(match.group(2))
        kind, flags = op.split('.')[0], op.split('.')[1:]
        target, mask = re.match(r'^([\w.]+?(?:\[\d+\])?|\w+)(?:\.([xyzw]+))?$', args[0]).groups()
        parts, args, new = [AXES.index(c) for c in mask or AXES], args[1:], {}
        if kind == 'LDC':
            buffer, at = map(int, re.match(r'^buf(\d+)\[(\d+)\]$', args[0]).groups())
            if 'U64' in op:
                handles[target] = at // 8
                continue
            for k in parts:
                byte = at + 4 * (k if 'X4' in op else 0)
                new[k] = constants.get(buffer, {}).get(byte) or E('s', (), 'buf%d[%d]' % (buffer, byte))
        elif kind == 'TEX':
            slot = handles[re.search(r'handle\((\w+)\.x\)', line).group(1)]
            u, v = source(args[0], 0), source(args[0], 1)
            new = {k: E('tex', (u, v), (samplers.get(slot, 'tex%d' % slot), AXES[k])) for k in parts}
        elif kind in ('DP2', 'DP3', 'DP4'):
            rows = [[source(a, i) for i in range(int(kind[2]))] for a in args[:2]]
            total = C(0)
            if kind == 'DP3' and all([show(x) for x in row] == ['Np.x', 'Np.y', 'Np.z'] for row in rows):
                total = C(1)
            else:
                for a, b in zip(*rows):
                    total = add(total, mul(a, b))
            new = dict.fromkeys(parts, total)
        elif kind in SCALAR:
            new = dict.fromkeys(parts, fn(SCALAR[kind], source(args[0], 0, True)))
        elif kind == 'POW':
            new = dict.fromkeys(parts, fn('pow', source(args[0], 0, True), source(args[1], 0, True)))
        else:
            for k in parts:
                values = [source(a, k) for a in args]
                if kind in COMPARE:
                    new[k] = fn(kind[1:].lower(), *values[:2])
                    if any(f[0] in 'US' and f != 'SAT' for f in flags):      # (whole numbers: true is -1)
                        new[k] = neg(new[k])
                else:
                    new[k] = VECTOR[kind](*values)
        if 'SAT' in flags:
            new = {k: fn('sat', v) for k, v in new.items()}
        if kind in ('MAD', 'ADD') and {0, 1, 2} <= set(new):
            # the relief map's normal turned into the world: from here on it has a name of its own
            texts = [show(new[k]) for k in range(3)]
            if all('NormalMap' in t and 'Np' not in t and all('.%s*2 + -1)' % c in t for c in 'xyz') for t in texts):
                new.update({k: E('s', (), 'Np.' + AXES[k]) for k in range(3)})
        row = list(registers.setdefault(target, [C(0)] * 4))
        for k, v in new.items():
            row[k] = v
        registers[target] = row
    return registers


def reflection(data):
    """the names of a shader's pictures and number blocks, by slot"""
    marks = [m.start() for m in re.finditer(rb'_DIC', data)]

    def names(at):
        out = []
        for i in range(1, struct.unpack_from('<i', data, at + 4)[0] + 1):
            p = struct.unpack_from('<Q', data, at + 16 * i + 16)[0]
            out.append(data[p + 2:p + 2 + struct.unpack_from('<H', data, p)[0]].decode())
        return out
    for at in range(0x60, len(data) - 64, 8):      # (the pixel stage: five dictionaries, four first numbers, the table of slots)
        v = struct.unpack_from('<5Q4iQ', data, at)
        if v[:2] == (marks[0], marks[1]):
            slot = lambda k: struct.unpack_from('<i', data, v[9] + 4 * k)[0]
            return ({slot(v[6] + i): n for i, n in enumerate(names(v[2]) if v[2] else [])},
                    {slot(v[7] + i): n for i, n in enumerate(names(v[3]) if v[3] else [])})


NOT_CODE = ('!!', 'OPTION', 'CBUFFER', 'ATTRIB', 'OUTPUT', 'TEMP', 'LONG', 'SHORT', '#', 'BUFFER', 'PARAM')


def material(model, m):
    """a material's program: its registers at the end, with the material's own numbers in it"""
    path = gmm.ROM + model + '/' + m['name'] + '.bnsh_fsh'
    with open(path, 'rb') as f:
        samplers, buffers = reflection(f.read())
    lines = [q.strip().rstrip(';') for q in nvtext.text(path)[0].split('\n') if q.strip() and not q.startswith(NOT_CODE)]
    constants = {}
    for slot, name in buffers.items():
        into = constants[slot] = {}
        if name == 'floatConstant':
            into.update({4 * i: C(round(v or 0, 5)) for i, v in enumerate(m['values'].values())})
        elif name == 'vector3Constant':
            into.update({16 * i + 4 * j: C(round(v[j], 5)) for i, v in enumerate(m['colours'].values()) for j in range(3)})
        elif name == 'boolConstant':
            into.update({4 * i: C(v or 0) for i, v in enumerate(m['switches'].values())})
        elif name == 'lightConstant':
            into.update({4 * j: E('s', (), 'L.' + AXES[j]) for j in range(3)})
        elif name == 'worldViewProjConstant':
            into.update({304 + 4 * j: E('s', (), 'Eye.' + AXES[j]) for j in range(3)})
    return run([q for q in lines if q != 'END'], constants, samplers)
