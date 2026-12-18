AC SHADOWS SIT MOD - MENU EDITION  (Assassin's Creed Shadows, PC)
=================================================================
Naoe kneels, prays or sits during normal play; the world keeps running.
Poses are picked from a small on-screen menu.

CONTROLS (controller)
  L1/LB + Y          open the pose menu (also while she is already down)
  D-pad up / down    move the highlight
  A                  select        B   close the menu
  left stick, or A/B/X/Y   stand back up
  Menu: Kneel, Pray, Sit cross-legged, Sit cross-legged 2
Keyboard: F6 opens the menu, arrows + Enter, F7 = close / stand.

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
  - Built for ONE game build: ACShadows.exe of 443,606,360 bytes
    (sha256 starts af7d1702aee6348e). Other versions will most likely
    crash. Check your exe before installing.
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

Source is in src/ (C; zig cc -target x86_64-windows-gnu -shared -O2,
sitcore also needs -lgdi32 -luser32).
