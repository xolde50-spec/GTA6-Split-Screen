# GTA 6 Split Screen

Play GTA VI with two players on one PC, on one screen. Player 1 on top, player 2 below: one plays Jason, the other Lucia.

![Split screen](images/cover.jpg)

**[Watch the gameplay video](https://youtu.be/T3DqbhQWXPI)** (6 minutes, two real controllers, one person playing both players)

**First version, free roam.** It works on the test PC, and your feedback will help make it better on others. Missions with two players are not supported yet: before starting one, play alone.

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

With Vodka Continued, the first start prepares the game again: about 12 minutes on the test PC, only once.

**To uninstall**, close the game and double-click `Desinstaller.bat`. Do it before updating Tequila or Vodka Continued, and before asking their authors for help, as this is a modified version.

**To play alone**, turn "EcranPartage" off in the Mods page of the launcher.

## With other mods

On Tequila, tried together with ViceTV, Kerosene, Homestead and x3GPS: everything starts. On Vodka Continued, played with ViceTV, Kerosene, Homestead and x3GPS on, without a crash. Kerosene can add small stutters.

## Good to know

- Free roam only, no missions with two players
- Player 2 does not have the phone, shops, big map, pause, horn or character switch
- Less smooth than alone, as the game draws one picture for each player in turn: 30 to 45 per second to share on an i5-14400F and RX 9070, without upscaling
- Frame generation with two players: XeSS only
- Some grain and trails can show on moving things, and on faces when a head turns
- Vodka Continued itself refuses its Native engine on Radeon RX 6000 and RX 7000 cards

## Tests done

- Played by hand by the author with two real controllers, on Tequila, during development. It helped find and fix several bugs, such as a crash when player 1 died
- Played by the author on a real Vodka Continued 1.1.5 with the published zip: started with the "Play" button, two controllers, other mods on. About 4 and a half minutes with two players, no crash, about 31 real pictures per second to share
- Tequila 1.0.0: 164 automatic starts, 153 with the split screen (about 4 h 20 in total). 3 crashes recorded while building the mod, 1 of them on purpose
- Vodka Continued 1.1.5: 32 automatic starts, 28 with the split screen (about 55 min in total), no crash
- The final files: one automatic run on each, about one minute with two players, no crash
- The published zip was downloaded again, then installed and uninstalled on a real Tequila: its files came back identical to the originals
- Test PC: Windows 11, Intel Core i5-14400F, 32 GB, Radeon RX 9070 (16 GB), 2560x1440, no upscaling, "Native" engine, mostly the Series S setting on Tequila and Series X on Vodka Continued. It is the only PC tried so far

## Still to confirm in game

- Starting from Tequila's "Play" button with the final files (the one of Vodka Continued works)
- For player 2: handbrake, shooting from a vehicle, headlights, siren, look behind, being helped up, and the last fix of the jump
- Player 1's weapon wheel without blur and slow motion
- Sound with two players: fixed from measurements, not yet checked by ear
- Night, cutscenes and long sessions with two players
- Other PCs: NVIDIA, Intel, other AMD cards, other resolutions

Tried it on another PC? Tell us what works and what does not in [Issues](https://github.com/xolde50-spec/GTA6-Split-Screen/issues).

## Sources and credits

GPL-3.0-or-later. The sources are in the [`sources`](sources) folder (also in the zip), the full credits in [`CREDITS.txt`](CREDITS.txt), the licences in [`licences`](licences).
Built on [Tequila](https://github.com/Ememas07/tequila) and [Vodka Continued](https://git.gtahub.st/ClemEsBot1/vodka-continued) (modified libraries, not official versions), [TwinPort](https://github.com/tadikwa/twinport), [4PlayersCoop](https://github.com/vyksav/4PlayersCoop), [Friendzone](https://github.com/Galacticlink/Friendzone) and [ViceHook](https://github.com/0x000NULL/vicehook).

Fan project, not linked to Rockstar Games or Take-Two.
