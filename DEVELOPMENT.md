# Joint Laundering: development notes

State: version 1.0, 2026-12-30, game version 1.7.5.1419. What players read is [package/README.txt](package/README.txt). Until 2026-12-30 the mod was called Cash Cleaner Co-op; its folder in the game (`CashCleanerCoop`) and its DLL keep the old name, so that installing replaces an older copy.

## Folders
| Path | What |
|---|---|
| `native/src` | the mod itself, C++20, one DLL (`ccscoop.dll`), about 5,400 lines |
| `mod/CashCleanerCoop/Scripts/main.lua` | loads the DLL in UE4SS and calls it once per frame |
| `art` | the figure that shows the other players: [BRIEF.md](art/BRIEF.md) (what it has to be), `crew` (the model, its textures and the scripts that build it, with [LOG.md](art/crew/LOG.md)), [IN_GAME.md](art/IN_GAME.md) (looking at it in the game), `REVIEW_*.md` (what I found and gave back to the artist) |
| `pictures` | the mod in the game, without real names |
| `figure/pack.py` | turns `art/crew` into the files that the mod loads (`crew.bin`, eight coloured textures, two data maps) |
| `package` | installer, players' README, `build_release.py` (makes the zip) |
| `release` | the zip for players; not in Git, it is attached to the release on GitHub |
| `H:\CashCleanerCoopDev` | test copies of the game (`gameA` to `gameM`, `gameY`, `gameZ`), tools, tests, dumps of the game, backup of the owner's saves. [GUIDE.md](H:/CashCleanerCoopDev/GUIDE.md) explains the tools and what is known about the game (its section "Who owns what" is history) |

`H:\CashCleanerCoopDev\work\core` is the working copy of the source; `tools\work.py publish core` copies it here. Both are the same as of build 101401. It only deletes files in `native` and `mod`. `reinstall.sh` takes the newest build, so publish the source together with it.

## Rules
- Never develop against the owner's real game or saves. Test copies only, at most two at a time, and after a change only the smallest test for that change (the owner's wish, 2026-12-29).
- No game files in the package, nothing personal in it either. No changes to the game's copy protection.
- Test copies run under the owner's Steam account. `tools\nostats\nostats.dll` blocks achievements and statistics there, and the mod announces nothing to Steam while that DLL is loaded. Steam still counts playing time.
- `LoopAsync` crashes UE4SS' Lua. Use `LoopInGameThreadAfterFrames`.

## Build, test, release
    T=H:/CashCleanerCoopDev/tools
    python -I $T/work.py build core            # compile the working copy, prints the DLL's path
    bash   $T/again.sh E F 2 [test.py args]    # newest build in two fresh copies (E hosts save slot 2, F joins), then one test from tools\tests
    python -I $T/work.py publish core          # into this folder
    python -I package/build_release.py [dll]   # release\JointLaundering-<version>.zip. CREW=<folder> takes the model from somewhere else, for example while the artist is working in art\crew
    bash   $T/tests/reinstall.sh Z Y           # the same, and installs the package into the clean copies Z and Y
    python -I $T/tests/packaged.py Z Y         # the installed package: starts by itself, host, join, compare
    python -I $T/tests/packaged_figure.py Z Y <folder>     # after it: what host and guest see of each other, and the guest squatting
    python -I $T/tests/invite.py Z Y [2]       # the logos at the start; a start by a Steam invitation
    python -I $T/tests/installer.py            # the installer on fake game folders
    python -I $T/tests/language.py Z Y de      # a guest in another language (after invite.py)
    python -I $T/figure.py art/crew <folder>   # the figure in the game, ten pictures (one copy, E). figure\mod.dll in the development folder is the build it uses
    python -I $T/tests/figure_live.py <dll> <folder> [walk run box pack packs squat jump turn truck cart chute BP_<class>]   # the figure of a real guest (E and F)
    python -I $T/tests/figure_cart.py <dll> <folder> [truck cart chute]                 # the figure behind each cart (E alone)
    python -I $T/tests/kick.py G H [guest host] [pile]  # a player walks into loose things (after pair.py up G H <dll>)
    python -I $T/tests/push.py G H [guest host] [class] # a pushed cart, both PCs on one clock
    python -I $T/tests/load.py G H [things=...] [floor=...]     # the same with things on it and in its way
    python -I $T/ccs.py eval G 'print(package.loadlib(CCSCOOP_DLL, "coop_selftest")("lag", 60, 20, 2))'     # imitate a slow connection: ms, jitter ms, % loss; once in each copy, before a test

For a new version: change `CCS_VERSION` in `native/src/session.h`. Raise `PROTO` there whenever a message or the order of a gate table changes. After a game update set `TESTED_BUILD` to the number in the first line of `coop.log`.

## How it works
- **Star.** The host (player 0) has the last word. Every PC runs the whole game from the host's save. On a guest everything automatic is switched off, so a local change always comes from that PC's player and is sent to the host.
- **Objects** (`objects.cpp`). Everything that lies around has an id that is the same on all PCs. Existence, movement, saved state and contents are compared and sent. A guest controls what it holds, has just thrown or walks into, and a cart it pushes together with everything that lies on it; the host has the rest and takes over as soon as a thing is slow, or after 4 s. A table of everything is compared every 20 s and repairs differences.
- **Rules per machine** (`machines.cpp`, `policy*.cpp`): for a press, a sensor and a timer each: Host, Mirror (all PCs do it), Local or Off. In the table `~` is a space.
- **Progress** (`progress*.cpp`): money, quests, market, phone, story and time belong to the host. Functions that a guest may not run are blocked or become a request to the host ("gates"; their position in the table is their number on the wire).
- **Hooks** (`hooks.cpp`) replace `UFunction::Func`. Calls from Blueprint to Blueprint need `policy::hookDeep`. C++ calling C++ cannot be hooked. One hook per function.
- **The other players** (`avatar.cpp`, `figure.cpp`): an actor with eleven rigid pieces (procedural meshes, no skeleton) from the folder `crew` of the installed mod, plus the gloved arms of the game's own first-person view, taken from the running game and not from a file. All movement is computed, there are no animation files: steps from speed and distance, feet that stay where they stand, knees and elbows from where feet and hands have to be. Hands go to the sides of whatever the player really holds, a single small thing to the right hand. Whoever pushes a cart is shown behind its handle with both hands on it. The back bends at the piece `Hips` (belt, shirt tail, seat); a model without that piece still loads and stays stiff there. Costs 0.1 to 0.2 ms per frame and player.
- **Joining** (`session.cpp`, `loadworld.cpp`): the host writes slot 91, the guest loads it as slot 90, both files are deleted again. The players' own slots 1 to 3 are never used.
- **Transport** (`net.cpp`): Steam's `ISteamNetworkingSockets` (P2P) and plain TCP, port 27488.
- **Guests** cannot earn achievements or change Steam statistics in somebody else's game (`guest.cpp`).

## Traps
- For 0.35 s after a state from the host, changes on a guest count as after-effects and are not sent. A real action of the player has to call `objects::commit`.
- A money stack that nobody holds falls apart into bills in the next frame, also in single player.
- A washer's start time is a time of the host's clock. Anything a guest computes from it is wrong, so only the host washes what is inside.
- The parts `Consumable` and `StickerManager` are always sent; the game leaves out `StickerReceiver` when there are no stickers.
- Quests end natively as soon as their condition is met; on guests the conditions are taken away.
- Loading pictures at run time: `ImportFileAsTexture2D` treats every picture as sRGB and makes no smaller versions of it. So `pack.py` stores data maps the other way round, and `figure.cpp` paints each picture once into a render target with mipmaps. It has to wait for the new size of the target (`ReadRenderTargetRawPixel`) and to paint with factor 2, otherwise the result is black or half as bright. Canvas drawing makes no mipmaps.
- Movement of others is smoothed to the place where a thing has to be at the **end** of the frame (`motion()` in `objects.cpp`). With the time at its beginning, a PC at 30 frames per second got a new target in every frame and never moved the thing at all.
- A thing that comes back from the host is always a little late and solid. If it lies on a cart that a guest is pushing, it stands in the cart's way and the game takes the cart out of the player's hands. So the load stays the guest's as long as the cart rolls.
- While pushing, the game lets the player run up into the cart; nobody sees that in first person. Others are shown the figure behind the handle, not where the player really is.
- Before judging lag, look at the load of the PC. The test copies run at 30 frames and low priority, and Blender takes all cores.
- `r.Shadow…` saw-teeth where a shadow falls on the same piece come from the game's shadow maps, not from the model.
- UE4SS takes a folder called `dlls` in a mod for a C++ mod. Ours is called `native`.

## What was tested, and on which build
A build's name is the time it was made: 020632 and 101401 are from 2026-12-30, all others are from 2026-12-29. Every test with two copies on one PC, joined over TCP unless noted. There was no complete run on the final build, because the owner asked for small tests only.

| Part | Last tested |
|---|---|
| Package: installed by its installer, starts by itself, button in the menu, host, join, both worlds equal | 101401 (final; differs from 020632 only in the name) |
| The installed package: the figure of a real guest with a cart and squatting, of the host with a box | 020632 |
| A guest walks into loose things; pushes a loaded cart over things on the floor. Both with 60 to 80 ms delay each way and 2 % loss | 231617 (the final build differs from it only in the figure) |
| The same without delay, a heap of packs, the movable slide with a bag on it | 231105 to 231436 |
| The figure of a real guest: standing, walking, running, turning, jumping, squatting, with box, packs, tools and all three carts; the host's figure as the guest sees it; a cart pushed by a guest at 30 frames per second | 221122 to 225649 |
| The menus one by one | 205857 |
| Installer on fake game folders, start by an invitation (Steam's sockets over the same PC), guest in German | 211929 to 212148 |
| Combining, tape, knife, falling stacks, time skip by a guest | 205458 to 205702 |
| Stickers, pinning, money gun, vacuum cleaner | 204806 |
| Washers, traffic, pile of falling packs | 203939 |
| Quests, new game, falling safe, unlocking areas, story events, shop, phone, chats, achievements lock | 200124 to 202331 |
| Hands, bag, doors, leaving with things, workbench, machines at rest | 173601 |
| Conveyor, dryer, lids, lamps, switches, folding rack, furnace, mattress, piñata, speakers, balloon lever, counters, coin sorter, shelf, load of the hand truck, 100 ms delay with 5 % loss, three copies at once | older builds |

Since those older builds the message format changed (states, contents and objects now travel together in `M_Batch`), and movement packets got smaller.

**Never tested:** Steam between two accounts, a real network, more than three players, the endings of the story, long sessions. **Only read or seen, not tried:** pneumatic mail, money pig, mortar, lift, sticker remover and sticker gun by hand.

## Known and left as it is
- The spotlight on delivered quest goods probably stays dark for guests.
- Two different answers in one chat in the same moment: the host's counts.
- A loose thing close to a cart's handle stops the player who pushes: that is the game's own physics, also in single player.
- The cat runs separately on every PC.
- After a big pile has fallen, about 50 things get tiny corrections of their position every 20 s.
- Once the host's log said "could not create None" when the tanks fell; nothing was missing.

## Traffic (save slot 2: 490 objects, 21,500 stored things)
Idle 0.2 KB/s plus 25 KB every 20 s; washing 245 bills 1 to 9 KB/s; 55 falling packs 30 KB/s; joining about 1.6 MB. Late game (slot 1, 53,000 stored things) not measured.
