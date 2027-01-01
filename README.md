# GTA 6 Split Screen

Play GTA VI with two players on one PC, on one screen. Player 1 on top, player 2 below: one plays Jason, the other Lucia.

![Split screen](images/cover.jpg)

**[Watch the gameplay video](https://youtu.be/T3DqbhQWXPI)** (6 minutes, recorded with version 1.0, two real controllers, one person playing both players)

**Free roam.** Made and tried on one PC: your feedback will help make it better on others. Missions with two players are not supported: before starting one, play alone.

## New in 1.1

- Player 2 picks up weapons from the ground: a new weapon goes into their wheel and their hands
- Player 2 can drop a weapon: open the wheel, then hold B
- C4 works for player 2: throw it, then D-pad right to set it off
- The weapon in player 2's hands now follows the one chosen in the wheel
- Player 1 goes anywhere. Player 2 stays within 25 m of player 1 on foot, 90 m in a vehicle
- If player 1 gets too far, player 2 is brought next to them, or into a free seat of their vehicle
- Steadier camera for player 2, mostly on foot. It starts on the farthest of three views, and D-pad down held + X changes it

## What player 2 can do

- Join at any time with Start on the second controller
- Walk, run, crouch, take cover, aim, shoot, punch and reload
- Get in, steal and drive vehicles
- Use their own camera, weapon wheel, inventory, health bar and minimap

## Safe to try

- **It checks before it changes anything.** If your version is not the right one, `Installer.bat` stops and leaves everything as it was
- **You can go back in one double-click.** The original files are kept, and `Desinstaller.bat` puts them back
- **It stays in your launcher's folder.** No administrator rights, nothing else installed on Windows. The installer does not touch your saves, your settings or your other mods
- **It does not go online.** The mod opens no internet connection of its own
- **You can check it yourself.** All the source code is public, with the steps to build it, and the SHA-256 of the zip is on the release page

What it replaces: one file of the "native" folder (`tequila_native.dll` or `hustler_game.dll`). For Tequila, it also changes the 64 characters in `tequila.exe` that Tequila uses to recognise that file, and nothing else in it. It also adds `EcranPartage.asi` to your "mods" folder, and ViceHook if it is missing or too old.

The files are not signed, like those of many mods, so Windows or your antivirus may show a warning. If you have a doubt, compare the SHA-256 or build it from the sources. The game keeps saving as usual while you play: a copy of your saves is always a good idea before trying a mod.

## You need

- GTA VI version 1.0.2.1, already started at least once with your launcher
- Tequila 1.0.0 or Vodka Continued 1.1.5, exactly these versions, with the "Native" engine. The old Vodka (without "Continued") does not work
- Two Xbox controllers, Windows 10 or 11

## Which version?

| Launcher | Works? |
|---|---|
| Tequila 1.0.0 | Yes (1.1 not yet played on it) |
| Tequila 1.0.1, 1.1.0 | No, not yet |
| Vodka Continued 1.1.5 | Yes |
| Vodka Continued 1.1.6 beta | No, not yet |

This mod replaces an internal part of the launcher, made for one exact version. On any other version, `Installer.bat` stops and changes nothing.

## Install

1. Close the game.
2. Download the zip from [Releases](https://github.com/xolde50-spec/GTA6-Split-Screen/releases), right-click it and choose "Extract All".
3. Double-click `Installer.bat`, then press Enter.
4. Start the game as usual. In the city, player 2 presses Start.

If you already have version 1.0, just run the new `Installer.bat`: no need to uninstall first.

With Vodka Continued, the first start prepares the game again: about 12 minutes on the test PC, only once.

**To uninstall**, close the game and double-click `Desinstaller.bat`. Do it before updating Tequila or Vodka Continued, and before asking their authors for help, as this is a modified version.

**To play alone**, turn "EcranPartage" off in the Mods page of the launcher.

## With other mods

Version 1.0, on Tequila, was tried together with ViceTV, Kerosene, Homestead and x3GPS: everything starts. On Vodka Continued, versions 1.0 and 1.1 were played with ViceTV, Kerosene, Homestead and x3GPS on. Kerosene can add small stutters.

## Good to know

- Free roam only, no missions with two players
- Player 2 stays within 25 m of player 1 on foot, 90 m in a vehicle
- In a vehicle, player 2's camera can still stutter
- A C4 thrown at a car can land under it instead of sticking to it
- Player 2 does not have the phone, big map, pause, horn or character switch. Shops were not tried
- Less smooth than alone, as the game draws one picture for each player in turn: 30 to 45 per second to share on an i5-14400F and RX 9070, without upscaling
- Frame generation with two players: XeSS only
- Some grain and trails can show on moving things, and on faces when a head turns
- Vodka Continued itself refuses its Native engine on Radeon RX 6000 and RX 7000 cards

## Tests done

- Version 1.1 was played by the author on a real Vodka Continued 1.1.5, in short sessions with other mods on, using a test build (the same code, plus a log file). No crash recorded
- Automatic tests on Vodka Continued 1.1.5 while building it: picking up and firing two weapons, throwing and setting off C4, the distance limit on foot
- Version 1.0 was played with two real controllers on Tequila and Vodka Continued, and started automatically 164 times on Tequila 1.0.0 and 32 times on Vodka Continued
- Test PC: Windows 11, Intel Core i5-14400F, 32 GB, Radeon RX 9070 (16 GB), 2560x1440, "Native" engine. It is the only PC tried so far

## Still to confirm in game

- Version 1.1 on Tequila 1.0.0: its new functions were only played on Vodka Continued
- Player 2's two closer camera views and their shortcut
- For player 2: the throwing gesture, handbrake, shooting from a vehicle, headlights, siren, look behind, being helped up
- Player 1's weapon wheel without blur and slow motion
- Sound with two players: fixed from measurements, not yet checked by ear
- Night, cutscenes and long sessions with two players
- Other PCs: NVIDIA, Intel, other AMD cards, other resolutions

Tried it on another PC? Tell us what works and what does not in [Issues](https://github.com/xolde50-spec/GTA6-Split-Screen/issues).

## Sources and credits

GPL-3.0-or-later. The sources are in the [`sources`](sources) folder (also in the zip), the full credits in [`CREDITS.txt`](CREDITS.txt), the licences in [`licences`](licences).
Built on [Tequila](https://github.com/Ememas07/tequila) and [Vodka Continued](https://git.gtahub.st/ClemEsBot1/vodka-continued) (modified libraries, not official versions), [TwinPort](https://github.com/tadikwa/twinport), [4PlayersCoop](https://github.com/vyksav/4PlayersCoop), [Friendzone](https://github.com/Galacticlink/Friendzone) and [ViceHook](https://github.com/0x000NULL/vicehook).

Fan project, not linked to Rockstar Games or Take-Two.
