"""The assembly text of a compiled effect program: its instructions, and for vertex programs a numpy function that runs them.

Registers hold 32 bits a part: .F reads them as floats, .S and .U as integers. A comparison gives 1.0 or 0.0, for integers -1 or 0.
.SAT clamps to 0..1, .CC also sets the condition code that IF, BRK and KIL ask for, LDC reads a constant buffer at a byte offset."""
import re

import numpy as np

PARTS = 'xyzw'
HEAD = ('OPTION', 'TEMP', 'SHORT', 'LONG', 'GROUP_SIZE', 'ATTRIB', 'OUTPUT', 'CBUFFER', 'STORAGE', 'PARAM', 'TEXTURE')
MEMORY = re.compile(r'^(\w+)\[(.*)\](?:\.([xyzw]+))?$')
ADDRESS = re.compile(r'^(?:(R\d+)\.([xyzw]))?(?:\s*\+?\s*(\d+))?$')
TARGET = re.compile(r'^(.*?)(?:\.([xyzw]{1,4}))?(?:\((NE|EQ)(?:\.([xyzw]))?\))?$')
CONDITION = re.compile(r'(NE|EQ)\.([xyzw])')
INPUT = re.compile(r'^(vertex|fragment)\.')
COMPARE = {'SLT': '<', 'SGE': '>=', 'SGT': '>', 'SLE': '<=', 'SEQ': '==', 'SNE': '!='}


class Operand:
    """a source: a register, an input or four constants, with its sign, magnitude and the order of its parts"""
    __slots__ = ('neg', 'abs', 'base', 'order', 'const')

    def __init__(self, s):
        s = s.strip()
        self.neg = s.startswith('-')
        s = s[self.neg:].strip()
        self.abs = s.startswith('|')
        if self.abs:
            s = s.strip('|').strip().removeprefix('-')
        m = re.match(r'^\{([^}]*)\}(?:\.([xyzw]+))?$', s)
        if m:
            self.const = ([float(x) for x in m.group(1).split(',')] + [0.0] * 3)[:4]
        else:
            self.const = None
            m = re.match(r'^(.*?)(?:\.([xyzw]{1,4}))?$', s)
        self.base, order = m.groups()
        self.order = PARTS if order is None else order * 4 if len(order) == 1 else order


def arguments(s):
    """the arguments of an instruction, split at the commas outside of brackets"""
    out, depth = [''], 0
    for c in s:
        depth += (c in '{[(') - (c in '}])')
        if c == ',' and depth == 0:
            out.append('')
        else:
            out[-1] += c
    return [x.strip() for x in out if x.strip()]


class Assembly:
    def __init__(self, text):
        self.instructions, self.alias, self.buffers = [], {}, {}
        for line in text.split('\n')[1:]:
            line = line.strip().rstrip(';').strip()
            if line == 'END':
                break
            op, _, rest = line.partition(' ')
            if op in HEAD:
                m = re.match(r'^(\w+)(?:\[\])?\s*=\s*(.*)$', rest)
                if m and op == 'CBUFFER':
                    self.buffers[m.group(1)] = int(re.search(r'buffer\[(\d+)\]', m.group(2)).group(1))
                elif m and op == 'OUTPUT' and '{' not in m.group(2):
                    self.alias[m.group(1)] = m.group(2).strip()
            elif line and line[0] != '#':
                self.instructions.append((op, arguments(rest), line))


def kind(mods):
    """how an instruction reads its registers: F, I or U"""
    found = [m[0] for m in mods if m in ('F', 'F32', 'F16', 'S', 'S32', 'U', 'U32')]
    return {'F': 'F', 'S': 'I', 'U': 'U'}[found[-1]] if found else 'F'


class Vertex:
    """a vertex program as a function of numpy arrays, one row for each vertex"""

    def __init__(self, text):
        self.code = Assembly(text)
        self.names, self.lines, self.depth, self.loops = set(), [], 1, []
        for op, args, line in self.code.instructions:
            self.instruction(op.split('.')[0], op.split('.')[1:], args, line)
        self.lines.append(' return {%s}' % ', '.join('%r: %s' % (v[2:], v) for v in sorted(self.names) if v.startswith('v_result')))
        head = ['def f(n, IN, CB):', ' ONE = np.ones(n, bool)', ' M = ONE', ' stack = []', ' ccx = ccy = ccz = ccw = np.zeros(n, bool)']
        head += [' %s = np.zeros(n, U)' % v for v in sorted(self.names)]
        scope = {'np': np, 'F': np.float32, 'I': np.int32, 'U': np.uint32, 'whole': whole, 'divide': divide, 'remainder': remainder}
        exec(compile('\n'.join(head + self.lines), '<vertex program>', 'exec'), scope)
        self.function = scope['f']

    def put(self, s):
        self.lines.append(' ' * self.depth + s)

    def register(self, base, c):
        v = 'v_%s_%s' % (re.sub(r'[^A-Za-z0-9]', '_', self.code.alias.get(base, base)), c)
        self.names.add(v)
        return v

    def source(self, o, c, ty):
        q = o.order[c]
        if o.const is not None:
            t = o.const[PARTS.index(q)]
            e = 'F(%r)' % t if ty == 'F' else 'U(%d)' % (int(t) & 0xFFFFFFFF) if ty == 'U' else 'I(%d)' % int(t)
        elif INPUT.match(o.base):
            e = 'IN[%r][:,%d].view(%s)' % (o.base, PARTS.index(q), ty)
        else:
            e = '%s.view(%s)' % (self.register(o.base, q), ty)
        e = 'np.abs(%s)' % e if o.abs else e
        return e if not o.neg else '(-%s)' % e if ty != 'U' else '(U(0)-%s)' % e

    def assign(self, target, value, ty, sat, cc, scalar=False):
        """value: function(part) -> expression; scalar: the same for every part"""
        base, mask, cond, part = TARGET.match(target).groups()
        where = 'M' if not cond else '(M & %scc%s)' % ('' if cond == 'NE' else '~', part or 'x')
        done = []
        for i, c in enumerate(mask or PARTS):
            if scalar and not i:
                self.put('s_ = ' + value(0))
            e = 's_' if scalar else value(PARTS.index(c))
            if sat:
                e = 'np.fmin(np.fmax(%s, F(0)), F(1))' % e      # not a number becomes 0, as in the chip
            self.put('t%d_ = np.broadcast_to(np.asarray(%s, dtype=%s), (n,))' % (i, e, ty))
            done.append((c, 't%d_' % i))
        for c, t in done:
            v = self.register(base, c)
            self.put('%s = np.where(%s, %s.view(U), %s)' % (v, where, t, v))
            if cc:
                self.put('cc%s = np.where(M, %s != 0, cc%s)' % (c, t, c))

    def flow(self, o, line):
        """branches and loops: M holds the rows that are being worked on, B the rows that have left a loop"""
        c = CONDITION.search(line)
        test = '' if not c else ('' if c.group(1) == 'NE' else '~') + 'cc' + c.group(2)
        out = ' & ~B%d' % self.loops[-1] if self.loops else ''
        if o == 'IF':
            self.put('stack.append((M, %s)); M = M & (%s)' % (test, test))
        elif o == 'ELSE':
            self.put('M = stack[-1][0] & ~(stack[-1][1])')
        elif o == 'ENDIF':
            self.put('M = stack.pop()[0]' + out)
        elif o == 'REP':
            k = len(self.lines)
            self.loops.append(k)
            self.put('SAVE%d = M; B%d = np.zeros(n, bool)' % (k, k))
            self.put('while M.any():')
            self.depth += 1
        elif o == 'BRK':
            k = self.loops[-1]
            self.put('B%d = B%d | (M & %s); M = M & ~B%d' % (k, k, test or 'ONE', k))
        else:
            k = self.loops.pop()
            self.depth -= 1
            self.put('M = SAVE%d%s' % (k, ' & ~B%d' % self.loops[-1] if self.loops else ''))

    def load(self, target, place, mods, cc):
        """LDC: a constant, at an offset that may stand in a register"""
        buf, addr = MEMORY.match(place).group(1, 2)
        reg, part, off = ADDRESS.match(addr).groups()
        off, store = int(off or 0), 'CB[%d]' % self.code.buffers[buf]
        width = max([1] + [int(m[-1]) for m in mods if re.match(r'^[FSU]\d+X\d$', m)])
        if reg:
            self.put('ad_ = np.clip((%s.view(I) + %d) >> 2, 0, len(%s) - 4)' % (self.register(reg, part), off, store))
            self.assign(target, lambda c: '%s[ad_ + %d]' % (store, c) if c < width else 'np.zeros(n, U)', 'U', False, cc)
        else:
            self.assign(target, lambda c: '%s[%d]' % (store, off // 4 + c) if c < width else 'U(0)', 'U', False, cc)

    def instruction(self, o, mods, a, line):
        if o in ('IF', 'ELSE', 'ENDIF', 'REP', 'ENDREP', 'BRK'):
            return self.flow(o, line)
        sat, cc, ty = 'SAT' in mods, 'CC' in mods, kind(mods)
        if o == 'LDC':
            return self.load(a[0], a[1], mods, cc)
        args = [Operand(x) for x in a[1:]]

        def s(k, c, t=ty):
            return self.source(args[k], c, t)

        def put(value, t=ty, scalar=False, sat=sat):
            self.assign(a[0], value, t, sat, cc, scalar)
        if o == 'MOV':
            put(lambda c: s(0, c))
        elif o in ('ADD', 'MUL', 'AND'):
            put(lambda c: '%s %s %s' % (s(0, c), {'ADD': '+', 'MUL': '*', 'AND': '&'}[o], s(1, c)))
        elif o == 'MAD':
            put(lambda c: '%s * %s + %s' % (s(0, c), s(1, c), s(2, c)))
        elif o in ('DIV', 'MOD'):
            f = '%s / %s' if ty == 'F' else 'divide(%s, %s)' if o == 'DIV' else 'remainder(%s, %s)'
            put(lambda c: f % (s(0, c), s(1, c)))
        elif o in ('DP3', 'DP4'):
            put(lambda c: ' + '.join('%s * %s' % (s(0, j), s(1, j)) for j in range(int(o[2]))), scalar=True)
        elif o in ('MIN', 'MAX'):                           # of a number and not-a-number the chip takes the number
            put(lambda c: 'np.f%s(%s, %s)' % (o.lower(), s(0, c), s(1, c)))
        elif o in COMPARE:
            yes, no = {'F': ('F(1)', 'F(0)'), 'I': ('I(-1)', 'I(0)'), 'U': ('U(0xFFFFFFFF)', 'U(0)')}[ty]
            put(lambda c: 'np.where(%s %s %s, %s, %s)' % (s(0, c), COMPARE[o], s(1, c), yes, no))
        elif o in ('FLR', 'FRC'):
            f = {'FLR': 'np.floor(%s)', 'FRC': '(lambda x: x - np.floor(x))(%s)'}[o]
            put(lambda c: f % s(0, c, 'F'), 'F')
        elif o == 'TRUNC':
            put(lambda c: 'whole(%s, %s)' % (s(0, c, 'F'), ty), sat=False)
        elif o == 'I2F':
            put(lambda c: 'np.asarray(%s).astype(F)' % s(0, c), 'F')
        elif o in ('RCP', 'RSQ', 'COS', 'SIN', 'LG2'):
            f = {'RCP': 'F(1) / %s', 'RSQ': 'F(1) / np.sqrt(np.abs(%s))', 'COS': 'np.cos(%s)', 'SIN': 'np.sin(%s)',
                 'LG2': 'np.log2(np.abs(%s))'}[o]
            put(lambda c: f % s(0, 0, 'F'), 'F', True)
        elif o == 'POW':
            put(lambda c: 'np.power(%s, %s)' % (s(0, 0, 'F'), s(1, 0, 'F')), 'F', True)
        else:
            raise ValueError('An effect program with an instruction this reader does not know: ' + line)

    def run(self, n, inputs, buffers):
        """inputs {'vertex.attrib[0]': (n, 4)}, buffers {number: bytes} -> {'result_attrib_3_': (n, 4)}"""
        columns = {k: np.asfortranarray(np.ascontiguousarray(v, np.float32 if v.dtype.kind == 'f' else np.int32).view(np.uint32))
                   for k, v in inputs.items()}
        constants = {k: np.frombuffer(b + bytes(64), np.uint32) for k, b in buffers.items()}
        with np.errstate(all='ignore'):
            out = self.function(n, columns, constants)
        res = {}
        for k, v in out.items():
            res.setdefault(k[:-2], np.zeros((n, 4), np.float32))[:, PARTS.index(k[-1])] = np.broadcast_to(v, (n,)).view(np.float32)
        return res


def whole(x, ty):
    """the whole part of a float as an integer, held inside its range"""
    x = np.nan_to_num(np.trunc(np.asarray(x, np.float64)), nan=0.0, posinf=2147483647.0, neginf=-2147483648.0)
    return np.clip(x, *((0, 4294967295) if ty is np.uint32 else (-2147483648, 2147483647))).astype(ty)


def divide(a, b):
    a, b = np.asarray(a).astype(np.int64), np.asarray(b).astype(np.int64)
    q = np.abs(a) // np.maximum(1, np.abs(b))
    return np.where(b == 0, -1, np.where((a < 0) != (b < 0), -q, q))


def remainder(a, b):
    a, b = np.asarray(a).astype(np.int64), np.asarray(b).astype(np.int64)
    r = np.abs(a) % np.maximum(1, np.abs(b))
    return np.where(b == 0, a, np.where(a < 0, -r, r))
