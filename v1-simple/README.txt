AC SHADOWS SIT MOD - SIMPLE EDITION  (Assassin's Creed Shadows, PC)
===================================================================
Naoe kneels (sits on her feet) during normal play. The world keeps running
around her (wind, water, animals). No photo mode, no paused game.

CONTROLS (controller)
  L1/LB + Y (triangle)   kneel, sitting on her feet
  left stick, or A/B/X/Y stand back up
Keyboard: F6 = kneel, F7 = stand.

INSTALL
  1. Copy version.dll and sitcore.dll into the game folder,
     next to ACShadows.exe.
  2. Windows: that's all.
     Linux / Steam Deck (Proton): also add this to the game's launch
     options:   WINEDLLOVERRIDES="version=n,b" %command%
UNINSTALL: delete version.dll and sitcore.dll (and sitmod.log,
  loaded-*-sitcore.dll) from the game folder.

OTHER MODS / YASUKE
  - It adds two files and changes no game files, so it should sit fine
    next to mods that replace game data (.forge / .data, hair, outfits).
    It cannot be used together with another mod that also installs its
    own version.dll.
  - Only tested with Naoe. Not tested with Yasuke.

KNOWN ISSUES (v1)
  - Game versions: the mod finds what it needs inside the game by
    searching for it when the game starts, so it is not tied to one
    exact ACShadows.exe. If a game update changed those parts, the mod
    writes "THIS GAME VERSION IS NOT SUPPORTED" into sitmod.log and
    switches itself off (the game runs normally, the mod just does
    nothing). Made and tested on the ACShadows.exe of 443,606,360
    bytes; other versions are untested.
  - Your buttons still reach the game while she kneels (the real Naoe
    is only hidden), so stand up before doing anything else.
  - Use it when standing still and out of combat. Wait about 2 seconds
    between sitting and standing.
  - If nothing happens, sitmod.log in the game folder says why.
  - Want more poses? The Menu and Hold-L1 editions have them.

HOW IT WORKS
  version.dll is a small loader (passes every real version.dll call
  through). sitcore.dll runs inside the game's own update: it starts
  the posable copy of Naoe that photo mode uses, WITHOUT the photo-mode
  service that pauses the world, and plays one of the game's own
  animations on it (found by asset id). Source is in src/ (C, built
  with: zig cc -target x86_64-windows-gnu -shared -O2;
  sitcore.c needs sigscan.h next to it).
