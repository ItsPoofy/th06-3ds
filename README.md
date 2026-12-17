# Touhou 6 for the 3DS

<img src="assets/icon.png" width="48" height="48" alt="Touhou 6 icon" />

Touhou 6 for the 3DS is a port of **Touhou Koumakyou ~ the Embodiment of Scarlet Devil** for Old and New Nintendo 3DS and 2DS systems. It builds on [GensokyoClub/th06](https://github.com/GensokyoClub/th06). Performance can drop on Lunatic difficulty.

## Features

- Start Custom Practice at a stage section, boss attack or spell card.
- Switch between the original graphics and the EoSD Retexture Pack v0.3.
- Choose the original or new player sprites.
- Switch between the Original, PCB, IN and SA sound sets.
- Remap controls and set shooting and focus to toggle on a button press.
- Use the Point of Collection at any power level or only at full power.
- Show circular boss health bars, a focus hitbox indicator and sidebar counters for lives and bombs.
- Play in Japanese or English, including dialogue and endings.

See [new features and settings](docs/features.md).

## Screenshots

<p align="center">
  <img src="docs/screenshots/main-menu.png" width="260" alt="English main menu" />
  <img src="docs/screenshots/stage-1.png" width="260" alt="Stage 1 gameplay on Normal difficulty" />
  <img src="docs/screenshots/original-8x.png" width="260" alt="Stage 1 in Original mode with the EoSD Retexture Pack" />
</p>

<p align="center">
  <img src="docs/screenshots/custom-practice.png" width="260" alt="Custom Practice setup" />
  <img src="docs/screenshots/stage-4-lunatic.png" width="260" alt="Stage 4 gameplay on Lunatic with the bottom-screen HUD" />
  <img src="docs/screenshots/scores.png" width="260" alt="Score records and selection menu" />
</p>

Screenshots taken in Azahar. The Original mode screenshot uses 8× internal resolution.

## Requirements

- A homebrew-enabled 3DS or 2DS.
- The original Japanese TH06 1.02h or [Touhou Koumakyou: Classic - the Embodiment of Scarlet Devil](https://store.steampowered.com/app/4924840/). Use unmodified game files.
- A Windows 10 or 11 PC to run the converter.
- DSP firmware dumped on your console for audio. See [3DS Hacks Guide](https://3ds.hacks.guide/finalizing-setup.html).

## Installation

1. Download `TH06-Asset-Converter.exe` and either `th06.3dsx` or `th06.cia` from the [latest release](https://github.com/ItsPoofy/th06-3ds/releases/latest).
2. Run the converter from a writable folder on your PC.
3. Select your TH06 game folder containing the DAT archives and `bgm`. For Steam Classic, select `th06c`.
4. Wait for **Assets ready**. The converter creates an `assets` folder beside the executable.
5. Copy that folder to `/3ds/th06/assets/` on your SD card. For wireless transfers, use [FTPD](https://github.com/mtheall/ftpd).

- **3DSX:** Copy `th06.3dsx` to `/3ds/th06/` and launch Touhou 6 from Homebrew Launcher.
- **CIA:** Copy `th06.cia` to your SD card and install it with FBI. You can also install directly through FBI’s **Remote Install > Scan QR Code** using the download QR code. Launch Touhou 6 from the home menu.

[![Download the latest CIA with FBI](docs/download-cia-qr.png)](https://github.com/ItsPoofy/th06-3ds/releases/latest/download/th06.cia)

## Updates

If you're upgrading from version 1.1 or earlier, follow the [installation steps](#installation) once with the 1.2 converter. Replace only the `assets` folder and install the new 3DSX or CIA.

From version 1.2 onward, open **Option > Check for Updates** and press A to install the update. Keep the system powered on until installation finishes. If a download stops, check again to resume it.

## Controls

| Input | Default action |
| --- | --- |
| D-pad / Circle Pad | Move |
| A | Shoot / confirm |
| B | Bomb / back |
| L | Focus |
| X | Skip dialogue |
| START | Pause |

Change bindings in **Option > Controls > Key Config**.

## Reporting bugs

Report problems in [Issues](https://github.com/ItsPoofy/th06-3ds/issues). Include your console model, release version, whether you use CIA or 3DSX, and what happened. For crashes, attach `/3ds/th06/startup.log` and a Luma crash dump if available.

## Building from source

Touhou 6 uses [Prismriver](https://github.com/ItsPoofy/Prismriver), the 3DS game engine shared with Touhou 7, for bullet updates, stage rendering, menus and HUDs.

See the [build instructions](docs/build.md) for the game and asset converter.

## Credits

- ZUN / Team Shanghai Alice (original game)
- [GensokyoClub/th06](https://github.com/GensokyoClub/th06) (original reimplementation)
- [thprac](https://github.com/touhouworldcup/thprac) (Custom Practice)
- ItsPoofy (3DS port)
- Emarrel (EoSD Retexture Pack v0.3)
- [Touhou Patch Center](https://www.thpatch.net/wiki/Touhou_Patch_Center:Main_page) (English translation)
