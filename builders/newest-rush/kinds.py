"""What kind of motion each move is made with, by the scripts of the games, and which moves are the rush in Legends: Z-A.

Scarlet's numbers: 1 a blow, 2 the second blow, 3 a shot, 4 a cry, 5 with the body, 6 the fist or claw, 7 the leg, 8 the tail,
9 the teeth, 10 a long shot. Sword's: 30 a blow, 31 a shot, 32 the body, 33 the fist or claw, 34 the leg, 35 the tail, 36 the teeth,
37 a horn or beak, 38 a ray, 39 the voice, 40 powder, 41 a ball, 42 a guard."""
import re

from scarlet import decode

MOVES = range(1, 930)
BODY = 5, 32                            # both games' numbers for a blow with the whole body
SCARLET = {30: 1, 31: 3, 32: 5, 33: 6, 34: 7, 35: 8, 36: 9, 37: 9, 38: 3, 39: 4, 40: 3, 41: 3, 42: 4}         # Sword's number in Scarlet's words
SWORD = {1: 30, 2: 30, 3: 31, 4: 39, 5: 32, 6: 33, 7: 34, 8: 35, 9: 36, 10: 38}
PARTS = range(32, 38)                   # (Sword names a part of the body)
# blows that neither game has any more, by what they are
GONE = {32: (66, 132, 175, 205, 301, 344, 428, 609), 33: (2, 3, 4, 146, 154, 265, 292, 302, 327, 358, 530),
        34: (24, 26, 27, 167, 707, 813), 35: (541,), 36: (128, 158), 37: (31, 41)}
GONE = {move: number for number, moves in GONE.items() for move in moves}
# Legends: Z-A numbers the motions of its battlers in another way
WAIT, SECOND, WITH_BODY, RUSH, JUMPS = 81, 38, 41, 46, (67, 68, 69)


def events(archive, path, command):
    """[(frame, is it a plain battle between two, arguments)] of a command to the user of a move; None without such a script"""
    data = archive.read(path)
    return data and [(e['start'], e['selected'], e['args']) for e in decode(0, path, data)['events']
                     if e['command'] == command and e['target'].startswith('ATK')]


def scarlet_number(archive, move):
    """the last motion of the move is the one that strikes; 0 if the script has none"""
    part = '_attack' if move == 905 else ''                             # (it charges in a script of its own first)
    found = events(archive, f'effect/battle_ew/ew{move:04d}/ew{move:04d}{part}.trtml', 'Title/Battle/AttackMotion') or ()
    found = [(frame, plain, args['MotionType']) for frame, plain, args in found if 'MotionType' in args]
    return max([(frame, number) for frame, plain, number in found if plain] or [(frame, number) for frame, _, number in found] or [(0, 0)])[1]


def sword_numbers(tracks):
    """{move: number} out of the table of the moves' tracks, for the moves that have Sword's script; here, too, the last one counts"""
    out, move = {}, None
    for line in tracks.split('};')[0].splitlines():
        head = re.match(r'\s*/\* (\d+) (.*?) \*/', line)
        if head:
            move = None if head[2].startswith(('Scarlet', 'first edition')) else int(head[1])
        cue = re.match(r'\s*\{\d+,\d+,23,0,(?:\d+,){6}\{(\d+)', line)   # (command 23: a motion of its own; 0: for the user)
        if cue and move:
            out[move] = int(cue[1])
    return out


def kinds(scarlet, tracks):
    """{move: (Scarlet's number, Sword's number)}; a part of the body that one of them names counts more than the other's plain blow"""
    out, sword = {}, sword_numbers(tracks)
    for move in MOVES:
        ours, theirs = scarlet_number(scarlet, move), sword.get(move, 0)
        if not theirs and ours in (0, 1):
            theirs = GONE.get(move, 0)
        if ours in (0, 1, 3, 4) and theirs in PARTS:
            ours = SCARLET[theirs]
        out[move] = ours or SCARLET.get(theirs, 0), theirs or SWORD.get(ours, 0)
    return out


def rushes(za, kinds):
    """{move: 1 if every look rushes, 0 if only a look does whose blows with the body are the rush}"""
    out = {}
    for move, kind in kinds.items():
        found = events(za, f'ik_effect/data/battle/ew{move // 100:02d}/ew{move:04d}/ew{move:04d}.trtml', 'Title/Character/PlayVirtualAnimation')
        number = next((args.get('VirtualAnimationID') for _, _, args in sorted(found or (), key=lambda e: e[0]) if args.get('VirtualAnimationID') != WAIT), None)
        if number == RUSH or number == SECOND and kind == BODY:
            out[move] = 1
        elif number in (WITH_BODY, *JUMPS) or found is None and kind == BODY:
            out[move] = 0
    return out


def kind_rows(kinds):
    """a byte for each move from 0 on, 32 in a line"""
    last = max(move for move, kind in kinds.items() if any(kind))
    row = [0] + [(sword - 29 if sword else 0) << 4 | scarlet for scarlet, sword in (kinds[move] for move in range(1, last + 1))]
    return [''.join('0x%02x,' % byte for byte in row[at:at + 32]) for at in range(0, len(row), 32)]
