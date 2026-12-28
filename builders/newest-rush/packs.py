"""A pack of models once more, with the rush in the looks that get it."""
from collections import deque
import hashlib

import fitting
import hits
from pack import Pack, Writer
from rows import PARTS
from tools.common import require

LARGEST = 4095 << 20                    # (the engine counts the bytes of a pack with 32 bits)
ROWS = 474                              # rows whose look gets the rush


def fitted(rows, pool, ahead):
    """rows in their order, with their pieces for the new pack. A few looks are worked on at once"""
    waiting = deque()

    def ready():
        head, pieces, models = waiting.popleft()
        return head, models.result() + pieces[2:] if models else pieces
    for head, pieces, job in rows:
        waiting.append((head, pieces, job and pool.submit(fitting.fit, pieces[:2], *job)))
        if len(waiting) > ahead:
            yield ready()
    while waiting:
        yield ready()


def write(old, path, jobs, pool, ahead):
    """jobs: {row: what fit() needs for its look}"""
    out = Writer(path, old.head, len(old.parts))
    for tag in old.parts:
        if tag in PARTS:
            with out.part(tag):
                rows = ((head, pieces, jobs.get((tag, number, form))) for number, form, head, pieces in old.models(tag))
                for head, pieces in fitted(rows, pool, ahead):
                    out.row(head, pieces)
        else:
            out.whole(tag, old.part(tag))
    out.close()


def check(old, path, jobs):
    """the new pack read back: everything as it was, but the models of the rows in jobs, and these have a second blow that is not
    their first -> the sums of these models"""
    name, new, sums = path.name, Pack(path), []
    require(path.stat().st_size <= LARGEST, f'{name} is too large')
    require(list(new.parts) == list(old.parts), f'{name} has other parts than before')
    for tag in new.parts:
        if tag not in PARTS:
            require(new.part(tag) == old.part(tag), f'{name}: the part {tag} has changed')
            continue
        require(new.count(tag) == old.count(tag), f'{name}: the part {tag} has another number of rows')
        for (number, form, head, pieces), before in zip(new.models(tag), old.models(tag)):
            row = f'{tag} {number}:{form}'
            rush = 2 if (tag, number, form) in jobs else 0                  # (the first two pieces of a row are its models)
            require((number, form, head, pieces[rush:]) == (*before[:3], before[3][rush:]), f'{name}: {row} has changed')
            for model in pieces[:rush]:
                first, second, third = (hits.motion_of(model, section) for section in (2, *fitting.RUSHES))
                require(model[:4] == model[0x40:0x44] and first != second == third, f'{name}: {row} has no rush')
            if rush:
                sums.append(row + ' ' + hashlib.sha256(pieces[0] + pieces[1]).hexdigest())
    return sums
