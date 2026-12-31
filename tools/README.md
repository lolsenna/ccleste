# Map tools

| file | what it does |
|---|---|
| `levels.py` | the 30 climbing rooms as ASCII / small drawing calls. Edit this to change the levels |
| `build_levels.py` | turns `levels.py` into `../tilemap.h` (`python3 tools/build_levels.py`). The legend is at the top of the file |
| `render_map.py` | draws rooms to a PNG: `python3 tools/render_map.py tilemap.h out.png [rooms...] --zoom 3` (needs Pillow) |
| `solve.c` | a bot that searches each room with the real game code, to check a room can be finished |
| `map_editor.html` | open in a browser to edit `tilemap.h` by hand |
| `original_tilemap.h` | the original Celeste Classic map, in the new format (rooms 30 and 31 are copied from it) |
| `convert_tilemap.py` | converts the old byte per cell format to the new one |

## Checking rooms with the bot

```
gcc -O2 -I. -DTILEMAP_FILE='"tilemap.h"' tools/solve.c -o solve -lm
./solve -m 3 1 2 3            # rooms 1-3, with one dash, every input held for at least 3 frames
./solve -d2 -m 3 12 13        # with two dashes (after the big chest)
./solve -t -m 3 6             # slower, more thorough search
./solve -v 5                  # also print the winning inputs
```

`-m` is how many frames each input is held. At `-m 3` the bot cannot rely on frame perfect timing, which
is a rough stand in for a human. The bot only proves a room *can* be finished. "NO EXIT FOUND" does not
prove it can't, and nothing here measures how fun or fair a room is: play them.

## What was checked

All rooms were finished by the bot at 3 frames per input, with one dash for rooms 0 to 10 and two for
rooms 12 to 29. Room 6 needs the thorough search (`-t`).

* Rooms **12, 13, 15, 16, 17, 18, 19, 23, 24, 25 and 28** could not be finished with one dash, so they need the big chest.
* Rooms 14, 20, 21, 22, 26, 27 and 29 can also be finished with one dash.
* Room 11 (the big chest): the orb can be collected, two dashes clear the ledge, and one dash cannot. These
  were checked separately, because the bot cannot plan the long chest sequence by itself (use `-D` so the
  chest logic runs).

## Testing the two player game

| file | what it does |
|---|---|
| `cooptest.c` | tests of the two player core: rooms, joining, deaths, and that going back to an old state and playing it again gives the same result (`gcc -O1 -I. -DCELESTE_TEST_HOOKS -DTILEMAP_FILE='"tilemap.h"' tools/cooptest.c -o cooptest -lm`) |
| `nettest.sh`, `nettest.c` | two copies of the game play against each other over UDP on this machine, with lag, jitter and packet loss, and the state of every frame is compared: `tools/nettest.sh <GekkoNet source> <libGekkoNet.a> 900 10 80 40` (frames, loss %, latency ms, jitter ms). Build GekkoNet with `-DNO_ASIO_BUILD=ON` |

`-DCELESTE_TEST_HOOKS` adds a button (bit 6, the `T` key in the web build when `-DCELESTE_TEST_HOOKS=ON`) that sends
a player to the next room. It must not be in a release build.
