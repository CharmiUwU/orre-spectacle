"""Formulas in one agreed form: sums and products are flat and sorted, a program's detours fall out, and the three colour channels fold
back into one vector line.

A node is a tuple: its operation, then other nodes by their number, or words. sym is a number with a name, sym2 and sym3 are vectors with
one, num2 and num3 vectors of numbers, v2 and v3 vectors that had to stay written out part by part."""
import hashlib
import itertools
import re

# operations whose operands may change places
EITHER = {'max', 'min', 'dot', 'eq', 'ne', 'and', 'or'}


def digest(x):
    return hashlib.md5(repr(x).encode()).hexdigest()


class Graph:
    def __init__(self):
        self.nodes, self.known, self.key = [], {}, []
        self.order = []     # for each node: what stays the same between the three channels, and the detail that breaks ties
        self.folded = {}

    # ------------------------------------------------------------------------------------------------ making nodes
    def mk(self, op, *a):
        t = (op,) + a
        if t not in self.known:
            self.known[t] = len(self.nodes)
            self.nodes.append(t)
            a = tuple(x.replace('normalize(N)', 'N') if isinstance(x, str) else x for x in a)      # both stand in the same place
            self.key.append(digest((op,) + tuple(self.key[x] if isinstance(x, int) else x for x in a)))
            self.order.append(self.shape(op, a))
        return self.known[t]

    def shape(self, op, a):
        if op == 'sym':
            part, word = re.match(r'(.*)\.([xyzw])$', a[0]), re.match(r'(\w+)\[(\d+)\]$', a[0])
            if part:
                return 's:' + part[1], str('xyzw'.index(part[2]))
            return ('s:' + word[1], '%04d' % int(word[2])) if word else ('s:' + a[0], '')
        same, detail = [self.order[x][0] if isinstance(x, int) else x for x in a], self.key[-1]
        if op == 'tex':
            same[1], detail = '#', a[1]                     # the channel that is read
        if op in ('+', '*') or op in EITHER:
            same.sort()
        return digest((op, same)), detail

    def num(self, v):
        return self.mk('num', '%.7g' % (float(v) + 0.0))

    def sym(self, s):
        return self.mk('sym', s)

    def value(self, x):
        """the number a node is, or None"""
        return float(self.nodes[x][1]) if self.nodes[x][0] == 'num' else None

    def is_(self, x, name):
        return self.nodes[x] == ('sym', name)

    def ordered(self, nodes):
        return sorted(nodes, key=lambda i: self.order[i])

    def under(self, x):
        """every node a node is made of, itself included"""
        todo, seen = [x], set()
        while todo:
            y = todo.pop()
            if y not in seen:
                seen.add(y)
                todo += [z for z in self.nodes[y][1:] if isinstance(z, int)]
        return seen

    # ------------------------------------------------------------------------------------------------ sums
    def terms(self, x):
        return list(self.nodes[x][1:]) if self.nodes[x][0] == '+' else [x]

    def add(self, *xs):
        L, c = [], 0.0
        for y in itertools.chain.from_iterable(self.terms(x) for x in xs):
            v = self.value(y)
            if v is None:
                L.append(y)
            else:
                c += v
        for y in list(L):
            n = self.neg(y)
            if y in L and n in L and n != y:
                L.remove(y)
                L.remove(n)
        L = self.ordered(L)
        for rule in (self.mixed, self.weighted):
            made = rule(L, c)
            if made is not None:
                return made
        if abs(c) > 1e-9:
            L.append(self.num(c))
        if len(L) < 2:
            return L[0] if L else self.num(0)
        together = self.together(L)
        return self.mk('+', *self.ordered(L)) if together is None else together

    def together(self, L):
        """y - x*y  ->  y*(1 - x)"""
        if len(L) != 2:
            return None
        for p, q in (L, L[::-1]):
            c, rest = self.scaled(q)
            if self.value(p) is not None or c != -1 or self.scaled(p)[0] < 0:
                continue
            rest = list(rest)
            if all(f in rest for f in self.factors(p)):
                for f in self.factors(p):
                    rest.remove(f)
                if rest:
                    return self.mul(p, self.add(self.num(1), self.neg(self.mul(*rest))))
        return None

    def mixed(self, L, c):
        """b1 + b2 + t*(a - b1 - b2) + rest  ->  mix(b1 + b2, a, t) + rest"""
        for q in L:
            parts = self.factors(q) if self.nodes[q][0] == '*' else []
            for i, f in enumerate(parts):
                if self.nodes[f][0] != '+':
                    continue
                rest, minus = list(L), []
                rest.remove(q)
                for y in self.terms(f):
                    if self.neg(y) in rest:
                        rest.remove(self.neg(y))
                        minus.append(y)
                a, t = [y for y in self.terms(f) if y not in minus], self.mul(*(parts[:i] + parts[i + 1:]))
                if minus and a and self.value(t) is None:
                    return self.add(self.mk('mix', self.add(*[self.neg(y) for y in minus]), self.add(*a), t), *rest, self.num(c))
        return None

    def weighted(self, L, c):
        """a*(1 - t) + b*t  ->  mix(a, b, t)"""
        one = self.num(1)
        for p, q in itertools.permutations(L, 2):
            for f in self.factors(p):
                terms = self.terms(f)
                if p == q or len(terms) != 2 or one not in terms:
                    continue
                t = self.neg(next(y for y in terms if y != one))
                a, b = self.factors(p), self.factors(q)
                if self.value(t) is not None or self.scaled(t)[0] <= 0 or not all(y in b for y in self.factors(t)):
                    continue
                a.remove(f)
                for y in self.factors(t):
                    b.remove(y)
                if a and b and not (len(b) == 1 and self.value(b[0]) is not None):
                    rest = list(L)
                    rest.remove(p)
                    rest.remove(q)
                    return self.add(self.mk('mix', self.mul(*a), self.mul(*b), t), *rest, self.num(c))
        return None

    def neg(self, x):
        v = self.value(x)
        if v is not None:
            return self.num(-v)
        if self.nodes[x][0] == '+':
            return self.mk('+', *self.ordered(self.neg(y) for y in self.nodes[x][1:]))
        return self.mul(self.num(-1), x)

    # ------------------------------------------------------------------------------------------------ products
    def factors(self, x):
        return list(self.nodes[x][1:]) if self.nodes[x][0] == '*' else [x]

    def scaled(self, x):
        """a product as its number and the rest"""
        L = self.factors(x)
        v = self.value(L[0])
        return (v, L[1:]) if v is not None and len(L) > 1 else (1.0, L)

    def mul(self, *xs):
        L, c = [], 1.0
        for y in itertools.chain.from_iterable(self.factors(x) for x in xs):
            v = self.value(y)
            if v is None:
                L.append(y)
            else:
                c *= v
        if c == 0:
            return self.num(0)
        L = self.ordered(L)
        if not L:
            return self.num(c)
        if abs(c - 1) > 1e-7:
            L = [self.num(c)] + L
        return L[0] if len(L) == 1 else self.mk('*', *L)

    def inv(self, x):
        v = self.value(x)
        if v:
            return self.num(1 / v)
        if self.nodes[x][0] == 'inv':
            return self.nodes[x][1]
        c, rest = self.scaled(x)
        return self.mk('inv', x) if c == 1 else self.mul(self.num(1 / c), self.inv(self.mul(*rest)))

    def fn(self, op, *a):
        return self.mk(op, *(self.ordered(a) if op in EITHER else a))

    # ------------------------------------------------------------------------------------------------ channels
    def fold(self, *x):
        """two or three formulas that differ only in the channel as one"""
        if x not in self.folded:
            self.folded[x] = None
            self.folded[x] = self.channels(x)
        return self.folded[x]

    def channels(self, x):
        n, T = len(x), [self.nodes[y] for y in x]
        apart, op = 'v%d' % n, T[0][0]
        if len(set(x)) == 1:
            return x[0]
        if {(t[0], len(t)) for t in T} != {(op, len(T[0]))}:
            return self.mk(apart, *x)
        if op == 'sym':
            S = [t[1] for t in T]
            if [s[-2:] for s in S] == ['.x', '.y', '.z'][:n] and len({s[:-2] for s in S}) == 1:
                return self.mk('sym%d' % n, S[0][:-2])
            m = [re.match(r'(\w+)\[(\d+)\]$', s) for s in S]
            if all(m) and len({q.group(1) for q in m}) == 1 and [int(q.group(2)) - int(m[0].group(2)) for q in m] == list(range(n)):
                return self.mk('sym%d' % n, 'light' if S[0] == 'K[0]' and n == 3 else '%sv[%s]' % m[0].groups())
        elif op == 'num':
            return self.mk('num%d' % n, *[t[1] for t in T])
        elif op == 'tex':
            if [t[2] for t in T] == list('xyz')[:n] and len({(t[1],) + t[3:] for t in T}) == 1:
                return self.mk('tex', T[0][1], 'rgb'[:n], *T[0][3:])
        elif op in ('+', '*') or op in EITHER:
            return self.matched(x, op, T)
        elif op != 'dot':
            columns = list(zip(*[t[1:] for t in T]))
            if all(len({isinstance(a, int) for a in col}) == 1 and (isinstance(col[0], int) or len(set(col)) == 1) for col in columns):
                return self.mk(op, *[self.fold(*col) if isinstance(col[0], int) else col[0] for col in columns])
        return self.mk(apart, *x)

    def matched(self, x, op, T):
        """sums and products: which operand of one channel belongs to which of the others"""
        rest, out = [list(t[1:]) for t in T[1:]], []
        for first in T[0][1:]:
            best = None
            choices = [[y for y in dict.fromkeys(r) if self.order[y][0] == self.order[first][0]] for r in rest]
            for others in itertools.product(*choices):
                w = self.fold(first, *others)
                bad = self.apart(w)
                if best is None or bad < best[0]:
                    best = bad, others, w
            if best is None:
                return self.mk('v%d' % len(x), *x)
            for r, y in zip(rest, best[1]):
                r.remove(y)
            out.append(best[2])
        whole = self.mul(*out) if op == '*' else self.add(*out) if op == '+' else self.mk(op, *self.ordered(out))
        return self.mk('v3', *x) if len(x) == 3 and self.apart(whole) >= 3 else whole

    def apart(self, x):
        """how many places had to stay written out part by part"""
        return sum(self.nodes[y][0] in ('v2', 'v3') for y in self.under(x))
