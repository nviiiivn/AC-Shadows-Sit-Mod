# AC Shadows Sit Mod (Assassin's Creed Shadows, PC)

Naoe can kneel, pray and sit cross-legged during normal play, with the world
still moving around her: wind, water, animals, people. It is not photo mode and
nothing is paused.

![Pose menu](images/02-pose-menu.png)

![Kneeling in the hideout at night](images/01-kneel-hideout-night.png)

## Pick one edition

All three do the same thing and use the same file names, so install only one.

| Edition | Folder | How you use it |
|---|---|---|
| Simple | `v1-simple/` | L1/LB + Y (triangle) kneels. One pose, one shortcut. |
| Menu | `v2-menu/` | L1/LB + Y opens a small on-screen menu; D-pad picks, A selects, B closes. |
| Hold L1 | `v3-hold-l1/` | Hold L1/LB, then Y or a D-pad direction for each pose. No menu. |

Stand up with the left stick or A/B/X/Y. Each folder has its own `README.txt`
with the full controls.

## Install

1. Copy `version.dll` and `sitcore.dll` from one edition's folder into the game
   folder, next to `ACShadows.exe`.
2. Windows: done.
3. Linux / Steam Deck (Proton): also add this to the game's launch options:

   ```
   WINEDLLOVERRIDES="version=n,b" %command%
   ```

Uninstall: delete `version.dll`, `sitcore.dll`, `sitmod.log` and any
`loaded-*-sitcore.dll` from the game folder.

## Read this before installing

- **Works with one game build only:** `ACShadows.exe` of exactly 443,606,360
  bytes. On any other version it will most likely crash.
- Use it standing still and out of combat.
- A pose only plays if the game has that animation loaded where you are. Pray
  and cross-legged fall back to a meditate pose when theirs is not loaded.
- The cross-legged sit is an idle animation (she looks around and gestures),
  not a still pose yet.
- The game can still crash some time after standing up. `sitmod.log` in the
  game folder records what happened.
- While she is down, your buttons and left stick do not reach the game
  (camera, Start and Back still work).
- Adds two files and changes no game files, so it should work next to mods that
  replace game data (.forge / .data). It cannot be used with another mod that
  installs its own `version.dll`.
- Only tested with Naoe. Not tested with Yasuke.
- Made and tested on a Steam Deck and on Linux with Proton. Not tested on
  Windows.

## How it works

`version.dll` is a small loader that passes every normal call through to the
real one. `sitcore.dll` runs inside the game's own update, starts the posable
copy of Naoe that photo mode uses, without the part of photo mode that pauses
the world, and plays one of the game's own animations on it. No game files are
changed.

## Build from source

Each edition has its source in `src/` (C). Built with [Zig](https://ziglang.org/)
as the C compiler:

```
zig cc -target x86_64-windows-gnu -shared -O2 -o version.dll sitmod.c sitmod.def
zig cc -target x86_64-windows-gnu -shared -O2 -o sitcore.dll sitcore.c -lgdi32 -luser32
```
