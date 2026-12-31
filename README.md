# GTA 6 Split Screen

Play GTA VI with two players on one PC, on one screen. Player 1 on top, player 2 below: one plays Jason, the other Lucia.

![Split screen](images/cover.jpg)

**Early version, free roam only.** Missions with two players are not supported. They may come later, no promise. Before starting one, play alone.

## You need

- GTA VI version 1.0.2.1, already started at least once with your launcher
- Tequila 1.0.0 or Vodka Continued 1.1.5, exactly these versions, with the "Native" engine. The old Vodka (without "Continued") does not work
- Two Xbox controllers, Windows 10 or 11

## Which version?

| Launcher | Works? |
|---|---|
| Tequila 1.0.0 | Yes |
| Tequila 1.0.1 (rc1, rc2) | No, not yet |
| Vodka Continued 1.1.5 | Yes |
| Vodka Continued 1.1.6 beta | No, not yet |

This mod replaces an internal part of the launcher, made for one exact version. On any other version, `Installer.bat` stops and changes nothing.

## Install

1. Close the game.
2. Download the zip from [Releases](https://github.com/xolde50-spec/GTA6-Split-Screen/releases), right-click it and choose "Extract All".
3. Double-click `Installer.bat`, then press Enter.
4. Start the game as usual. In the city, player 2 presses Start.

With Vodka Continued, the first start prepares the game again: about 10 minutes on the test PC, only once.

To uninstall, close the game and double-click `Desinstaller.bat`.

To play alone, turn "EcranPartage" off in the Mods page of the launcher.

## What it changes

- Tequila: `native\tequila_native.dll` is replaced and one line of 64 letters is changed in `tequila.exe`
- Vodka Continued: `native\hustler_game.dll` is replaced

The originals are kept. Saves, settings and other mods are not touched, and `Desinstaller.bat` puts everything back exactly. This is no longer an official version: uninstall before asking its authors for help, and before updating it.

## With other mods

On Tequila, tried together with ViceTV, Kerosene, Homestead and x3GPS: everything starts. Kerosene can add small stutters.

## Tests done

- Tequila 1.0.0: the game was started 164 times, 153 with the split screen (about 4 h 20)
- Vodka Continued 1.1.5: 32 times, 28 with the split screen (about 55 min)
- Tequila 1.0.1 and Vodka Continued 1.1.6 beta: not tested at all
- These are short automatic tests with simulated controllers, made on December 30 and 31, 2026 while building the mod, on a single PC, with the "Native" engine
- The exact files of this zip were started once on each of the two, about one minute with two players, without a crash
- Crashes recorded: 3 on Tequila (1 of them on purpose), none on Vodka Continued
- Installer and uninstaller: tried on a copy of both, original files put back exactly
- Hardware: Windows 11, Intel Core i5-14400F, 32 GB of memory, AMD Radeon RX 9070 (16 GB), 2560x1440 screen, native picture. Xbox Series X setting on Vodka Continued; on Tequila almost always Series S, with about 6 tests on Series X. No NVIDIA or Intel card, no other PC, no other resolution

## Not tested in game

- The "Play" button of the launcher: the tests started the game directly
- Player 1's weapon wheel without blur and slow motion, and the last fix of player 2's jump
- For player 2: handbrake, shooting from a vehicle, headlights, siren, look behind, being helped up
- Sound with two players: fixed from measurements, not checked by ear
- Night, cutscenes, long sessions with two players
- Any other PC: everything was tried on a single one (Radeon RX 9070, 2560x1440). NVIDIA, Intel and other resolutions are unknown

## Known limits

- No missions with two players: free roam only
- Not for player 2: phone, shops, big map, pause, horn, switching character
- Less smooth than alone: the game draws one picture for each player in turn (30 to 45 per second to share on an i5-14400F and RX 9070)
- Frame generation with two players: XeSS only
- Some grain and trails can show on moving things, and on faces when a head turns
- Vodka Continued itself refuses its Native engine on Radeon RX 6000 and RX 7000 cards

## Sources and credits

GPL-3.0-or-later. The sources are in the [`sources`](sources) folder (also in the zip), the full credits in [`CREDITS.txt`](CREDITS.txt), the licences in [`licences`](licences).
Built on [Tequila](https://github.com/Ememas07/tequila) and [Vodka Continued](https://git.gtahub.st/ClemEsBot1/vodka-continued) (modified libraries, not official versions), [TwinPort](https://github.com/tadikwa/twinport), [4PlayersCoop](https://github.com/vyksav/4PlayersCoop), [Friendzone](https://github.com/Galacticlink/Friendzone) and [ViceHook](https://github.com/0x000NULL/vicehook).

Fan project, not linked to Rockstar Games or Take-Two.
