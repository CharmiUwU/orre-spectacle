"""Reads a finished pack of effects as the game does and follows every number that points somewhere."""
import collections
import struct

import dmpl
import dmxk
import emitter
import extra

KEPT = 0xA5                             # the byte of a record whose highest bit says that nothing is left out of it
MODEL = '@model'                        # stands for a set where an entry only places a model


def faults(f):
    """counts what is there and yields every fault"""
    count = collections.Counter(keys=len(f['keys']), pictures=len(f['pics']), cameras=len(f['cams']))

    def look():
        for k in f['keys']:
            b, name = k['blob'], k['name']
            h = dmxk.tables(b)
            meshes, at_meshes, size, flags, total = (struct.unpack_from('>I', b, o)[0] for o in (0x20, 0x24, 0x28, 0x2C, 0x30))
            if total != len(b) or size != emitter.SIZE:
                yield name, 'the size of its file or of its records'
            if h['ntex'] != len(k['tlist']) or any(t >= len(f['pics']) for t in k['tlist']):
                yield name, 'its pictures'
            if any(s[1] | (s[2] >> 2) << 8 >= len(f['cams']) for s in k['sched']):
                yield name, 'its cameras'
            for i in range(h['nsets']):
                first, n = struct.unpack_from('>2H', b, h['sets'] + 0x40 * i + 48)
                if first + n > h['nrec']:
                    yield name, 'the records of set %d' % i
            for i in range(meshes):
                corners, n, at, _, indices = struct.unpack_from('>5I', b, at_meshes + 0x20 * i)
                if at + 40 * corners > len(b) or indices + 2 * n > len(b) or n and max(struct.unpack_from('>%dH' % n, b, indices)) >= corners:
                    yield name, 'mesh %d' % i
            if not flags & 0x100 or not h['nrec']:
                continue
            for i, blocks in enumerate(extra.read(b) or [{}] * h['nrec']):
                at, n = blocks.get('EMIT', (0, 0))
                if n != 45 or not all(struct.unpack_from('>2I', b, at + 4 * 40)):
                    yield name, 'the block EMIT of record %d' % i
                if not b[h['rec'] + h['rsz'] * i + KEPT] & 0x80:
                    yield name, 'the mark of record %d' % i
                count['records'] += 1
        for name, k in dmpl.read(f['place']).items():
            have = set(dmxk.names(f['keys'][k['blob']]['blob']))
            for s in k['sets']:
                packs = dmxk.cstr(s['head'][:48])
                if packs == MODEL and s['head'][0x37] == 1:
                    count['places of models'] += 1
                    continue
                count['places'] += 1
                count['lists of turns'] += bool(s['list'])
                if packs not in have:
                    yield name, 'a place for %s, which it does not have' % packs
    return count, look()


def check(path):
    """counts what the pack holds; stops at the first fault"""
    count, found = faults(dmxk.load(path))
    for name, what in found:
        raise ValueError('The pack of effects is not sound: %s, %s' % (name, what))
    return dict(count)
