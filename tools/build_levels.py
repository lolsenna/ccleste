#!/usr/bin/env python3
"""Builds tilemap.h from the ASCII rooms in levels.py.

usage: build_levels.py [out.h]      (default: ../tilemap.h)

Each room is 16 lines of 16 characters. Legend:
  .  empty              #  solid snow rock        I  ice (solid and slippery)
  ^ v < >  spikes pointing up / down / left / right
  _  one way ledge (land on it from above, pass through from below)
  P  player start (the cell the player stands in)
  c  crumble block      F  fake wall (2x2, top left cell)     S  spring
  B  balloon (refills dash)   b  strawberry   w  winged strawberry
  k  key   C  chest (opens when you hold the key)   M  memorial   X  big chest (2 wide)
  (  moving platform going left     )  moving platform going right   f  summit flag
  A D E G H  zip mover blocks: all cells of one letter form a rectangle, and levels.py
       gives how far it travels, in tiles, for that letter.
Anything outside the room is treated as solid on the left, right and bottom, and open at the top.
"""
import random, re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from levels import ROOMS

W, H = 128, 64
(EMPTY, SOLID, ICE, ONE_WAY, SPIKE_UP, SPIKE_DOWN, SPIKE_LEFT, SPIKE_RIGHT, SPAWN, CRUMBLE, FAKE, SPRING,
 BALLOON, BERRY, FLY, KEY, CHEST, PLAT_L, PLAT_R, MESSAGE, BIG_CHEST, FLAG, ZIP) = range(23)
NONE, BACKGROUND, TERRAIN = 0, 1, 2

OBJ = {'P': (SPAWN, 1), 'c': (CRUMBLE, 23), 'F': (FAKE, 64), 'S': (SPRING, 18), 'B': (BALLOON, 22), 'b': (BERRY, 26),
       'w': (FLY, 28), 'k': (KEY, 8), 'C': (CHEST, 20), 'M': (MESSAGE, 86), 'X': (BIG_CHEST, 96), '(': (PLAT_L, 11),
       ')': (PLAT_R, 12), 'f': (FLAG, 118)}
SPIKES = {'^': (SPIKE_UP, 17), 'v': (SPIKE_DOWN, 27), '<': (SPIKE_LEFT, 59), '>': (SPIKE_RIGHT, 43)}

# (N, E, S, W) neighbours that are solid -> tile in the atlas, learned from the original map
SOLID_TILE = {(0,0,0,0): 32, (0,0,0,1): 54, (0,0,1,0): 39, (0,0,1,1): 35, (0,1,0,0): 52, (0,1,0,1): 53, (0,1,1,0): 33,
              (0,1,1,1): 34, (1,0,0,0): 55, (1,0,0,1): 51, (1,0,1,0): 48, (1,0,1,1): 38, (1,1,0,0): 49, (1,1,0,1): 50,
              (1,1,1,0): 36, (1,1,1,1): 37}
ICE_TILE = {(0,1,1,0): 66, (0,1,1,1): 67, (0,0,1,1): 69, (1,1,1,0): 82, (1,1,1,1): 83, (1,0,1,1): 85, (1,1,0,0): 98,
            (1,1,0,1): 99, (1,0,0,1): 101, (0,0,0,0): 83, (0,0,0,1): 67, (0,0,1,0): 82, (0,1,0,0): 66, (0,1,0,1): 67,
            (1,0,0,0): 82, (1,0,1,0): 82}
# background rock, most common tile per neighbour mask in the original
BG_TILE = {(0,0,0,0): 41, (0,0,0,1): 41, (0,0,1,0): 57, (0,0,1,1): 40, (0,1,0,0): 42, (0,1,0,1): 40, (0,1,1,0): 40,
           (0,1,1,1): 40, (1,0,0,0): 42, (1,0,0,1): 41, (1,0,1,0): 40, (1,0,1,1): 40, (1,1,0,0): 42, (1,1,0,1): 40,
           (1,1,1,0): 40, (1,1,1,1): 40}

def make(atlas, x, y, ent, layer, params=0):
    return atlas << 56 | x << 48 | y << 40 | ent << 32 | layer << 24 | (params & 0xFFFF) << 8

def pic(t):
    return t % 16, t // 16

def load_original():
    body = re.search(r"tilemap_data\s*\[[^\]]*\]\s*=\s*\{(.*?)\};", open(os.path.join(os.path.dirname(__file__), "original_tilemap.h")).read(), re.S).group(1)
    return [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", body)]

def build_room(idx, room, original, rng):
    rows = room["rows"]
    assert len(rows) == 16 and all(len(r) == 16 for r in rows), "room %d is not 16x16" % idx
    g = [list(r) for r in rows]
    def at(x, y):
        if x < 0 or x > 15 or y > 15: return '#'   # sides and bottom behave like walls
        if y < 0: return '.'
        return g[y][x]
    solid = lambda c: c in '#I' or c in 'ADEGH'
    cells = {}
    def nb(x, y, test):
        return tuple(1 if test(at(x+dx, y+dy)) else 0 for dx, dy in ((0,-1),(1,0),(0,1),(-1,0)))
    for y in range(16):
        for x in range(16):
            ch = g[y][x]
            if ch == '#':
                cells[x, y] = make(0, *pic(SOLID_TILE[nb(x, y, lambda c: c in '#I')]), SOLID, TERRAIN)
            elif ch == 'I':
                cells[x, y] = make(0, *pic(ICE_TILE[nb(x, y, lambda c: c in '#I')]), ICE, TERRAIN)
            elif ch in SPIKES:
                e, t = SPIKES[ch]; cells[x, y] = make(0, *pic(t), e, TERRAIN)
            elif ch == '_':
                t = 11 if at(x-1, y) != '_' else 12
                cells[x, y] = make(0, *pic(t), ONE_WAY, TERRAIN)
            elif ch == 'X' and os.environ.get('NO_CHEST'):
                pass                       # used to test that a room needs the second dash
            elif ch in OBJ:
                e, t = OBJ[ch]; cells[x, y] = make(0, *pic(t), e, NONE)
            elif ch in 'ADEGH':
                tl = at(x-1, y) != ch and at(x, y-1) != ch
                params = 0
                if tl:
                    dx, dy = room["zips"][ch]; params = (dx & 255) << 8 | (dy & 255)
                cells[x, y] = make(0, *pic(ICE_TILE[nb(x, y, lambda c, ch=ch: c == ch)]), ZIP, NONE, params)
    # rock background: the shapes of the original room, redrawn around the new terrain
    base = (idx % 8) * 16, (idx // 8) * 16
    def orig_bg(x, y):
        if not (0 <= x < 16 and 0 <= y < 16): return 1
        c = original[(base[1]+y)*W + base[0]+x]
        return 1 if (c >> 24 & 255) == BACKGROUND and (c >> 32 & 255) == EMPTY else 0
    bg = {(x, y) for y in range(16) for x in range(16) if orig_bg(x, y) and (x, y) not in cells and g[y][x] == '.'}
    for x, y in bg:
        m = tuple(1 if (x+dx, y+dy) in bg or not (0 <= x+dx < 16 and 0 <= y+dy < 16) else 0 for dx, dy in ((0,-1),(1,0),(0,1),(-1,0)))
        t = BG_TILE[m]
        if m == (1,1,1,1):
            t = rng.choice([40]*9 + [56, 16])
        cells[x, y] = make(0, *pic(t), EMPTY, BACKGROUND)
    # a little grass on top of the rock
    for y in range(1, 16):
        for x in range(16):
            if g[y][x] == '.' and g[y+1 if y < 15 else y][x] == '#' and y < 15 and (x, y) not in cells or \
               (g[y][x] == '.' and y < 15 and g[y+1][x] == '#' and cells.get((x, y), 0) >> 24 & 255 == BACKGROUND):
                r = rng.random()
                if r < 0.10: cells[x, y] = make(0, *pic(rng.choice([61, 63])), EMPTY, TERRAIN)
                elif r < 0.13: cells[x, y] = make(0, *pic(62), EMPTY, TERRAIN)
    return cells

def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "tilemap.h")
    original = load_original()
    grid = [0]*(W*H)
    rng = random.Random(7)
    for idx in range(32):
        bx, by = (idx % 8)*16, (idx // 8)*16
        if idx >= len(ROOMS):           # the summit and the title screen stay as they were
            for y in range(16):
                for x in range(16): grid[(by+y)*W + bx+x] = original[(by+y)*W + bx+x]
            continue
        for (x, y), c in build_room(idx, ROOMS[idx], original, rng).items():
            grid[(by+y)*W + bx+x] = c
    with open(out, "w") as f:
        f.write("/* 128x64 cells, row by row. See tile.h for the format.\n * Generated by tools/build_levels.py from tools/levels.py: edit those, or this file with tools/map_editor.html. */\n"
                "#define TILEMAP_W 128\n#define TILEMAP_H 64\n\nstatic const uint64_t tilemap_data[TILEMAP_W * TILEMAP_H] = {\n")
        for y in range(H):
            f.write("\t/* row %d */\n" % y)
            for x in range(0, W, 8):
                f.write("\t" + " ".join("0x%016XULL," % v for v in grid[y*W+x:y*W+x+8]) + "\n")
        f.write("};\n")
    print("wrote", out)

if __name__ == "__main__":
    main()
