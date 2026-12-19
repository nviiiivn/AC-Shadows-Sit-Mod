AC SHADOWS SIT MOD - HOLD-L1 EDITION  (Assassin's Creed Shadows, PC)
====================================================================
Naoe kneels, prays or sits during normal play; the world keeps running.
No menu: hold L1 and press a button for each pose.

CONTROLS (controller) - hold L1/LB, then:
  Y or D-pad down    kneel, sitting on her feet
  D-pad up           pray, hands together
  D-pad left         sit cross-legged
  D-pad right        sit cross-legged, second version
  Works while she is already down, to switch pose.
  Let go of L1, then left stick or A/B/X/Y   stand back up
Keyboard: F6 = kneel, F7 = stand.

INSTALL
  1. Copy version.dll and sitcore.dll into the game folder,
     next to ACShadows.exe.
  2. Windows: that is all.
     Linux / Steam Deck (Proton): also add this to the launch options:
       WINEDLLOVERRIDES="version=n,b" %command%
UNINSTALL: delete version.dll, sitcore.dll, sitmod.log and
  loaded-*-sitcore.dll from the game folder.
Use only ONE edition at a time (they share the same file names).

OTHER MODS / YASUKE
  - It adds two files and changes no game files, so it should sit fine
    next to mods that replace game data (.forge / .data, hair, outfits).
    It cannot be used together with another mod that also installs its
    own version.dll.
  - Only tested with Naoe. Not tested with Yasuke.

KNOWN ISSUES
  - Game versions: the mod finds what it needs inside the game by
    searching for it when the game starts, so it is not tied to one
    exact ACShadows.exe. If a game update changed those parts, the mod
    writes "THIS GAME VERSION IS NOT SUPPORTED" into sitmod.log and
    switches itself off (the game runs normally, the mod just does
    nothing). Made and tested on the ACShadows.exe of 443,606,360
    bytes; other versions are untested.
  - Use it standing still, out of combat.
  - A pose only plays if the game has that animation loaded where you
    are. "Pray" and "cross-legged" fall back to the meditate pose when
    theirs is not loaded.
  - The cross-legged animation is an idle where she looks around and
    gestures; it is not a still pose yet.
  - The game may still crash some time after standing up. A fix is in,
    but it is not confirmed. sitmod.log in the game folder records it.
  - While she is down the game does not get your buttons or left stick
    (so the hidden real Naoe cannot roll away). Camera, Start and Back
    still work.

Source is in src/ (C; zig cc -target x86_64-windows-gnu -shared -O2;
  sitcore.c needs sigscan.h next to it).
