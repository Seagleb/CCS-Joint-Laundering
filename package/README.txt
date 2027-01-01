JOINT LAUNDERING @VERSION@
Co-op for Cash Cleaner Simulator: play together in one workshop.

A free fan-made mod for the Steam version on Windows. The makers of the
game have nothing to do with it. Made with game version 1.7.5.1419.


WHAT YOU NEED
- Every player needs their own copy of the game.
- Everybody needs the same game version. For all fixes, use the same mod.
  Give your friends this same zip file.


INSTALL
1. Close the game.
2. Extract the whole zip file into any folder.
3. Start Install.bat. It finds the game and copies the mod there.
   If Windows warns about the file: "More info", then "Run anyway".
4. Start the game through Steam as always.
   The main menu and the pause menu now have a CO-OP button.

By hand: copy everything inside the folder "files" to
  Cash Cleaner Simulator\CashCleanerSimulator\Binaries\Win64

Updating from an older version: the same three steps. Nothing has to be
removed first. 1.2.6 uses the same protocol as 1.2 through 1.2.5. Update
every PC for all the fixes below. Players on 1.0 or 1.1 cannot join.

To remove the mod, start Uninstall.bat.


PLAY TOGETHER
The host is the player whose workshop everybody works in.
1. Load your save, or start a new game.
2. Open the pause menu, choose CO-OP, then START HOSTING.
3. Click INVITE next to a friend's name.

The friend accepts in the Steam chat ("Play game"). Or: open CO-OP in the
main menu. Friends who are hosting are listed there.

Without Steam (same home network, or a VPN):
- The host switches on "Joining by IP address" before START HOSTING. The
  panel then shows the address. The optional password applies to direct
  connections. Steam friends can join without it.
- The others type that address into CO-OP in the main menu.
- The mod uses TCP port 27488. Windows may ask the host to allow it.


HOW IT WORKS
- Up to 8 players.
- Money, quests, messages, orders, machines and the time of day are shared.
  Anybody can spend the money and finish a quest.
- You see the others as masked cleaners in a hoodie, each in their own
  colour, with the name above the head. They hold what they are really
  carrying, and you see them push carts.
- Hands and bags are your own. A guest starts with an empty bag.
- When somebody skips time in the armchair, time passes for everybody.
- Everybody can play in their own language.
- Only the host saves, with the game's normal saves and autosaves. What the
  guests carry is saved too, lying where they stand.
- The guests' own saves are never touched. In somebody else's game a guest
  earns no achievements.
- When a guest leaves, the things they carried stay in the workshop.
- When the host leaves, the session ends for everybody.
- The pause menu does not stop the game while others are playing.


NEW IN 1.2.6
- The safe-room cinematic now adds one shared set of items and shelves.
  Update every player before the scene. Existing duplicates stay in saves.
- Guests can see the cat when it arrives and when they rejoin. Check that
  the cat is enabled in your game settings.
- Loose bills now clear lingering wet effects when they are dry.


NEW IN 1.2.5
- Guests saw 30 seconds on the dryer even when it was set to 15 seconds.
  The time now matches the dial on both settings.
- Guests could see the balloon machine's lever move while the roof stayed
  shut on their screen. They now see the roof open too.


NEW IN 1.2.4
- A guest could lose bills when putting them on the UV table. The mod now
  sends both parts of the move together. It cannot restore lost cash.
- All five collection boards refresh when another player adds an item.
- The dryer shows finished stacks to guests and updates the dial for them.
- Labels now carry their attachment point. The mod also tries to restore
  labels missing from older saves. Only the user sees the placement guide.
- Other players see repairs to the storage switch, balloon machine and
  mortar, plus changes to the basketball score and vacuum cleaner display.
- While CO-OP is open, the list also checks for hosts when Steam leaves
  their game status blank. Only the joining player needs this change.


NEW IN 1.2.3
- The mod's log no longer contains IP addresses, Steam IDs and invitations.
  The Steam names of everybody who played are still in it.


NEW IN 1.2.2
- Fixed: a guest could not start or stop the music of the old boombox.
- Fixed: the CO-OP button lay over a corner of SETTINGS in the pause menu
  and touched PLAY in the main menu. It now has its own place on small,
  large and wide screens.
- Fixed: when two players pressed the same switch or boombox at almost the
  same moment, it could end up on for one and off for the other.
- Fixed: guests got no calls and messages when the host had been a guest
  before and had not restarted the game.
- Fixed: when a guest left and joined again without restarting the game,
  the others saw late what that guest combined in the hands.


NEW IN 1.2.1
- Fixed: when a guest put a money counter on a table, the table was pushed
  into the floor, and the counter jumped around while it was counting.
  Tables, racks, washers, counters and other heavy things now stand still
  for everybody.


NEW IN 1.2
- Fixed: cash that stayed floating in the air. Version 1.1 was meant to fix
  that, but it still happened when somebody took several things in both
  hands, when the box under something was taken away, and when a guest
  unfroze something with the freeze gun.
- What hangs in the air in your save falls down when you load it.


NEW IN 1.1
- What another player puts into a box, bag or crate shows at once. It no
  longer has to be closed and opened first.
- Guests see new calls, messages, chats, orders and product news.
- Guests see the progress bar of a quest at the top right.
- Things no longer stay outlined or glowing after somebody else took them.
- A guest's phone and clock no longer stand still in a new game.
- The conveyor shows a guest the same lights and plays the same buzzer as
  it does for the host.
- Whoever joins gets the workshop as it is at that moment, not as it was at
  the host's last save.
- The other players have a new look: a hoodie with the hood up, splashes of
  paint, spray cans and sneakers, with cloth that bends as they move.


KNOWN LIMITS
- This is an early version. Keep a copy of a save that matters to you:
  %LOCALAPPDATA%\CashCleanerSimulator\Saved\SaveGames
- It has been played by up to three players. More still need a real test.
- The endings of the story have not been tried in co-op.
- If two players choose different answers in the same chat at the same
  moment, the host's answer counts.
- To see the cat, enable it in your game settings. The cat follows the
  host's position updates, but its actions can differ between players.


IF SOMETHING GOES WRONG
- No CO-OP button: start Install.bat again. If an antivirus program removed
  dwmapi.dll or ccscoop.dll, allow the file there.
- "Different mod version" or "Different game version": bring both PCs to the
  same version.
- The game does not start any more after a game update: start Uninstall.bat
  and wait for a new version of the mod.
- A friend is hosting but is not in your list: give the list a few seconds.
  Check that the host appears online on Steam or ask for an invitation.
- Something looks different on two screens: the guest leaves and joins
  again. The host's world is the one that counts.
- A log of the mod is in the game's folder, in
  CashCleanerSimulator\Binaries\Win64\ue4ss\Mods\CashCleanerCoop\coop.log
  Copy it before you start the game again: every start begins a new one.
- Found a bug? Report it here and say what you were doing at that moment:
  https://github.com/Seagleb/CCS-Joint-Laundering/issues
  The logs of the host and the guest help a lot. They contain the Steam
  names of everybody who played, but since 1.2.3 no Steam IDs and no IP
  addresses. What is posted there is public.


The mod is loaded by UE4SS 4.0.0 (https://github.com/UE4SS-RE/RE-UE4SS),
which is included under the MIT License: files\ue4ss\LICENSE
