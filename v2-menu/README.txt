AC SHADOWS SIT MOD - MENU EDITION  (Assassin's Creed Shadows, PC)
=================================================================
Naoe kneels, sits, prays, lies down or strikes a pose during normal
play; the world keeps running. Poses are picked from a scrolling
on-screen menu (36 entries).

CONTROLS (controller)
  L1/LB + Y          open the pose menu (also while she is already down)
  D-pad up / down    move the highlight; hold to keep scrolling; wraps
  A                  select        B   close the menu
  left stick, or A/B/X/Y   stand back up
Keyboard: F6 opens the menu, arrows + Enter, F7 = close / stand.
The menu shows 8 rows at a time. A small arrow at the top or bottom
means there is more that way; the counter top right shows where you are.
A greyed entry marked "not here" is a pose the game has not loaded in
the place you are standing - try it somewhere else.

POSES
  Kneeling   Kneel / Kneel, head bowed / Meditate / Pray, kneeling /
             Kneel upright / Kneel, hand on ground / Warm hands /
             Deep bow on the ground
  Sitting    Sit cross-legged (2) / hands on knees / head in hand /
             relaxed / leaning back / knee up / reclined / to the side
  Low        Crouch on one knee / Squat / Crouch low / Lie on back
  Standing   Pray, standing / Hands together / Bow deeply / Head bowed /
             Hands on hips / Arms crossed / Hand sign / Stand 3 /
             Stand 4 / Hands behind back / Stand relaxed /
             Fighting stance 1-4

MOVING INTO A POSE
  Kneel, Kneel head bowed, Meditate and Pray kneeling are entered with a
  real kneel-down animation and left with a get-up animation (when the
  game has those two clips loaded; otherwise she snaps, as before).
  Every other pose, and changing from one pose to another while she is
  down, is still an instant change.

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
    switches itself off (the game runs normally, the menu just does
    not open). Made and tested on the ACShadows.exe of 443,606,360
    bytes; other versions are untested.
  - Use it standing still, out of combat.
  - The game only keeps nearby animations in memory, so which poses are
    available changes from place to place. The list was checked at the
    hideout; elsewhere more entries may be greyed out.
  - Many poses are idle animations borrowed from townspeople and boat
    passengers: she breathes, looks around or gestures a little. They
    are not frozen stills. A few sit slightly into or above the ground
    on slopes.
  - The kneel-down clip is a boat passenger's: she takes a step before
    kneeling, and there is a small jump when it hands over to the pose.
  - The game may still crash some time after standing up. A fix is in,
    but it is not confirmed. sitmod.log in the game folder records it.
  - While she is down the game does not get your buttons or left stick
    (so the hidden real Naoe cannot roll away). Camera, Start and Back
    still work.

Source is in src/ (C; zig cc -target x86_64-windows-gnu -shared -O2,
sitcore also needs sigscan.h next to it and -lgdi32 -luser32). The pose list is one table near
the top of sitcore.c (POSE TABLE): name + animation id per line.
