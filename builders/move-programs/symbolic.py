"""A pixel program as one expression for each of its outputs: it is run with symbols in the place of numbers.

Both sides of an IF are worked out and joined to a choice; numbers known beforehand are folded in, so that most choices fall away.
A node is a tuple: its kind, then other nodes by their number. Leaves: f, i, b (a number or truth), in (an input), cb (a constant buffer's
word), handle (a picture), opaque (never set). Comparisons give b2f (1.0, 0.0) or b2i (-1, 0); b2p is 1, 0."""
import re

from assembly import ADDRESS, CONDITION, INPUT, MEMORY, PARTS, TARGET, Assembly, Operand, kind

LEAVES = ('f', 'i', 'b', 'in', 'cb', 'opaque', 'handle')
YES, NO = ('b', True), ('b', False)
FOLDS = {'add': lambda a, b: a + b, 'mul': lambda a, b: a * b, 'neg': lambda a: -a, 'sat': lambda a: min(1.0, max(0.0, a))}
TESTS = {'lt': lambda a, b: a < b, 'le': lambda a, b: a <= b, 'gt': lambda a, b: a > b, 'ge': lambda a, b: a >= b,
         'eq': lambda a, b: a == b, 'ne': lambda a, b: a != b}
# what a truth becomes on its way through floats and integers
TURNED = {('toint', 'b2f'): 'b2p', ('tofloat', 'b2p'): 'b2f'}


class Nodes:
    """expressions, each kept once and simplified when it is made"""

    def __init__(self):
        self.nodes, self.known = [], {}

    def mk(self, *t):
        t = self.simple(t)
        if isinstance(t, int):
            return t
        if t not in self.known:
            self.known[t] = len(self.nodes)
            self.nodes.append(t)
        return self.known[t]

    def constant(self, op, kids):
        """the result when all operands are numbers"""
        values, kinds = [k[1] for k in kids], {k[0] for k in kids}
        if kinds == {'f'} and op in FOLDS:
            return 'f', float(FOLDS[op](*values))
        if kinds == {'f'} and op == 'toint':
            return 'i', int(values[0])
        if op in TESTS and kinds in ({'f'}, {'i'}):
            return 'b', TESTS[op](*values)
        return None

    def simple(self, t):
        N, op = self.nodes, t[0]
        if op == 'sel':
            c, a, b = t[1:]
            return a if a == b else self.mk('sel', N[c][1], b, a) if N[c][0] == 'not' else t
        if op in LEAVES or op in ('texq', 'comp', 'cbi'):
            return t
        kids = [N[k] for k in t[1:]]
        a, b = (kids + [None])[:2]
        done = self.constant(op, kids)
        if done:
            return done
        if op == 'add' and ('f', 0.0) in (a, b):
            return t[2] if a == ('f', 0.0) else t[1]
        if op == 'mul':
            for x, other in ((a, t[2]), (b, t[1])):
                if x in (('f', 1.0), ('f', 0.0), ('f', -1.0)):
                    return other if x[1] == 1 else self.mk('neg', other) if x[1] else ('f', 0.0)
        return self.truth(op, t, a, b)

    def truth(self, op, t, a, b):
        if op == 'not' and a[0] == 'b':
            return 'b', not a[1]
        if op == 'and':
            for x, other in ((a, t[2]), (b, t[1])):
                if x[0] == 'b':
                    return other if x[1] else NO
        for made, yes, no in (('b2f', ('f', 1.0), ('f', 0.0)), ('b2i', ('i', -1), ('i', 0))):
            if op == made and a[0] == 'b':
                return yes if a[1] else no
        if (op, a[0]) in TURNED:
            return self.mk(TURNED[op, a[0]], a[1])
        if op == 'ne' and a[0] == 'b2p' and b == ('i', 0):
            return a[1]
        return t


class Pixel:
    """the outputs of a pixel program as nodes, {'x': node, ...}

    What throws a pixel away (KIL) is left out: the renderer has the alpha test as a switch, and on the floor a text gives alpha 0 outside
    of its cube."""

    def __init__(self, text, constants):
        """constants: {(buffer, offset): number}"""
        self.code, self.tree, self.constants = Assembly(text), Nodes(), constants
        self.registers = {}
        self.mk = self.tree.mk
        self.test = dict.fromkeys(PARTS, self.mk(*NO))      # the condition code
        self.mask = self.mk(*YES)                           # when the instruction at hand is carried out
        self.branches, self.loops, self.left = [], [], []
        self.run()
        self.out = {c: v for (base, c), v in self.registers.items() if base.startswith('result.color')}

    def is_(self, node, what):
        return self.tree.nodes[node] == what

    def kids(self, x):
        k = self.tree.nodes[x]
        return [] if k[0] in LEAVES else [k[1]] if k[0] == 'comp' else [k[2]] if k[0] == 'cbi' else list(k[3:]) if k[0] == 'texq' else list(k[1:])

    def register(self, base, c):
        if (base, c) not in self.registers:
            self.registers[base, c] = self.mk('opaque', 'undef_%s_%s' % (base, c))
        return self.registers[base, c]

    def number(self, node, ty):
        """zero, whose bits are the same for all, as the kind of number an instruction reads"""
        if self.tree.nodes[node] not in (('f', 0.0), ('i', 0)):
            return node
        return self.mk('f', 0.0) if ty == 'F' else self.mk('i', 0)

    def source(self, o, c, ty):
        q = o.order[c]
        if o.const is not None:
            t = o.const[PARTS.index(q)]
            n = self.mk('f', t) if ty == 'F' else self.mk('i', int(t))
        else:
            base = self.code.alias.get(o.base, o.base)
            n = self.number(self.mk('in', base, q) if INPUT.match(base) else self.register(base, q), ty)
        pre = '' if ty == 'F' else 'i'
        n = self.mk(pre + 'abs', n) if o.abs else n
        return self.mk(pre + 'neg', n) if o.neg else n

    def assign(self, target, value, zero=None):
        """zero: what the condition code compares the values with, when the instruction sets it"""
        base, mask, cond, _ = TARGET.match(target).groups()
        if cond:
            raise ValueError('An effect program that sets a register under a condition.')
        base, mask = self.code.alias.get(base, base), mask or PARTS
        for c, v in zip(mask, [value(PARTS.index(c)) for c in mask]):
            old = self.registers.get((base, c))
            always = self.is_(self.mask, YES)
            self.registers[base, c] = v if always or old is None else self.mk('sel', self.mask, v, old)
            if zero is not None:
                t = self.mk('ne', v, zero)
                self.test[c] = t if always else self.mk('sel', self.mask, t, self.test[c])

    def asked(self, line):
        """the condition an instruction names"""
        cond, part = CONDITION.search(line).groups()
        return self.test[part] if cond == 'NE' else self.mk('not', self.test[part])

    def skip(self, i, half):
        """from inside a side that is never taken to its ENDIF, or to its ELSE as well when half is set"""
        depth = 0
        while True:
            op = self.code.instructions[i][0]
            if depth == 0 and (op == 'ENDIF' or op == 'ELSE' and half):
                return i
            depth += (op == 'IF') - (op == 'ENDIF')
            i += 1

    def run(self):
        i = 0
        while i < len(self.code.instructions):
            op, args, line = self.code.instructions[i]
            i += 1
            o, mods = op.split('.')[0], op.split('.')[1:]
            if o in ('IF', 'ELSE', 'ENDIF', 'REP', 'ENDREP', 'BRK'):
                i = self.flow(o, line, i)
            elif o != 'KIL' and not self.is_(self.mask, NO):
                self.instruction(o, mods, args, line)

    def flow(self, o, line, i):
        """branches and loops -> the next instruction. A loop here only stands around the cases of a switch: each of them leaves it"""
        mk = self.mk
        if o == 'IF':
            t = self.asked(line)
            self.branches.append((self.mask, t, len(self.left)))
            self.mask = mk('and', self.mask, t)
        elif o == 'ELSE':
            self.mask = mk('and', self.branches[-1][0], mk('not', self.branches[-1][1]))
        elif o == 'ENDIF':
            self.mask, _, n = self.branches.pop()
            for b in self.left[n:]:
                self.mask = mk('and', self.mask, mk('not', b))
        elif o == 'REP':
            self.loops.append((self.mask, len(self.left)))
        elif o == 'ENDREP':
            if not self.is_(self.mask, NO):
                raise ValueError('An effect program with a loop that begins again.')
            self.mask, n = self.loops.pop()
            del self.left[n:]
        else:
            t = self.asked(line)
            b = mk('and', self.mask, t)
            if not self.is_(b, NO):
                self.left.append(b)
                self.mask = mk('and', self.mask, mk('not', t))
        if o in ('IF', 'ELSE') and self.is_(self.mask, NO):
            return self.skip(i, o == 'IF')
        return i

    def load(self, target, place):
        """LDC: a word of a constant buffer, at an offset that may be worked out"""
        name, address = MEMORY.match(place).group(1, 2)
        reg, part, off = ADDRESS.match(address).groups()
        buffer, off = self.code.buffers[name], int(off or 0)
        at = self.number(self.register(reg, part), 'I') if reg else self.mk('i', 0)
        if self.tree.nodes[at][0] == 'i':
            off += self.tree.nodes[at][1]

            def value(c):
                number = self.constants.get((buffer, off + 4 * c))
                return self.mk('cb', buffer, off + 4 * c) if number is None else self.mk('f', number)
        else:
            def value(c):
                return self.mk('cbi', buffer, at, off + 4 * c)
        self.assign(target, value)

    def picture(self, o, target, args, sat):
        """a picture read at coordinates; TXP divides them by the fourth, TXL has the level there"""
        at = Operand(args[0])
        handle = self.registers[re.match(r'handle\((D\d+)\.x\)', args[1]).group(1), 'x']
        where = [self.source(at, k, 'F') for k in range(4)]
        where = where[:2] if o in ('TEX', 'LOD') else where[:2] + where[3:] if o == 'TXL' else where
        read = self.mk('texq', o, args[2], handle, *where)
        self.assign(target, lambda c: self.held(self.mk('comp', read, PARTS[c]), sat))

    def held(self, n, sat):
        return self.mk('sat', n) if sat else n

    def instruction(self, o, mods, a, line):
        mk, sat, ty = self.mk, 'SAT' in mods, 'F' if kind(mods) == 'F' else 'I'
        zero = None if 'CC' not in mods else mk('f', 0.0) if ty == 'F' else mk('i', 0)
        if o == 'LDC' and 'U64' in mods:                    # a picture's handle
            self.registers[a[0].split('.')[0], 'x'] = mk('handle', int(MEMORY.match(a[1]).group(2)) // 8)
            return
        if o == 'LDC':
            return self.load(a[0], a[1])
        if o in ('TEX', 'TXP', 'TXL', 'LOD'):
            return self.picture(o, a[0], a[1:], sat)
        args = [Operand(x) for x in a[1:]]

        def s(k, c, t=ty):
            return self.source(args[k], c, t)

        def put(value, sat=sat):
            self.assign(a[0], lambda c: self.held(value(c), sat), zero)
        pre = '' if ty == 'F' else 'i'
        if o == 'MOV':
            x = args[0]
            base = self.code.alias.get(x.base, x.base)
            if ty == 'F' and not (x.neg or x.abs or sat or x.const is not None or INPUT.match(base)):
                put(lambda c: self.register(base, x.order[c]))      # only bits are moved: their kind stays
            else:
                put(lambda c: s(0, c), sat and ty == 'F')
        elif o in ('ADD', 'MUL', 'MIN', 'MAX', 'DIV'):
            put(lambda c: mk(pre + o.lower(), s(0, c), s(1, c)))
        elif o == 'MAD':
            put(lambda c: mk(pre + 'add', mk(pre + 'mul', s(0, c), s(1, c)), s(2, c)))
        elif o in ('DP2', 'DP3', 'DP4'):
            n = int(o[2])
            e = mk('dot%d' % n, *([s(0, j) for j in range(n)] + [s(1, j) for j in range(n)]))
            put(lambda c: e)
        elif o in ('SLT', 'SGE', 'SGT', 'SLE', 'SEQ'):
            put(lambda c: mk('b2i' if pre else 'b2f', mk(o[1:].lower(), s(0, c), s(1, c))), False)
        elif o in ('FLR', 'CEIL'):
            put(lambda c: mk({'FLR': 'floor', 'CEIL': 'ceil'}[o], s(0, c, 'F')))
        elif o in ('TRUNC', 'I2F'):
            put(lambda c: mk('toint', s(0, c, 'F')) if o == 'TRUNC' else mk('tofloat', s(0, c, 'I')), False)
        elif o in ('RCP', 'RSQ', 'SIN', 'POW'):
            e = mk(o.lower(), *[s(k, 0, 'F') for k in range(len(args))])
            put(lambda c: e)
        else:
            raise ValueError('An effect program with an instruction this reader does not know: ' + line)
