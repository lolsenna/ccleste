#!/usr/bin/env python3
"""Convert the old byte-per-cell tilemap.h to the uint64_t format in tile.h.

usage: convert_tilemap.py old_tilemap.h new_tilemap.h
"""
import re
import sys

# must match the enums in tile.h
(EMPTY, SOLID, ICE, ONE_WAY, SPIKE_UP, SPIKE_DOWN, SPIKE_LEFT, SPIKE_RIGHT,
 PLAYER_SPAWN, CRUMBLE, FAKE_WALL, SPRING, BALLOON, STRAWBERRY, FLY_STRAWBERRY,
 KEY, CHEST, PLATFORM_LEFT, PLATFORM_RIGHT, MESSAGE, BIG_CHEST, FLAG) = range(22)
NONE, BACKGROUND, TERRAIN = range(3)

# entities the old code inferred from the tile number
BY_ID = {
    1: PLAYER_SPAWN, 8: KEY, 11: PLATFORM_LEFT, 12: PLATFORM_RIGHT,
    17: SPIKE_UP, 27: SPIKE_DOWN, 43: SPIKE_RIGHT, 59: SPIKE_LEFT,
    18: SPRING, 20: CHEST, 22: BALLOON, 23: CRUMBLE, 26: STRAWBERRY,
    28: FLY_STRAWBERRY, 64: FAKE_WALL, 86: MESSAGE, 96: BIG_CHEST, 118: FLAG,
}


def array(source, name):
    body = re.search(name + r"\[[^\]]*\]\s*=\s*\{(.*?)\}", source, re.S).group(1)
    return [int(v, 16 if v.lower().startswith("0x") else 10)
            for v in re.findall(r"0[xX][0-9a-fA-F]+|\d+", body)]


def convert(tile, flags):
    f = flags[tile] if tile < len(flags) else 0
    entity = BY_ID.get(tile, EMPTY)
    if f & 1:
        assert entity == EMPTY, tile
        entity = ICE if f & 16 else SOLID
    layer = TERRAIN if f & 2 else BACKGROUND if f == 4 else NONE
    # atlas 0 is gfx.bmp, 16 tiles wide
    return (tile % 16) << 48 | (tile // 16) << 40 | entity << 32 | layer << 24


def main():
    source = open(sys.argv[1]).read()
    data = array(source, "tilemap_data")
    flags = array(source, "tile_flags")
    data += [0] * (128 * 64 - len(data))
    with open(sys.argv[2], "w") as out:
        out.write("/* 128x64 cells, row by row. See tile.h for the format. */\n"
                  "#define TILEMAP_W 128\n#define TILEMAP_H 64\n\n"
                  "static const uint64_t tilemap_data[TILEMAP_W * TILEMAP_H] = {\n")
        for y in range(64):
            out.write("\t/* row %d */\n" % y)
            for x in range(0, 128, 8):
                row = data[y * 128 + x:y * 128 + x + 8]
                out.write("\t" + " ".join("0x%016XULL," % convert(t, flags)
                                          for t in row) + "\n")
        out.write("};\n")


if __name__ == "__main__":
    main()
