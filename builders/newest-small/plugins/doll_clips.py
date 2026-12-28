"""The motions of the Substitute doll. It has no attack, no battle wait and no roar, so its few clips are named here."""
import trinity

WAIT, HURT, DOWN = '20000_defaultwait01_loop', '20500_damage01', '20520_down01_start+20521_down01_loop'
CLIPS = {'idle': [WAIT], 'physical': [WAIT], 'special': [WAIT], 'damage': [HURT], 'faint': [DOWN], 'roar': [WAIT]}


def install():
    load = trinity.load_motions
    trinity.load_motions = lambda read, model_id, table: load(read, model_id, CLIPS)
