# Joint Laundering: development notes

State, 2026-12-31: version 1.2.1 (build 150436) is released. It keeps tables, counters and other heavy things still, see "Heavy things" below, and connects to 1.2, but not to 1.1. Game version 1.7.5.1419. What players read is [package/README.txt](package/README.txt). Until 2026-12-30 the mod was called Cash Cleaner Co-op; its folder in the game (`CashCleanerCoop`) and its DLL keep the old name, so that installing replaces an older copy.

## Folders
| Path | What |
|---|---|
| `native/src` | the mod itself, C++20, one DLL (`ccscoop.dll`), about 5,900 lines |
| `mod/CashCleanerCoop/Scripts/main.lua` | loads the DLL in UE4SS and calls it once per frame |
| `art` | the figure that shows the other players: [BRIEF.md](art/BRIEF.md) (what it has to be), `crew` (the model, its textures and the scripts that build it, with [LOG.md](art/crew/LOG.md)), [IN_GAME.md](art/IN_GAME.md) (looking at it in the game), `REVIEW_*.md` (what I found and gave back to the artist) |
| `pictures` | the mod in the game, without real names |
| `figure/pack.py` | turns `art/crew` into the files that the mod loads (`crew.bin`, eight coloured textures, two data maps) |
| `package` | installer, players' README, `build_release.py` (makes the zip) |
| `release` | the zip for players; not in Git, it is attached to the release on GitHub |
| `H:\CashCleanerCoopDev` | test copies of the game (`gameA` to `gameM`, `gameY`, `gameZ`), tools, tests, dumps of the game, backup of the owner's saves. [GUIDE.md](H:/CashCleanerCoopDev/GUIDE.md) explains the tools and what is known about the game (its section "Who owns what" is history) |

`H:\CashCleanerCoopDev\work\core` is the working copy of the source; `tools\work.py publish core` copies it here. Both are the same as of build 150436. It only deletes files in `native` and `mod`. `reinstall.sh` takes the newest build, so publish the source together with it.

## Rules
- Never develop against the owner's real game or saves. Test copies only, at most two at a time, and after a change only the smallest test for that change (the owner's wish, 2026-12-29).
- No game files in the package, nothing personal in it either. No changes to the game's copy protection.
- Test copies run under the owner's Steam account. `tools\nostats\nostats.dll` blocks achievements and statistics there, and the mod announces nothing to Steam while that DLL is loaded. Steam still counts playing time.
- Nothing with a picture while the owner plays anything. A copy that draws takes about 4 GB of video memory. On 2026-12-31 I had two of them open beside another game of the owner's, and the graphics driver was reset. `tools\guard.py check` before every start says whether something is being played; `guard.py watch <minutes>` beside a test stops all copies when a game is started. If something is being played and a test cannot wait: `run\gently.py` (below), which draws nothing, takes only idle time on five cores, and stops everything when Cash Cleaner itself is started.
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
    python -I $T/figure.py art/crew <folder> [names]   # the figure in the game (one copy, E); light@22 = at night. figure\mod.dll in the development folder is the build it uses
    python -I $T/tests/figure_live.py <dll> <folder> [walk run box pack packs squat jump turn truck cart chute BP_<class>]   # the figure of a real guest (E and F)
    python -I $T/tests/figure_cart.py <dll> <folder> [truck cart chute]                 # the figure behind each cart (E alone)
    python -I $T/tests/kick.py G H [guest host] [pile]  # a player walks into loose things (after pair.py up G H <dll>)
    python -I $T/tests/push.py G H [guest host] [class] # a pushed cart, both PCs on one clock
    python -I $T/tests/load.py G H [things=...] [floor=...]     # the same with things on it and in its way
    python -I $T/ccs.py eval G 'print(package.loadlib(CCSCOOP_DLL, "coop_selftest")("lag", 60, 20, 2))'     # imitate a slow connection: ms, jitter ms, % loss; once in each copy, before a test
    python -I H:/CashCleanerCoopDev/run/gently.py $T/tests/packaged.py Z Y     # any of these scripts beside another game: no picture, idle priority, five cores
    python -I $T/mdmp.py <UEMinidump.dmp>       # a crash report without a debugger: registers, and the functions on the stack
    H:/CashCleanerCoopDev/tools/venv/Scripts/python.exe -I H:/CashCleanerCoopDev/run/dis.py <address> [lines]  # what the game does there

Small tests for one thing each are in `H:\CashCleanerCoopDev\run` (`python -I run/<name>.py E F`, both copies in a session). Their first line says what they do. For loose cash: `floatsoak.py E F <secs> <lag ms> <seed>` (both players grab, drop, throw and kick at random, then nothing may hang in the air; the best one to begin with), `grabdrop.py E F guest|host 45 <lag> <rounds>` (both hands, put down the way the keys do it), `takeover.py` (one grabs what the other has just dropped), `under.py E F <secs>` (the box under something is taken away), `burst.py`, `pile.py E F 340`, `both.py`, `ghost.py`, `absorb.py`, `coinstack.py`; without a session, to see what the game itself does: `floatsolo.py E E <secs>`, `undersolo.py G <secs>`; for pinned things: `pins.py`, `mount2.py`; `nophys.py E F` lists what has no physics; for boxes: `box.py E F <class>`, `boxpos.py`, `dropin.py`, `wash.py`; for a new game (save slot 3 has to be empty): `story.py`, `elapsed.py`, `saved.py` (every value the game would save, on both PCs). For what the screen shows: `popups.py`, `popmore.py`, `phonehand.py`, `newpop.py E F <quests>` (new game; records every popup and call in each frame, `CUT` = taken away early). For joining: `latejoin.py E F <dll> [finish]`, `joinhands.py E F <dll>`, `solosave.py` (what the game itself makes of a save), `leavetest.py E F <dll> [rounds]` (the guest leaves and comes again, the figures with them). For heavy things: `tablesum.py G H guest|host [rounds]` (counter on the table, cash in, counting, in short numbers), `countrun.py` (it counts), `tabletrace.py` (every frame), `tableaway.py` (the table is taken from under the counter), `grabstill.py`, `truckload.py G H guest|host <class> [attach]`, `shove.py G H guest|host <class> [times]` (hand truck against something heavy); `bash run/fresh.sh <dll>` starts G and H with the owner's world of 2026-12-31. For quests: `hudbar.py E F 4` and `hudstory.py` (the display at the top right with its bars, money quests and quests of the story), `deliver.py E F [money] [burn]` (a whole order over the conveyor, a burned thing), `beltlights.py` (lights, buzzer and big screens), `moveguest.py` (the movement tutorial with the keys of the guest), `setup.py` (is every goal set up). For outlines: `glow.py` (what is outlined or glowing on each PC and who asked for it), `detach.py E F dryer`, `truckglow.py`, `inbox.py` (one player looks, the other takes things away), `glowbuy.py` (new goods), `outlinesoak.py E F <rounds> <seed>` (both do random things), `soakglow.py` (every kind of thing once). For the figure (one copy, E): `softall.py <dll> <folder> [names]` (plain shapes instead of the design, to see how cloth bends), `views.py <dll or -> <packed folder> <folder> [names]` (pictures of a model that is already packed), `figcost.py <dll> [packed folder]` (cost of eight figures: standing, running, out of sight), `clothspeed.py` (the calculation alone), `smear.py <folder>` (trails while running), `glovefit.py` (the shape of the game's glove).

For a new version: change `CCS_VERSION` in `native/src/session.h`. The numbers follow [SemVer](https://semver.org) (the owner's wish, 2026-12-31): a fix is a PATCH, something new a MINOR, and a version that cannot connect to the one before is a MAJOR. Raise `PROTO` there whenever a message or the order of a gate table changes; the next release is then a new MAJOR. It is 100 in version 1.0, 110 in 1.1 and 120 since 1.2; different numbers refuse to play together ("Different mod version"). Before a PATCH or MINOR release, let it play with the last released DLL, both ways: `python -I run/mixed.py <dll of the host> <dll of the guest>`. After a game update set `TESTED_BUILD` to the number in the first line of `coop.log`.

## How it works
- **Star.** The host (player 0) has the last word. Every PC runs the whole game from the host's save. On a guest everything automatic is switched off, so a local change always comes from that PC's player and is sent to the host.
- **Objects** (`objects.cpp`). Everything that lies around has an id that is the same on all PCs. Existence, movement, saved state and contents are compared and sent. A guest controls what it holds, has just thrown or walks into, and a cart it pushes together with everything that lies on it; the host has the rest and takes over as soon as a thing is slow, or after 4 s. A table of everything is compared every 20 s and repairs differences.
- **Floating cash.** The mod switches the physics of a thing off on every PC that does not move it itself. Three things kept it off, or asleep, for good, all in 1.1 and fixed in 1.2:
  1. *Grabbed with both hands.* The game pulls such things along by their physics and never switches them on itself (a single thing hangs on the hand instead, and gets its physics back when it is put down). What a guest's PC only held still (`parked`, more than a hundred bills after some minutes) or what somebody else was moving was put in front of the player once, stayed there, and told the host at the end that it had no physics. In the owner's save of the second session 110 of about 210 loose bills hung like that. Now `grabbed()` switches them on, and the host no longer believes a guest that something cannot fall (`body`, `hRest`).
  2. *What it lay on was taken away.* The rule that lets a trembling heap rest after 6 s took the first step of a fall for trembling, if the thing had lain there for more than 6 s, and put it to sleep in the air. Now a pause starts the 6 s again (`tShake`).
  3. *Unpinned by a guest.* The tag `Object.Property.Frozen` came with the state before the call of `SetFrozen`, which then did nothing. The tag now stays out of the state.
  - `watchBodies` is the net below: what lies still on the host for 2 s without physics, though it once had some and nothing holds it, gets them back, with a line in the log (`... had no physics and would have stayed in the air`). In all tests since the fix it had nothing to do. If it turns up in a log, there is a fourth cause.
  - After loading a save everything falls by itself; the save does not remember that something hung.
- **Heavy things** (`CF_Heavy`): what the game tags as `Object.Property.Heavy` or `Object.Property.Massive`, without carts and without what a player shoves along by walking. Tables, racks, washers, counters, sofas, pallets and the like. Up to 1.2 two things shook them, both only when a guest did something or on a guest's screen:
  1. *On a guest's PC* a table or counter at rest was a loose body between things that do not give way (what the host moves, what is held still). It sank by up to 0.8 cm, tilted, and while the counter was counting it hopped about, 63 cm of way in 9 s. Now a guest holds such a thing still (`parked`, set in `settle()`) exactly where the host has it, to 0.02 cm. Whoever picks it up gives it back to the game, as with everything that is parked.
  2. *On the host's PC* nothing can stop what a guest has just let go of, because the guest's PC moves it for a moment longer. It pressed the table 0.6 to 1.4 cm into the floor and the counter up to 3 cm down. Now the host holds a heavy thing still while something like that touches it, and the heavy thing that it stands on as well (`holdStill`), until 0.6 s later. Shelf units with drawers are left out: switching their physics on again is delicate (`noWeld`).
  - A cart that a guest pushes makes heavy things give way again 0.12 s before it arrives, also what lies in the cart, and what they push in turn (`giveWay`). Without that a washer, which nobody can pick up, stood like a wall for a guest.
- **Order in a frame**: first everything new, then its state and contents, then where it is and who has it. News about a thing that the other side does not know yet is lost.
- **What cash does by itself** (`r.owned` in `policy.h`): a pile takes in the bills around it and splits when it gets small, a coin stack falls apart when it tips over. The game does that in every frame. It runs only on the PC that moves the thing, and only with things the same PC moves. After every message in which a guest has put something into something, `noDoubles` makes sure that it is nowhere else as well.
- **Rules per machine** (`machines.cpp`, `policy*.cpp`): for a press, a sensor and a timer each: Host, Mirror (all PCs do it), Local or Off. In the table `~` is a space.
- **Progress** (`progress*.cpp`): money, quests, market, phone, story and time belong to the host. Functions that a guest may not run are blocked or become a request to the host ("gates"; their position in the table is their number on the wire).
- **Hooks** (`hooks.cpp`) replace `UFunction::Func`. Calls from Blueprint to Blueprint need `policy::hookDeep`. C++ calling C++ cannot be hooked. One hook per function.
- **The other players** (`avatar.cpp`, `figure.cpp`): an actor with up to 13 procedural meshes (no skeleton) from the folder `crew` of the installed mod, plus the gloves of the game's own first-person view, taken from the running game and not from a file (its sleeves are hidden when the model has long ones). All movement is computed, there are no animation files: steps from speed and distance, feet that stay where they stand, knees and elbows from where feet and hands have to be. Hands go to the sides of whatever the player really holds, a single small thing to the right hand. Whoever pushes a cart is shown behind its handle with both hands on it. One player costs about 0.1 ms per frame while standing, 0.8 ms while running in view and 0.2 ms while running outside the picture (`figcost.py`, in a test copy that runs in the background; the old stiff figure took 0.07 ms in all three cases). Half of it is the engine taking in the moved corners, so fewer corners in the bending pieces is what would help most.
- **Cloth of the figure** (`share`, `bend`, `nod` in `figure.cpp`, `limb` in `avatar.cpp`): torso, head, seat and shoes are stiff. Sleeves and trouser legs run round elbow and knee in a circle, and at shoulder, groin, neck and waist each corner turns by its own share, which the model brings along (second UV map `Follow`, in `crew.bin` as `follow`). Each limb is drawn as two halves with their own origins, so the engine knows how they move and leaves no trail behind them, and only what is near a joint has to be sent again (three sections: around the joint, the rest, the sewn top). The cloth is only sent again when it has turned by 0.15 to 8 degrees, the more the further away and the faster the figure is, and by 30 degrees when the figure is outside the picture (the engine's own `WasRecentlyRendered` is no help there: shadows count too). A model with short stiff sleeves, shins or without `Hood`, `Waist`, `Hips` still loads. `pack.py` says which parts bend and how many corners they have.
- **Quests** (`progress_quests.cpp`): the host sends a new quest as a tree of its parts, later only what has changed. A guest builds it with the game's own functions, so that displays and sounds react as usual. Counting, rewards and actions happen on the host only. When something a guest does fulfils a goal, the guest's game notices it and the mod tells the host.
- **Conveyor** (`Belt` in `machines.cpp`): guests show the lights of the host (green right, red wrong) and play the same buzzer.
- **Outlines** (`outline.cpp`): each PC draws its own, nothing is sent. Twice a second every thing is checked: if it has an outline although nobody asks for one, it is put out, with a line in the log (`put out the outline of ...`, at most 20 per world). When somebody else takes new goods, their glow ends here as well.
- **Phone** (`progress_phone.cpp`): the host's phone gets the notifications and calls, and tells the others. A guest's own ones are blocked. With every notification goes whether it has to wait on the host (a call, the banner of a finished quest); then it waits here too. What came while somebody was still loading is handed over when they are in (`T_Missed`, the last 20).
- **Joining** (`session.cpp`, `loadworld.cpp`): the host has the game collect its present world (`GetSaveStates` with `recollect`), writes slot 91, the guest loads it as slot 90, both files are deleted again. The players' own slots 1 to 3 are never used.
- **Transport** (`net.cpp`): Steam's `ISteamNetworkingSockets` (P2P) and plain TCP, port 27488.
- **Guests** cannot earn achievements or change Steam statistics in somebody else's game (`guest.cpp`).

## Traps
- For 0.35 s after a state from the host, changes on a guest count as after-effects and are not sent. A real action of the player has to call `objects::commit`.
- A money stack that nobody holds falls apart into bills in the next frame, also in single player.
- Nothing may be sent about a thing before its `M_Spawn` (`Obj::news`). A pile that a guest picks up in the very frame in which it was made was announced too early: the host did not know it, had it deleted, and kept a copy in mid-air that nobody could take.
- A thing must not go to sleep when it only runs out of news: it may be in the middle of the air. The host takes it back and lets it fall (`takeBack`).
- Heaps always settle a little differently on each PC. The table's tolerance may not be stricter than the one in `motion()`, and what a guest holds may only claim what it really touches. Otherwise heaps go to and fro between two PCs or get shaken every 20 s.
- `OverrideData` moves the lid of a box, but whether the contents are drawn is decided in the box's `SetClosed`. So the lid is moved through that first (`moveLid`), and contents that were washed are drawn again through `OnInnerStatesProcessed`.
- `PopulateSaveData` only hands out what was collected for the game's last own save. Up to build 160615 nothing collected the world before sending it, so a guest got an old world, and in a new game an empty map (458 bytes, `world is up: 28 objects` in the log). The comparison after joining repaired things, money and quests, but not what the mod does not compare, for example `StartGameTime`. Healthy lines in a guest's log: all stored items match, 0 to fetch.
- Without `StartGameTime` a guest's clock counts from the year 1, and as the game keeps the seconds in a float, `GetRealTimeElapsedSeconds` moves only once in four minutes. The phone, piles, workbench and vacuum cleaner wait for that clock. The host also sends it with `M_Time`.
- A popup that is on the screen when a call or the banner of a finished quest begins is taken away and never comes back (`FastForwardNotification`). On the host the call is there first; on a guest the popup came first and was gone after one frame. That is why a guest's popup waits together with the host's.
- When testing cash, wake everything up at the end and see whether something falls (`hanging` in `cash_air.py`). Equal positions on both PCs do not prove anything: it can hang in the air on both. And what has no physics cannot fall: up to 2026-12-31 the check left such things out, so the tests of 1.1 passed while cash hung in the air. A few bills that sink by 4 to 8 cm when a heap is woken up are normal, the game alone does the same (`floatsolo.py`).
- Only `AInteractiveObject.SetSimulatePhysics` switches physics in the game's scripts, and only for the dryer, the hand truck (both attach the thing as well), the vacuum cleaner and a pack that is cut. The 16 folding racks, the workbench, the mortar and a few more never have any.
- A guest that takes something again right after giving it back may get the host's old answer ("nobody has it") when it is in the hands already. Then it says once more that it has it; before, the thing fell out of the hands and hung with the host for 10 s.
- A washer's start time is a time of the host's clock. Anything a guest computes from it is wrong, so only the host washes what is inside.
- The parts `Consumable` and `StickerManager` are always sent; the game leaves out `StickerReceiver` when there are no stickers.
- Quests end natively as soon as their condition is met; on guests the conditions are taken away.
- `RegisterQuest` and `StartQuest` do not set a quest up; in the game `Quest.Initialize` does that before. Without it a goal does not know its fixed tags (`GameplayTagsHolder.injector` is empty): no progress bar at the top right and in the task app, optional and hidden goals are not known as such, and tutorial goals do not notice what the player does. Up to build 161759 that was so for every quest that came up while a guest was playing; those from the save were fine. The display decides about the bar once, when it is made.
- Goals that wait for their turn say "ongoing" again with every movement of the mouse, and some reach their end again in every frame. A guest may only pass on "reached", and each goal once in 2 s. Before that, two seconds of looking around were 256 messages.
- The conveyor judges a thing once, when it gets there, and remembers it. A guest that judges for itself does so before the thing is complete: red light on the right goods, and lights that stay when the goods are gone.
- The game outlines a thing together with everything that is fastened to it (the money in a dryer, the box on a hand truck). A fastened thing has nobody of its own who asked for the outline, and taking it off does not end it. Alone, that cannot happen, because whoever takes it off is the one who looks. With two players the thing stayed outlined on the PC of the one who was looking, host or guest, until that player looked at it again.
- The glow of new goods (30 s) ends early through `OnPickupStateChanged`, and that event only comes on the PC of the player who takes them. Setting the tag `Object.Status.PickedUp` does not fire it.
- The order of tags in a container is not the same on every PC (the game takes some away and adds them again), so they are compared as a set.
- What dries on its own is a little behind on a guest (sent every 2.5 s), and the comparison every 20 s fetches it again until it is dry. That is harmless.
- Loading pictures at run time: `ImportFileAsTexture2D` treats every picture as sRGB and makes no smaller versions of it. So `pack.py` stores data maps the other way round, and `figure.cpp` paints each picture once into a render target with mipmaps. It has to wait for the new size of the target (`ReadRenderTargetRawPixel`) and to paint with factor 2, otherwise the result is black or half as bright. Canvas drawing makes no mipmaps.
- What is painted into a render target is painted later, by the drawing thread. Nothing keeps the material alive until then, and the game's memory clean-up may take it away in between. Two test copies crashed in just that place (2026-12-29 22:11 and 2026-12-30 18:59, `FMaterialInstanceResource::GetFallback` under a canvas drawing), and the only such painting with a material of our own is `texture()` in `figure.cpp`. So 1.2 waits for the drawing thread after painting, and after a figure was taken away (`settled`). That is a precaution and not a proven cure: the crash could not be brought about on purpose with the old build either (`run\paintgc.py`: 25 rounds on the graphics card, 14 on the processor, with the drawing thread held back by up to 3 s).
- Movement of others is smoothed to the place where a thing has to be at the **end** of the frame (`motion()` in `objects.cpp`). With the time at its beginning, a PC at 30 frames per second got a new target in every frame and never moved the thing at all.
- A thing that comes back from the host is always a little late and solid. If it lies on a cart that a guest is pushing, it stands in the cart's way and the game takes the cart out of the player's hands. So the load stays the guest's as long as the cart rolls.
- While pushing, the game lets the player run up into the cart; nobody sees that in first person. Others are shown the figure behind the handle, not where the player really is.
- Before judging lag, look at the load of the PC. The test copies run at 30 frames and low priority, and Blender takes all cores.
- `r.Shadow…` saw-teeth where a shadow falls on the same piece come from the game's shadow maps, not from the model.
- UE4SS takes a folder called `dlls` in a mod for a C++ mod. Ours is called `native`.

## What was tested, and on which build
A build's name is the time it was made: 020632, 101401 and everything from 130556 to 203316 are from 2026-12-30; 014254 to 022344 (without 020632), 113642 to 122506, and in the rows about heavy things and 1.2.1 also 143308 to 150436 are from 2026-12-31; all others are from 2026-12-29. Every test with two copies on one PC, joined over TCP unless noted. There was no complete run on 1.0 or later, because the owner asked for small tests only.

| Part | Last tested |
|---|---|
| **First real session**, two Steam accounts on two PCs, about 20 minutes in a new game. Joining, voice of the phone, quests and shop worked. Found there: floating cash that could not be taken, boxes that looked empty for the others, the guest's phone standing still, popups missing for the guest, no progress bar on the guest's screen, things that stayed outlined for either player | 101401 (released as 1.0) |
| **Second real session** with 1.1, over Steam, 6.5 minutes in a new game. Found there: cash in the air again. Nothing else unusual in the host's log | 203316 (released as 1.1) |
| **Third real session** with 1.2, over Steam, 12 minutes in a new game. Nobody mentioned cash in the air any more, nothing unusual in the host's log. Found there: tables pushed into the floor, the money counter shaking | 122506 (released as 1.2) |
| Package 1.2.1: installed by its installer, starts by itself, button in the menu, host, join, both worlds equal. Without a picture | 150436 (released as 1.2.1) |
| Heavy things: the counter is put on the table, gets cash and counts, three rounds by the guest and two by the host: table and counter move by 0.00 cm on both PCs. A full stack of 100 counted: the same (143308). Without a picture, like all rows about heavy things | 144205 (145616 and 150436 differ only in the version number) |
| 1.2.1 and 1.2 in one session, both ways round: they connect, the worlds are equal, but the table and the counter still move by up to 4 cm | 145616 |
| The table is taken from under the counter by the guest and by the host: it falls on both PCs, nothing hangs | 143308 |
| The host takes the counter while it is being held still; the guest pushes a counter in the shopping cart, loads a counter and a table on the hand truck, shoves a washer and an armchair with it | 144205 |
| Shelf unit with drawers, carried and put down by both | 145616 |
| Package 1.2: installed by its installer, starts by itself, button in the menu, host, join, both worlds equal. Without a picture | 122506 (released as 1.2) |
| The guest leaves and comes again, twice: the figure goes away on the host's PC, the host plays on. Without a picture | 115149 (same source as 122506) |
| Floating cash: both players at random for 1.5 minutes with 40 ms delay each way: 0 things hang; the same with 1.1: 86 after the first half minute. Before that, on 020021, 3 minutes with 40 ms (0) and 1.5 with 90 ms (1 bill, 11 cm) | 021954 (same source as 022344; 1.2 differs from that only in the version number and in the two waits for the drawing thread) |
| Both hands put down 45 bills (guest without delay and with 40 ms, host), one grabs what the other drops, a single parked thing, a box taken away after 7 and 14 s | 014254 to 015126 |
| Pinned things: pinned, unpinned and taken by host and guest, thrown by the guest and pinned by the host in the air, a picture fixed on the wall | 021954, 022344 |
| Vacuum cleaner, dryer | 020021 |
| Package 1.1: installed by its installer, starts by itself, button in the menu, host, join, both worlds equal; the figure of the guest with the shopping cart and squatting, of the host with a box | 203316 (released as 1.1) |
| The figure in the hoodie, of a real guest: walking, running, squatting, carrying and dropping a box | 192426 |
| The same figure without a second player: every pose, looking up and down, by day, by night and in the dark, all eight colours, behind the shopping cart and the hand truck | 192426 to 193509 |
| Outlines: one player looks at a dryer or a hand truck while the other takes something out or off; the same with an open bag and box, which also get filled and closed. Host and guest both ways | 174759 (dryer 174018) |
| Outlines: both do random things, 25 rounds; nothing stays outlined | 174759 |
| New goods: the glow ends on both PCs when either player takes them | 174018 |
| The display at the top right: bar, optional and hidden goals, nine quests that came up while both were playing; the picture of a guest's screen | 163550 to 165327 |
| A whole order of $45,000 that the guest puts on the conveyor: bar, end of the quest and reward the same; a burned thing counts once | 165327 |
| Lights and buzzer of the conveyor, the big screens with the tracked quest, belt switched off and on by the guest | 170439 |
| The movement tutorial with the keys of the guest | 165327 |
| Joining: at the start of a new game, after three quests with news coming in and a quest ending meanwhile, on an advanced save while the host has things in the hands and put away. The guest's world is the host's from the first moment | 161341 to 161759 |
| Popups and calls on both screens: the first three quests of a new game | 163735 (nine quests: 155046) |
| Popups: messages, three at once, chats, calls, orders of both players, products that are available again, both looking at the phone | 140152 to 155046 |
| All values the game would save, host and guest: after a late join in a new game | 161759 |
| A coin stack that is thrown; packs whose box is taken away | 135703 |
| New game: the guest's clock, the phone (a second call rings once on both) | 135240 |
| Boxes, bags and crates opened, closed and filled by the other player; packs dropped into a box; washing seen by the guest | 131441 to 132612 |
| Loose cash: a pack of 100 cut open and thrown or dropped, a heap of 340 bills grabbed and dropped, piles that take in bills. By host and guest. The check was blind for things without physics, see above | 131441 |
| Both grab the same pile at the same moment; the same with 40 ms delay and 1 % loss | 130556 |
| A guest walks into loose things; pushes a loaded cart over things on the floor. Both with 60 to 80 ms delay each way and 2 % loss | 231617 (1.0 differs from it only in the figure) |
| The same without delay, a heap of packs, the movable slide with a bag on it | 231105 to 231436 |
| The old figure of a real guest: standing, walking, running, turning, jumping, squatting, with box, packs, tools and all three carts; the host's figure as the guest sees it; a cart pushed by a guest at 30 frames per second | 221122 to 225649 |
| The menus one by one | 205857 |
| Installer on fake game folders, start by an invitation (Steam's sockets over the same PC), guest in German | 211929 to 212148 |
| Combining, tape, knife, falling stacks, time skip by a guest | 205458 to 205702 |
| Stickers, pinning, money gun, vacuum cleaner | 204806 |
| Washers, traffic, pile of falling packs | 203939 |
| Quests, new game, falling safe, unlocking areas, story events, shop, phone, chats, achievements lock | 200124 to 202331 |
| Hands, bag, doors, leaving with things, workbench, machines at rest | 173601 |
| Conveyor, dryer, lids, lamps, switches, folding rack, furnace, mattress, piñata, speakers, balloon lever, counters, coin sorter, shelf, load of the hand truck, 100 ms delay with 5 % loss, three copies at once | older builds |

Since those older builds the message format changed (states, contents and objects now travel together in `M_Batch`), and movement packets got smaller.

**Never tested:** 1.2.1 over Steam between two PCs and with a picture, more than two players on this version (three on an older one), the endings of the story, long sessions. **Only read or seen, not tried:** outlines with the scanner and shelf drawers, pneumatic mail, money pig, mortar, lift, sticker remover and sticker gun by hand.

## Known and left as it is
- On a guest, light things that its own physics keep pushing away are held still (`parked`). They cannot be kicked or pushed with a cart there, only taken.
- A guest cannot move a heavy thing by throwing something at it; carts do move it.
- Two different answers in one chat in the same moment: the host's counts.
- A loose thing close to a cart's handle stops the player who pushes: that is the game's own physics, also in single player.
- The cat runs separately on every PC.
- A bag of the class `BP_Case` took nothing in when a test put cash into it; not looked into.
- On the owner's PC (RTX 3080 Ti, driver 621.14 of 2026-10-27) the graphics driver was reset three times while a test copy with a picture was loading a world: 2026-12-30 10:14, 2026-12-31 11:39 and 11:56 (`nvlddmkm` 153 in the system log). At 11:56 the copy had the card to itself and the mod was not loaded yet, so it is not the mod.
- Once the host's log said "could not create None" when the tanks fell; nothing was missing.

## Traffic (save slot 2: 490 objects, 21,500 stored things)
Idle 0.2 KB/s plus 25 KB every 20 s; washing 245 bills 1 to 9 KB/s; 55 falling packs 30 KB/s; joining about 1.6 MB. Late game (slot 1, 53,000 stored things) not measured.
