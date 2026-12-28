"""A graph's formulas as lines of GLSL: what is used twice or grows long gets a name of its own."""
import collections
import itertools
import re

PAIRS = {'uv0', 'uv1', 'uv2', 'coef', 'screenUv', 'fresnel'}      # names that are a vec2 themselves
TESTS = {'lt': '<', 'le': '<=', 'gt': '>', 'ge': '>=', 'eq': '==', 'ne': '!='}
CALLS = {'norm': 'normalize(%s)', 'len': 'length(%s)', 'ilen': '1.0/length(%s)', 'rsq': 'inversesqrt(%s)', 'sqrt': 'sqrt(%s)', 'b2f': 'float(%s)',
         'sat': 'clamp(%s, 0.0, 1.0)'}
KINDS = {0: 'bool', 1: 'float', 2: 'vec2', 3: 'vec3', 4: 'vec4'}


def bare(s):
    """without the brackets around all of it"""
    if s[:1] == '(' and s[-1:] == ')':
        depth = 0
        for i, c in enumerate(s):
            depth += (c == '(') - (c == ')')
            if depth == 0:
                return s[1:-1] if i == len(s) - 1 else s
    return s


def point(v):
    return v if re.search(r'[.en]', v) else v + '.0'


def below(s):
    """as a divisor"""
    return s if not re.search(r'[*/]', s) or s[0] == '(' else '(' + s + ')'


class Text:
    def __init__(self, graph, limit=90):
        self.g, self.limit, self.text, self.width = graph, limit, {}, {}

    def size(self, x):
        """how many parts a node has; 0 for a truth"""
        if x not in self.width:
            t = self.g.nodes[x]
            op = t[0]
            if op in TESTS:
                n = 0
            elif op in ('sym3', 'num3', 'v3', 'sym2', 'num2', 'v2'):
                n = int(op[-1])
            elif op == 'tex':
                n = len(t[2])
            elif op in ('sym', 'num', 'dot', 'len', 'ilen', 'b2f'):
                n = 1
            else:
                n = max([self.size(y) for y in t[1:] if isinstance(y, int)] or [1])
            self.width[x] = int(n)
        return self.width[x]

    def kids(self, x):
        t = self.g.nodes[x]
        if t[0] == 'tex':
            w = self.g.fold(t[3], t[4])
            if self.g.nodes[w][0] != 'v2':
                return [w]
        return [y for y in t[1:] if isinstance(y, int)]

    def lines(self, roots, names):
        """'name = formula;' for each root, after the lines of what they share"""
        uses, todo, seen, out, count = collections.Counter(roots), list(dict.fromkeys(roots)), set(), [], itertools.count()
        while todo:
            x = todo.pop()
            if x not in seen:
                seen.add(x)
                for y in self.kids(x):
                    uses[y] += 1 + (self.g.nodes[x][0] == 'sq')
                    todo.append(y)

        def written(x):
            if x not in self.text:
                for y in self.kids(x):
                    written(y)
                s = self.form(x)
                plain = self.g.nodes[x][0] in ('sym', 'num', 'sym3', 'num3', 'sym2', 'num2')
                long = len(s.replace('normalize(N)', 'N'))
                if x not in roots and not plain and (uses[x] > 1 and long > 14 or long > self.limit):
                    out.append('%s t%d = %s;' % (KINDS[self.size(x)], next(count), bare(s)))
                    s = out[-1].split()[1]
                self.text[x] = s
            return self.text[x]
        for x, name in zip(roots, names):
            out.append('%s = %s;' % (name, bare(written(x))))
        return out

    def wide(self, x, n):
        """a node's text as a vector of n parts"""
        s = self.text[x]
        return s if self.size(x) == n or n < 2 else 'vec%d(%s)' % (n, bare(s))

    def where(self, u, v):
        """a picture's coordinates"""
        w = self.g.fold(u, v)
        if self.g.nodes[w][0] == 'v2' or w not in self.text:
            return 'vec2(%s, %s)' % (bare(self.text[u]), bare(self.text[v]))
        return bare(self.wide(w, 2))

    def name(self, op, s):
        if op == 'sym':
            return re.sub(r'^P\.([xyzw])$', lambda m: 'P.' + 'rgba'['xyzw'.index(m.group(1))], s)
        m, n = re.match(r'(\w+)v\[(\d+)\]$', s), int(op[-1])
        if m:
            k, i = m.group(1), int(m.group(2))
            return 'K3(%d)' % i if k == 'K' and n == 3 else 'vec%d(%s)' % (n, ', '.join('%s[%d]' % (k, i + j) for j in range(n)))
        return 'P.rgb' if s == 'P' and n == 3 else s if n == 3 or s in PAIRS else s + '.xy'

    def total(self, L):
        T, g, s = self.text, self.g, ''
        for y in sorted(L, key=lambda y: (T[y].startswith('-'), g.value(y) is not None, T[y])):
            s += ' - ' + T[y][1:] if T[y].startswith('-') and s else (' + ' if s else '') + T[y]
        return '(' + s + ')'

    def product(self, L):
        T, g = self.text, self.g
        sign = '-' if g.value(L[0]) == -1 else ''
        L = L[1:] if sign else L
        over = sorted((T[y] for y in L if g.nodes[y][0] != 'inv'), key=lambda q: (not re.match(r'[\d.]', q), q))
        return sign + ('*'.join(over) or '1.0') + ''.join('/' + below(T[g.nodes[y][1]]) for y in L if g.nodes[y][0] == 'inv')

    def bound(self, op, L):
        """max and min; max(min(x, c), 0) is clamp(x, 0, c)"""
        g, S = self.g, [bare(self.text[y]) for y in L]
        if op == 'max' and 0 in (g.value(L[0]), g.value(L[1])):
            m = g.nodes[L[0] if g.value(L[1]) == 0 else L[1]]
            c = [y for y in m[1:] if m[0] == 'min' and g.value(y) is not None]
            if c:
                x = next(y for y in m[1:] if y != c[0])
                if x in self.text:
                    return 'clamp(%s, 0.0, %s)' % (bare(self.text[x]), g.nodes[c[0]][1])
        order = sorted(range(len(L)), key=lambda i: (g.nodes[L[i]][0] in ('num', 'num3'), S[i]))
        return '%s(%s)' % (op, ', '.join(S[i] for i in order))

    def form(self, x):
        g, T, t = self.g, self.text, self.g.nodes[x]
        op, L, n = t[0], list(t[1:]), self.size(x)
        if op == 'tex':
            at = self.where(t[3], t[4])
            read = 'frame(%s)' % at if t[1] == 'frameTex' else 'texture(%s, %s)' % (t[1], at)
            return read + '.' + {'x': 'r', 'y': 'g', 'z': 'b', 'w': 'a'}.get(t[2], t[2])
        if op == 'num':
            return point(t[1])
        if op in ('sym', 'sym2', 'sym3'):
            return self.name(op, t[1])
        if op in ('num3', 'num2'):
            return 'vec%d(%s)' % (n, ', '.join(point(v) for v in L))
        if op == '+':
            return self.total(L)
        if op == '*':
            return self.product(L)
        A = [T[y] if isinstance(y, int) else y for y in L]
        S = [bare(a) if isinstance(a, str) else a for a in A]
        if op in ('v3', 'v2'):
            return 'vec%d(%s)' % (len(S), ', '.join(S))
        if op == 'inv':
            return '1.0/' + below(A[0])
        if op == 'sq':
            return '(%s*%s)' % (A[0], A[0])
        if op in ('max', 'min'):
            return self.bound(op, L)
        if op == 'dot':
            return 'dot(%s)' % ', '.join(bare(self.wide(y, max(map(self.size, L)))) for y in L)
        if op in ('mix', 'pow'):
            return '%s(%s)' % (op, ', '.join([bare(self.wide(L[0], n)), bare(self.wide(L[1], n))] + S[2:]))
        if op in CALLS:
            return CALLS[op] % S[0]
        if op in TESTS:
            return '(%s %s %s)' % (A[0], TESTS[op], A[1])
        return '%s(%s)' % (op, ', '.join(str(a) for a in S))
