# ccleste

![screenshot](https://raw.githubusercontent.com/lemon-sherbet/ccleste/master/screenshot.png)

This is a C source port of the [original celeste (Celeste classic)](https://www.lexaloffle.com/bbs/?tid=2145) for the PICO-8, designed to be portable. PC is the main supported platform, though other people are [maintaining ports to other platforms](https://github.com/lemon32767/ccleste/network/members).

Go to [the releases tab](https://github.com/lemon-sherbet/ccleste/releases) for the latest pre-built binaries.

An experimental web port is also available [here](https://lemon32767.github.io/ccleste.html).

celeste.c + celeste.h is where the game code is, translated from the pico 8 lua code by hand.
These files don't depend on anything other than the c standard library and don't perform any allocations (it uses its own internal global state).

main.c provides the "frontend", written in raylib (main.c and audio.c). Build it with CMake 3.16 or newer, which downloads and builds raylib:
```
cmake -S . -B build
cmake --build build --config Release
cd build && ./ccleste
```
Options: `-DCELESTE_FIXEDP=ON`, `-DHACKED_BALLOONS=ON`.

The map is in tilemap.h, one `uint64_t` per cell. tile.h documents the format; an entity field, not the tile picture, decides how a cell behaves.

On Debian/Ubuntu, install the system development headers first:
```
sudo apt install build-essential cmake libasound2-dev libpulse-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxext-dev libgl1-mesa-dev libudev-dev
```


# Controls

|PC                |3DS                |Action              |
|:----------------:|:-----------------:|-------------------:|
|LEFT              |LEFT               | Move left          |
|RIGHT             |RIGHT              | Move right         |
|DOWN              |DOWN               | Look down          |
|UP                |UP                 | Look up            |
|Z/C               |A                  | Jump               |
|X/V               |B/X                | Dash               |
|ESCAPE            |START              | Pause              |
|E                 |L+R                | Toggle screenshake |
|SHIFT+D           |Y+L                | Load state         |
|SHIFT+S           |Y+R                | Save state         |
|Hold F9           |Hold SELECT+START+Y| Reset              |
|F11               |SELECT             | Fullscreen         |

Controller input is also supported on PC (and the web version). The controller must be plugged in when opening the game.
The default mappings are: jump with A and dash with B (xbox360 controller layout), move with d-pad or the left stick, pause with start, save/load state with left/right shoulder, exit with guide (logo button).
You can change these mappings by modifying the `ccleste-input-cfg.txt` file that will be created when you first run the game.

You can make the game start up in fullscreen by setting the environment variable `CCLESTE_START_FULLSCREEN` to "1", or by creating the file `ccleste-start-fullscreen.txt` in the game directory (contents don't matter).

# TAS playback and the fixed point question

In order to playback a TAS, specify it as the first argument to the program when running it. On Windows you can drag the TAS file to the .exe to do this.
The format for the TAS should be a text file that looks like "0,0,3,5,1,34,0,", where each number is the input bitfield and each frame is ended by a comma.
The inputs in the TAS should start in the first loading frame of 100m (neglecting the title screen). When playing back a TAS the starting RNG seed will always be the same.

Most other Celeste Classic ports use floating point numbers, but PICO-8 actually uses 16.16 fixed point numbers.
For casual play and RTA speedrunning, the discrepancies are minor enough to be essentially negligible, however with TASing it might make a difference.
Defining the preprocessor macro `CELESTE_P8_FIXEDP` when compiling celeste.c will use a bunch of preprocessor hacks to replace the float type for all the
code of that file with a fixed point type that matches that of PICO-8. The use of this preprocessor macro requires compiling celeste.c with a C++ compiler, however (but not linking with the C++ standard library).

Using make you can compile this fixed point version with `make USE_FIXEDP=1`.

When playing back TASes made with other tools that work under the assumption of ideal RNG for balloons (since their hitbox depends on that), you can ensure that they do not desync by
defining the preprocessor macro `CELESTE_P8_HACKED_BALLOONS`, which will make balloons static and always expand their hitbox to their full range.

Using make you can turn on this feature with `make HACKED_BALLOONS=1`.

You can combine both of these with `make HACKED_BALLOONS=1 USE_FIXEDP=1`.

# credits

Sound wave files are taken from [https://github.com/JeffRuLz/Celeste-Classic-GBA/tree/master/maxmod_data](https://github.com/JeffRuLz/Celeste-Classic-GBA/tree/master/maxmod_data),
music ogg files were obtained by converting the .wav dumps from pico 8, which I did using audacity & ffmpeg.

All credit for the original game goes to the original developers (Maddy Thorson & Noel Berry).


## Maps

The map in `tilemap.h` is a new set of 30 rooms followed by the original summit and title screens. Rooms
after the big chest (room 11) are designed for two dashes. See `tools/README.md` for how to edit the rooms,
preview them and check them with the bot. The original map is kept in `tools/original_tilemap.h`.


## Two player co-op (web)

In the web build two people can play together. One creates a room and the other joins it with the room code
(`web/networking.js` does that with Firebase and WebRTC). As soon as both are connected the game restarts as a
two player game, and when one of them leaves it goes back to a single player game.

* The host is player 1 (red hair), the guest is player 2 (yellow hair). Both run the whole game and only send their
  buttons to each other. If the other player's buttons were not what had been guessed, the last few frames are played
  again (rollback, with [GekkoNet](https://github.com/HeatXD/GekkoNet)).
* **Everybody has their own room.** When a player gets to the top of the screen only they go to the next level.
  The other one stays where they are until they get there too. Players in the same level share it: they see each other,
  and strawberries, keys, balloons, springs, crumble blocks and zip movers are shared.
* If one of two players in the same room dies, only that player starts over. A player who is alone in a room starts
  over like in the original game.
* When the other player is somewhere else, their level is shown in the corner, for example `P2 300M`.
* Everybody picks up their own things: every player has their own dashes, key and double dash from the orb.
* No pause, save state or reset while playing online.

### Building the web version

You need [Emscripten](https://emscripten.org). Then:

```
emcmake cmake -S . -B build-web -DPLATFORM=Web
cmake --build build-web
```

This makes `build-web/ccleste.html` (from `web/shell.html`) next to `ccleste.js`, `ccleste.wasm`, `ccleste.data` and
the two networking scripts. They have to be served over http, for example with `python3 -m http.server`.

`network.cpp` calls the functions that `web/networking.js` and `web/networkingcom.js` put on `window`. A desktop build
has no networking (the functions in `network.cpp` do nothing there), so it is always a single player game.
