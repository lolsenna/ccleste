"""The rooms. See build_levels.py for the legend. Rooms 0-29 are the climb, room 30 (summit) and 31 (title) keep
the original screens. After the big chest in room 11 the player has two dashes, so later rooms assume that."""
ROOMS = []
def room(rows, zips=None, name=""):
    ROOMS.append(dict(rows=rows, zips=zips or {}, name=name))

# 0: ledges over spikes. one way ledges can be jumped up through
room([
 "................",
 "................",
 "................",
 "............b...",
 "..........__....",
 "................",
 "......__........",
 "................",
 "..__............",
 "................",
 "................",
 ".........._.....",
 "..P.....__....>.",
 "####^^^^^^^^####",
 "################",
 "################"], name="ledges")

# ---- helpers for the later rooms --------------------------------------------------------------------
class Canvas:
    def __init__(self): self.g = [['.']*16 for _ in range(16)]
    def rect(self, ch, x0, y0, x1, y1):
        for y in range(y0, y1+1):
            for x in range(x0, x1+1): self.g[y][x] = ch
        return self
    def put(self, ch, *a):
        cells = [tuple(a)] if len(a) == 2 and isinstance(a[0], int) else a   # put('P', x, y) or put('P', (x, y), ...)
        for x, y in cells: self.g[y][x] = ch
        return self
    def done(self, zips=None, name=""):
        room(["".join(r) for r in self.g], zips=zips, name=name)

def C(): return Canvas()


def tower(walls=True, floor=True):
    """floor, the player on the left and (optionally) spikes lining both walls, so you cannot climb them"""
    c = C()
    if floor: c.rect('#',0,14,15,15)
    c.put('P',1,13)
    if walls: c.rect('>',0,0,0,12).rect('<',15,0,15,12)
    return c

# ---- rooms 1-11: one dash. each hop is close to what a single dash can do (about five rows) ----------
c = tower(walls=False)    # 1: two rungs
c.rect('#',10,9,12,9).rect('v',10,6,12,6).rect('#',2,4,4,4).rect('v',2,5,4,5).rect('^',4,13,9,13)
c.done(name="two rungs")

c = tower(walls=False)    # 2: crumbling rungs
c.rect('c',10,9,11,9).rect('v',10,6,11,6).rect('c',3,4,4,4).rect('v',3,5,4,5).rect('^',3,13,12,13)
c.done(name="crumbling rungs")

c = tower(walls=False)    # 3: a spring gets you to the first rung
c.put('S',6,13).rect('#',3,8,6,8).rect('v',3,5,6,5).rect('#',11,3,13,3).rect('v',11,4,13,4).rect('^',2,13,4,13)
c.done(name="spring rung")

c = tower()               # 4: ice rungs between spiked walls
c.rect('I',8,9,12,9).rect('v',8,6,12,6).rect('I',3,4,7,4).rect('^',3,13,12,13)
c.done(name="ice rungs")

room(["......vvv...####","####........####","............####","............####","............####","............####","............####","............####","............####","............####","............####","............####","P.....AAA...####","#####.AAA...####","#####^^^^^^^####","################"], zips={'A': (0, -8)}, name="first zip")   # 5

c = tower()               # 6: balloons, spaced for one dash each
c.put('B',(10,10),(4,6),(10,2)).rect('v',3,4,5,4).rect('v',9,8,11,8).rect('^',2,13,13,13)
c.done(name="balloon chain")

c = C()                   # 7: shaft, the spikes switch sides
c.rect('#',0,0,5,15).rect('#',10,0,15,15).put('P',6,13)
for y in (11, 7, 3): c.put('<',9,y)
for y in (9, 5, 1): c.put('>',6,y)
c.rect('c',7,12,8,12)
c.done(name="shaft")

room(["................","................","................","..k.............","####............","................","............####","......v.........","......###.......","...C............","###.....^^......","................","......##........","P.....##....b...","####..##^^^^####","################"], name="key")   # 8

room(["................","................","......##........","......##........","......##......##","......##........","......##........","......##...___..","......##........","......##........","..........___...","......##........","......F.........","P...............","####^^##^^^^^^##","################"], name="fake wall")   # 9

c = C()                   # 10: slam. ride the zip across the pit, under the spikes, then climb
c.rect('#',0,14,4,15).rect('#',12,11,15,15).rect('^',5,15,11,15).rect('A',5,14,7,14).rect('v',5,12,9,12)
c.rect('_',9,8,11,8).rect('_',13,5,15,5).rect('_',9,3,11,3).put('P',1,13)
c.done(zips={'A': (4, 0)}, name="slam")

c = tower()               # 11: the old site. open the big chest: the ledge is a hop only two dashes can make
c.put('X',6,12).rect('^',2,13,4,13).rect('^',9,13,13,13).rect('#',9,5,11,5).rect('v',9,2,11,2)
c.done(name="old site")

# ---- rooms 12-29: two dashes. most are one hop of eight rows, which one dash cannot do ----------------
c = tower()               # 12
c.rect('#',8,6,10,6).rect('v',8,3,10,3).rect('^',2,13,13,13)
c.done(name="the hop")

c = tower()               # 13: ice
c.rect('I',0,14,15,15).rect('I',3,6,6,6).rect('v',3,3,6,3).rect('^',7,13,10,13)
c.done(name="slippery hop")

c = tower()               # 14: a zip lift, then the hop
c.rect('A',6,13,8,13).rect('v',5,6,9,6).rect('#',2,2,4,2).rect('v',2,3,4,3).rect('^',1,14,5,14).rect('^',9,14,14,14)
c.done(zips={'A': (0, -4)}, name="lift and leap")

c = tower()               # 15: crumble
c.rect('c',7,6,8,6).rect('v',6,3,9,3).rect('^',2,13,13,13)
c.done(name="crumbling hop")

c = tower()               # 16: spring
c.put('S',8,13).rect('#',3,5,5,5).rect('v',3,2,5,2).rect('^',4,13,6,13).rect('^',10,13,13,13)
c.done(name="spring hop")

c = tower()               # 17: a balloon high up for the final dash
c.rect('#',9,6,11,6).put('B',(5,3)).rect('v',7,3,12,3).rect('^',2,13,13,13)
c.done(name="top up")

c = tower()               # 18: the funnel
c.rect('#',6,6,9,6).rect('#',4,5,5,5).rect('#',10,5,11,5).rect('v',4,2,11,2).rect('^',2,13,13,13)
c.done(name="funnel")

room(["................","................","......##........","......##......##","......##........","......##........","......##........","......##...___..","......##........","......##........","..........___...","......##........","......F.........","P...............","####^^##^^^^^^##","################"], name="fake out")   # 19

c = tower()               # 20: diagonal zip
c.rect('A',3,13,5,13).rect('#',12,6,14,6).rect('v',12,3,14,3).rect('v',6,7,11,7).rect('^',2,14,12,14)
c.done(zips={'A': (3, -3)}, name="diagonal")

c = C()                   # 21: low corridor into a tall shaft
c.rect('#',0,0,11,9).rect('#',14,0,15,15).rect('#',0,14,15,15).rect('#',0,13,1,13).rect('#',5,13,6,13).rect('#',10,13,13,13)
c.rect('v',1,10,11,10).rect('^',2,13,4,13).rect('^',7,13,9,13).put('P',0,12)
c.rect('>',11,0,11,8).rect('<',14,0,14,8).put('#',12,4)
c.done(name="needle")

c = tower(walls=False)    # 22: crumbling chimney, the walls are spiked so you climb the middle
c.rect('#',0,0,4,15).rect('#',11,0,15,15).rect('>',5,0,5,12).rect('<',10,0,10,12).put('P',6,13)
c.rect('c',7,7,8,7).rect('^',6,14,9,14)
c.done(name="chimney")

c = C()                   # 23: moving platforms over the abyss
c.rect('#',0,13,1,15).rect('^',2,15,13,15).rect('#',14,6,15,15).put('P',0,12)
c.put('(',(8,10)).put(')',(4,7)).put('(',(10,4)).rect('v',2,1,12,1).rect('_',14,3,15,3)
c.done(name="cloud ferry")

c = tower()               # 24: the winged strawberry is the shortcut
c.rect('#',9,6,11,6).put('w',5,8).put('B',(4,3)).rect('v',8,3,12,3).rect('^',2,13,13,13)
c.done(name="wingman")

c = tower()               # 25: one way ledges
c.rect('_',3,6,6,6).rect('_',9,3,12,3).rect('v',2,4,13,4).rect('^',2,13,13,13)
c.done(name="one way")

c = tower()               # 26: a zip lift hands you to the hop
c.rect('A',5,13,7,13).rect('#',10,5,12,5).rect('v',9,2,13,2).rect('v',4,7,8,7).rect('^',2,14,4,14).rect('^',8,14,14,14)
c.done(zips={'A': (0, -3)}, name="stepping lift")

c = tower()               # 27: spring and ceiling
c.put('S',3,13).rect('#',8,4,11,4).rect('v',6,1,13,1).rect('^',2,13,13,13).rect('#',5,9,6,9).rect('v',5,10,6,10)
c.done(name="springboard")

c = tower()               # 28: balloon relay
c.put('B',(11,10),(5,6)).rect('#',2,3,5,3).rect('v',9,4,12,4).rect('^',2,13,13,13).rect('v',7,7,8,7)
c.done(name="relay")

c = tower()               # 29: the last climb
c.rect('A',4,13,6,13).rect('I',11,5,14,5).rect('v',10,2,15,2).rect('v',3,7,7,7).put('B',(8,6)).rect('^',2,14,3,14).rect('^',7,14,14,14)
c.done(zips={'A': (0, -3)}, name="last climb")
