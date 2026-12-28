"""Which of a script's conditional records play: one rule for everything made from the older moves' scripts.

c0 is the kind of battle, more than one can hold: 1 one target, 7 not a raid (both hold in a plain battle); 2 a double
battle's version, 4 several targets, 6 a raid.
side: 1 the user stands on the near side, 4 the target on the far side: both hold when the player's Pokemon attacks; 2 and 3
are the mirror image.
c5: 65 a plain target, 64 a target behind Max Guard. c6: 66 the field moves' view over the whole field, 67 the battle's own.
c8: 101 and 103 the user's and the target's version for ordinary bodies, 100 and 102 for big ones.
variant: 214 the Pokemon's own cry; 212 to 218 are the voices or poses of single species.
target_size (63 normal, 62 giant) is kept: the player of the effects decides it."""
from script import COND


class Rule:
    """allow: {number of a condition: its values that hold}; also: {script: more values that hold in it}"""
    def __init__(self, allow, also={}):
        self.allow, self.also = allow, also

    def holds(self, i, v, script):
        return v in self.allow.get(i, ()) or v in self.also.get(script, {}).get(i, ())

    def want(self, record, size=63, script=None):
        """does this record of script.load play?"""
        return all(not v or (i == 4 and v == size) or self.holds(i, v, script) for i, v in enumerate(record.opts))

    def ok(self, cond, script=None):
        """the same for a dictionary of conditions, whatever the target's size"""
        numbers = {COND.get(i, 'c%d' % i): i for i in self.allow}
        for k, v in cond.items():
            if not v or k == 'target_size':
                continue
            if k not in numbers:
                raise ValueError('a condition without a rule: %s=%s' % (k, v))
            if not self.holds(numbers[k], v, script):
                return False
        return True

    def rest(self, cond):
        """what is left of conditions that hold: the target's size"""
        return {k: v for k, v in cond.items() if k == 'target_size' and v}


ALLOW = {0: (1, 7), 1: (1, 4), 5: (65,), 6: (66,), 8: (101, 103), 12: (61,), 23: (173,), 27: (214,)}
ALSO = {'ew304': {0: (4,)}}    # Hyper Voice has its picture on the target only in the version for several targets
rule = Rule(ALLOW, ALSO)
want, ok, rest = rule.want, rule.ok, rule.rest
