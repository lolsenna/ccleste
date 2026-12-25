#!/usr/bin/env python3
"""Render rooms of a tilemap.h to a PNG.  usage: render_map.py tilemap.h out.png [room ...] [--zoom N]
Rooms are level numbers 0-31 (x + 8*y). With no rooms, the whole map is drawn."""
import re, sys
from PIL import Image, ImageDraw

ENT_SPRITE = {8: 1, 9: 23, 10: 64, 11: 18, 12: 22, 13: 26, 14: 28, 15: 8, 16: 20, 17: 11, 18: 12, 19: 86, 20: 96, 21: 118}  # entity -> sprite
ZIP = 22

def load(path):
    body = re.search(r"tilemap_data\s*\[[^\]]*\]\s*=\s*\{(.*?)\};", open(path).read(), re.S).group(1)
    return [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", body)]

def render(cells, rooms, zoom=3, atlas="data/gfx.bmp"):
    gfx = Image.open(atlas).convert("RGBA")
    px = gfx.load()
    for y in range(gfx.height):
        for x in range(gfx.width):
            if px[x, y][:3] == (0, 0, 0): px[x, y] = (0, 0, 0, 0)
    def tile(a, b):
        return gfx.crop((a*8, b*8, a*8+8, b*8+8))
    sheet = Image.new("RGB", (len(rooms)*128, 128), (0, 0, 0))
    for n, r in enumerate(rooms):
        rx, ry = r % 8, r // 8
        room = Image.new("RGBA", (128, 128), (29, 43, 83, 255))
        passes = [(1, lambda e, l: l == 1), (2, lambda e, l: l == 2 and e != ZIP)]
        for _, want in passes:
            for ty in range(16):
                for tx in range(16):
                    c = cells[(ry*16+ty)*128 + rx*16+tx]
                    a, x, y, e, l = c >> 56 & 255, c >> 48 & 255, c >> 40 & 255, c >> 32 & 255, c >> 24 & 255
                    if want(e, l): room.alpha_composite(tile(x, y), (tx*8, ty*8))
        d = ImageDraw.Draw(room)
        for ty in range(16):
            for tx in range(16):
                c = cells[(ry*16+ty)*128 + rx*16+tx]
                x, y, e, l = c >> 48 & 255, c >> 40 & 255, c >> 32 & 255, c >> 24 & 255
                if e == ZIP:
                    room.alpha_composite(tile(x, y), (tx*8, ty*8))
                    ddx, ddy = (c >> 16 & 255), (c >> 8 & 255)
                    ddx -= 256 if ddx > 127 else 0; ddy -= 256 if ddy > 127 else 0
                    d.line([tx*8+4, ty*8+4, tx*8+4+ddx*8, ty*8+4+ddy*8], fill=(0, 228, 54))
                elif e in ENT_SPRITE:
                    s = ENT_SPRITE[e]
                    room.alpha_composite(tile(s % 16, s // 16), (tx*8, ty*8))
        sheet.paste(room.convert("RGB"), (n*128, 0))
    return sheet.resize((sheet.width*zoom, sheet.height*zoom), Image.NEAREST)

if __name__ == "__main__":
    args = sys.argv[1:]; zoom = 3
    if "--zoom" in args:
        i = args.index("--zoom"); zoom = int(args[i+1]); del args[i:i+2]
    cells = load(args[0]); rooms = [int(a) for a in args[2:]] or list(range(32))
    if len(rooms) > 4:
        per = 4; rows = []
        for i in range(0, len(rooms), per): rows.append(render(cells, rooms[i:i+per], zoom))
        out = Image.new("RGB", (rows[0].width, sum(r.height for r in rows)))
        y = 0
        for r in rows: out.paste(r, (0, y)); y += r.height
    else: out = render(cells, rooms, zoom)
    out.save(args[1])
