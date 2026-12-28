#!/usr/bin/env python3
"""The five floors of Thrashold's keep, laid out as rooms and doors, checked, and written to floors.h.

Run: python3 -I games/thrashold/floors.py   (then make thrashold)

A floor is 32 x 20 cells. Its letters in floors.h:
  # wall   . open   + door   L locked door   S where the walker starts   E the lift
  h husk   H tempered husk   M mould   k key   f food   r box of rivets
  b bellman   c cinder   F the Founder, who carries the key of his floor (so that floor has no k)
Each floor is checked before it is written: every door stands in a wall between two open cells, the key can be
reached without passing the locked door, the lift only by passing it, and everything else can be reached.
"""
import os, sys
from collections import deque

W, H = 32, 20


def build(rooms, pillars, doors, locked, things):
    g = [['#'] * W for _ in range(H)]
    for x0, z0, x1, z1 in rooms:
        for z in range(z0, z1 + 1):
            for x in range(x0, x1 + 1):
                g[z][x] = '.'
    for x, z in pillars:
        g[z][x] = '#'
    for x, z in doors:
        g[z][x] = '+'
    for x, z in locked:
        g[z][x] = 'L'
    for ch, cells in things.items():
        for x, z in cells:
            assert g[z][x] == '.', (ch, x, z, g[z][x])
            g[z][x] = ch
    return [''.join(r) for r in g]


def check(name, g):
    def at(x, z):
        return g[z][x] if 0 <= x < W and 0 <= z < H else '#'
    for z in range(H):
        for x in range(W):
            c = at(x, z)
            if z in (0, H - 1) or x in (0, W - 1):
                assert c == '#', (name, 'edge', x, z)
            if c in '+L':
                ew = at(x - 1, z) == '#' and at(x + 1, z) == '#' and at(x, z - 1) != '#' and at(x, z + 1) != '#'
                ns = at(x, z - 1) == '#' and at(x, z + 1) == '#' and at(x - 1, z) != '#' and at(x + 1, z) != '#'
                assert ew or ns, (name, 'door not in a wall between two open cells', x, z)
    count = {ch: sum(r.count(ch) for r in g) for ch in 'SEkLhHMfrbcF'}
    assert count['S'] == 1 and count['E'] == 1 and count['k'] + count['F'] == 1 and count['L'] >= 1, (name, count)

    def reach(through_lock):
        sx, sz = next((x, z) for z in range(H) for x in range(W) if g[z][x] == 'S')
        seen = {(sx, sz)}
        q = deque([(sx, sz)])
        while q:
            x, z = q.popleft()
            for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (x + dx, z + dz)
                c = at(*n)
                if n in seen or c == '#' or (c == 'L' and not through_lock):
                    continue
                seen.add(n)
                q.append(n)
        return seen
    shut, opened = reach(False), reach(True)
    for z in range(H):
        for x in range(W):
            c = g[z][x]
            if c in 'kF':
                assert (x, z) in shut, (name, 'the key is behind the lock')
            if c == 'E':
                assert (x, z) not in shut and (x, z) in opened, (name, 'the lift must be behind the lock')
            if c != '#':
                assert (x, z) in opened, (name, 'cannot be reached', c, x, z)
            if c == 'M':        # a mould stands against a wall, so nothing can get behind it
                assert sum(at(x + dx, z + dz) == '#' for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1))) >= 1, (name, 'mould in the open', x, z)
    return count


FLOORS = []

# 1  The gate: the floor of the first build, unchanged.
FLOORS.append(('THE GATE', build(
    rooms=[(1, 1, 6, 5), (8, 1, 16, 6), (18, 1, 23, 7), (25, 1, 30, 3), (25, 5, 30, 9), (1, 7, 6, 11), (8, 8, 12, 12), (14, 9, 20, 13),
           (1, 13, 6, 18), (8, 14, 12, 18), (14, 15, 20, 18), (22, 11, 30, 18)],
    pillars=[(10, 2), (14, 2), (10, 5), (14, 5), (24, 13), (28, 16)],
    doors=[(7, 3), (3, 6), (17, 4), (10, 7), (24, 6), (7, 10), (13, 10), (3, 12), (7, 16), (13, 16), (10, 13), (17, 14), (21, 12), (27, 10), (21, 17)],
    locked=[(27, 4)],
    things={'S': [(3, 3)], 'E': [(28, 2)], 'k': [(2, 17)], 'M': [(30, 11)],
            'h': [(12, 3), (15, 4), (17, 11), (25, 14), (27, 13), (24, 16), (28, 7), (10, 16), (20, 5)],
            'f': [(10, 10), (29, 17)], 'r': [(22, 2), (19, 17), (2, 8)]})))

# 2  The long hall: one hall the length of the floor, rooms off both sides. Long shots.
FLOORS.append(('THE LONG HALL', build(
    rooms=[(1, 9, 30, 10), (1, 1, 6, 7), (8, 1, 14, 7), (16, 1, 22, 7), (24, 1, 30, 7), (1, 12, 6, 18), (8, 12, 14, 18), (16, 12, 22, 18), (24, 12, 30, 18)],
    pillars=[(11, 4), (19, 15), (27, 15)],
    doors=[(3, 8), (11, 8), (19, 8), (3, 11), (11, 11), (19, 11), (27, 11), (7, 4), (15, 15)],
    locked=[(27, 8)],
    things={'S': [(3, 15)], 'E': [(28, 2)], 'k': [(21, 2)], 'M': [(30, 18)],
            'h': [(12, 9), (22, 10), (4, 3), (10, 2), (13, 5), (11, 16), (17, 14), (21, 17), (18, 3), (20, 5), (26, 14)],
            'b': [(26, 9), (17, 6)],
            'f': [(2, 2), (17, 17), (29, 10)], 'r': [(13, 2), (9, 17), (25, 17)]})))

# 3  The court: a pillared court in the middle, halls on four sides, rooms in the corners. Two moulds.
FLOORS.append(('THE COURT', build(
    rooms=[(10, 6, 21, 13), (10, 1, 21, 4), (10, 15, 21, 18), (1, 6, 8, 13), (23, 6, 30, 13), (1, 1, 8, 4), (23, 1, 30, 4), (1, 15, 8, 18), (23, 15, 30, 18)],
    pillars=[(13, 8), (18, 8), (13, 11), (18, 11), (4, 9), (27, 10)],
    doors=[(15, 5), (16, 14), (9, 9), (22, 10), (9, 2), (4, 5), (5, 14), (9, 17), (22, 16), (27, 14)],
    locked=[(22, 3)],
    things={'S': [(3, 17)], 'E': [(28, 2)], 'k': [(2, 2)], 'M': [(30, 6), (10, 1)],
            'h': [(3, 10), (6, 7), (6, 3), (12, 7), (19, 12), (15, 10), (14, 17), (19, 16), (25, 8), (26, 16)],
            'H': [(16, 2), (28, 11), (20, 7)],
            'b': [(20, 9), (11, 8)], 'c': [(24, 17), (25, 18), (29, 15), (25, 2), (26, 3)],
            'f': [(7, 12), (20, 17), (11, 12)], 'r': [(2, 7), (12, 3), (29, 17), (24, 12)]})))

# 4  The cells: twenty small rooms, one way through them. Close work.
cols = [(1, 5), (7, 11), (13, 18), (20, 24), (26, 30)]
rows = [(1, 4), (6, 9), (11, 14), (16, 18)]
midx = [3, 9, 15, 22, 28]
midz = [2, 7, 12, 17]
wallx = [6, 12, 19, 25]
wallz = [5, 10, 15]
def across(c, r): return (wallx[c], midz[r])      # between room (c, r) and (c + 1, r)
def down(c, r): return (midx[c], wallz[r])        # between room (c, r) and (c, r + 1)
def mid(c, r, dx=0, dz=0): return (midx[c] + dx, midz[r] + dz)
FLOORS.append(('THE CELLS', build(
    rooms=[(cx0, rz0, cx1, rz1) for cx0, cx1 in cols for rz0, rz1 in rows],
    pillars=[],
    doors=[across(0, 3), across(1, 3), across(3, 3), across(0, 2), across(2, 2), across(3, 2), across(0, 1), across(1, 1), across(2, 1),
           across(0, 0), across(1, 0), across(2, 0),
           down(0, 2), down(2, 2), down(4, 2), down(1, 1), down(3, 1), down(4, 1), down(0, 0), down(2, 0)],
    locked=[across(3, 0)],
    things={'S': [mid(0, 3)], 'E': [mid(4, 0, 1, 0)], 'k': [mid(4, 3, 1, 0)], 'M': [(1, 1), (24, 18)],
            'h': [mid(1, 3), mid(2, 3, 1, 0), mid(2, 2), mid(3, 2, 0, 1), mid(4, 2), mid(0, 2), mid(1, 1), mid(2, 1, 1, 1), mid(1, 0)],
            'H': [mid(4, 3, -1, 0), mid(3, 1), mid(2, 0), mid(3, 0), mid(0, 1)],
            'c': [mid(1, 2, 1, 1), mid(1, 2, -1, 1), mid(3, 3, 1, 0), mid(3, 3, 1, 1), mid(2, 0, 1, 1), mid(2, 0, -1, 1)], 'b': [mid(4, 2, 1, -1), mid(1, 0, -1, -1)],
            'f': [mid(4, 1), mid(1, 2), mid(0, 0, 1, 1)], 'r': [mid(3, 3, -1, 0), mid(0, 1, -1, 1), mid(2, 1, -1, -1), mid(3, 0, 1, 1)]})))

# 5  The great hall: a hall of pillars with galleries and side rooms. Two moulds, the most of the dead, and the Founder with the key.
FLOORS.append(('THE GREAT HALL', build(
    rooms=[(8, 5, 23, 14), (8, 1, 23, 3), (8, 16, 23, 18), (1, 1, 6, 6), (1, 8, 6, 12), (1, 14, 6, 18), (25, 1, 30, 6), (25, 8, 30, 12), (25, 14, 30, 18)],
    pillars=[(11, 7), (14, 7), (17, 7), (20, 7), (11, 12), (14, 12), (17, 12), (20, 12)],
    doors=[(7, 10), (3, 7), (4, 13), (7, 2), (7, 17), (15, 4), (16, 15), (24, 10), (28, 13), (24, 17)],
    locked=[(27, 7)],
    things={'S': [(3, 10)], 'E': [(28, 2)], 'F': [(27, 16)], 'M': [(23, 5), (8, 14)],
            'h': [(12, 9), (16, 10), (21, 9), (10, 13), (4, 3), (3, 16), (12, 2), (20, 17), (27, 10)],
            'H': [(19, 6), (22, 12), (15, 13), (19, 2), (12, 17), (26, 9)],
            'b': [(16, 2), (15, 17)], 'c': [(13, 10), (18, 9), (4, 16), (5, 17)],
            'f': [(2, 2), (2, 17), (22, 2), (29, 11), (30, 15)], 'r': [(5, 5), (5, 15), (9, 2), (22, 17), (9, 6), (26, 12), (30, 18), (25, 14)]})))

out = ['// The five floors of the keep. Made by floors.py from rooms and doors, and checked there; do not edit by hand.',
       '#define NFLOOR %d' % len(FLOORS),
       'static const char *const FLOOR_NAME[NFLOOR] = { %s };' % ', '.join('"%s"' % n for n, _ in FLOORS),
       'static const char *const FLOOR[NFLOOR][%d] = {' % H]
for name, g in FLOORS:
    c = check(name, g)
    print('%-15s husks %2d tempered %2d bellmen %d cinders %d founder %d moulds %d food %d rivets %d' % (name, c['h'], c['H'], c['b'], c['c'], c['F'], c['M'], c['f'], c['r']))
    for r in g:
        print('   ' + r)
    out.append('    { ' + ', '.join('"%s"' % r for r in g) + ' },')
out.append('};')
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'floors.h'), 'w').write('\n'.join(out) + '\n')
