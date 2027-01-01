<p align="center">
  <a href="https://github.com/Seagleb/CCS-Joint-Laundering/releases/latest"><img src="pictures/banner.jpg" width="100%" alt="Joint Laundering, co-op mod for Cash Cleaner Simulator. Five masked cleaners in colourful hoodies stand in the workshop."></a>
</p>

<p align="center">
  <b>One workshop, all your friends.</b><br>
  Sort, wash, count and pack the cash together, over Steam or by IP address.
</p>

<p align="center">
  <a href="https://github.com/Seagleb/CCS-Joint-Laundering/releases/latest"><img src="pictures/download.png" width="400" alt="Download the latest version"></a>
</p>

<p align="center">
  Version 1.2.4 · made for game version 1.7.5.1419 on Steam · 18 MB
</p>

## Install

1. Close the game.
2. [Download](https://github.com/Seagleb/CCS-Joint-Laundering/releases/latest) the zip: `JointLaundering-1.2.4.zip` under **Assets**, not *Source code*.
3. Extract the whole zip into any folder.
4. Run `Install.bat`. It finds the game and copies the mod there. If Windows warns about the file, choose *More info*, then *Run anyway*.
5. Start the game through Steam as always. The main menu and the pause menu now have a **CO-OP** button.

Every player needs their own copy of the game. Install the same version of the mod on every PC for all fixes. To update, do the same again. To remove the mod, run `Uninstall.bat`.

<p align="center">
  <img src="pictures/main-menu.png" width="640" alt="The main menu of the game with the new button CO-OP next to PLAY">
</p>

## Play together

<table>
<tr><th width="50%">You host</th><th width="50%">You join</th></tr>
<tr><td valign="top">

1. Load your save or start a new game.
2. Open the pause menu, choose **CO-OP**, then **START HOSTING**.
3. Click **INVITE** next to a friend's name.

</td><td valign="top">

- Accept the invitation in the Steam chat with *Play game*,
- or open **CO-OP** in the main menu. Friends who are hosting are listed there.

</td></tr>
</table>

<details>
<summary>Without Steam, in the same home network or over a VPN</summary>

- The host switches on *Joining by IP address* before **START HOSTING**. The panel then shows the address. The optional password applies to direct connections. Steam friends can join without it.
- The others type that address into **CO-OP** in the main menu.
- The mod uses TCP port 27488. Windows may ask the host to allow it.

</details>

## What you share

- **The whole workshop.** Money, quests, messages, orders, machines and the time of day. Anybody can spend the money and finish a quest.
- **What everybody is doing.** The others are masked cleaners in hoodies, each in their own colour. You see what they carry and push.
- **Your own hands and bag.** A guest starts with an empty bag.
- **Your saves stay yours.** Only the host's game is saved. The guests' own saves are never touched.
- **Your own language.** Everybody can play in a different one.

## Good to know

- This is an early version. Keep a copy of any save that matters to you. The saves are in `%LOCALAPPDATA%\CashCleanerSimulator\Saved\SaveGames`.
- The mod takes up to 8 players, but so far it has been played by three at most.
- In somebody else's game a guest earns no achievements.
- The endings of the story have not been tried in co-op.

**New in 1.2.4** ? This update addresses disappearing bills on the UV table, empty collection boards, invisible stacks in the dryer, and label placement. The **CO-OP** panel also checks for hosts when Steam leaves a friend's game status blank. [Read the release notes](https://github.com/Seagleb/CCS-Joint-Laundering/releases/tag/v1.2.4).

<details>
<summary>If something goes wrong</summary>

- **No CO-OP button:** run `Install.bat` again. If an antivirus program removed `dwmapi.dll` or `ccscoop.dll`, allow the file there.
- **"Different mod version" or "Different game version":** bring both PCs to the same version.
- **The game does not start any more after a game update:** run `Uninstall.bat` and wait for a new version of the mod.
- **A friend is hosting but is not in your list:** Give the list a few seconds to refresh. Check that the host appears online on Steam, or ask them to click **INVITE**.
- **Something looks different on two screens:** the guest leaves and joins again. The host's world is the one that counts.

</details>

## Found a bug?

[Open an issue](https://github.com/Seagleb/CCS-Joint-Laundering/issues) and say what you were doing when it happened, whether you were the host or a guest, and which version of the mod you have.

The mod's log helps a lot. It is in the game's folder, in `CashCleanerSimulator\Binaries\Win64\ue4ss\Mods\CashCleanerCoop\coop.log`. Copy it before you start the game again, because every start begins a new one. An issue is public, and the log contains the Steam names of everybody who played. Logs of version 1.2.2 and older can also contain Steam IDs and IP addresses, so take those out before you attach one.

---

<p align="center">
  <sub>Joint Laundering is free and fan-made. The makers of <i>Cash Cleaner Simulator</i> have nothing to do with it.<br>
  The zip includes the mod loader <a href="https://github.com/UE4SS-RE/RE-UE4SS">UE4SS</a> 4.0.0 (MIT License). How the mod works: <a href="DEVELOPMENT.md">development notes</a>.</sub>
</p>
