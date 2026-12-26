# Touhou 6 for the 3DS

<img src="assets/icon.png" width="48" height="48" alt="Touhou 6 icon" />

Touhou 6 for the 3DS is a port of **Touhou Koumakyou ~ the Embodiment of Scarlet Devil** for Old and New Nintendo 3DS, based on [GensokyoClub/th06](https://github.com/GensokyoClub/th06).

## Features

- Adjust stage depth with the 3D slider.
- Turn on **Catch Up** to recover lost time when frames run late.
- Choose whether to apply fixes for original gameplay bugs.
- Start Custom Practice at a stage section, boss attack or spell card.
- Switch between the original graphics and the Retexture Pack.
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

## Requirements

- A homebrew-enabled 3DS or 2DS.
- The original Japanese TH06 1.02h or [Touhou Koumakyou: Classic - the Embodiment of Scarlet Devil](https://store.steampowered.com/app/4924840/). Use unmodified game files.

## Installation

### Drag and drop (CIA)

Install `th06.cia` from the [latest release](https://github.com/ItsPoofy/th06-3ds/releases/latest) or scan the release QR code with FBI. Conversion on the 3DS may take much longer than [conversion on Windows](#convert-on-windows). Keep the console connected to power.

Drag the original files into an empty `/3ds/th06/assets/` folder on the SD card. Use the files for your edition.

- **Original Japanese 1.02h** — Copy the six original DAT archives and the `bgm` folder with WAV music.
- **Steam Classic** — Open `th06c` and copy its seven `th06*.dat` archives and the `bgm` folder with WAV music. Keep the filenames unchanged.

Launch the game and press **A** to convert.

After verification, the game moves the original files to `/3ds/th06/backup/`. Press **A** to keep them or **X** twice to delete them. Keep a copy on your PC.

[OpenDSP](https://github.com/Cellenseres/OpenDSP) supplies the audio firmware.

### Convert on Windows

1. Download `TH06-Asset-Converter.exe` and either `th06.3dsx` or `th06.cia` from the [latest release](https://github.com/ItsPoofy/th06-3ds/releases/latest).
2. Run the converter from a writable folder on your PC.
3. Select your TH06 game folder containing the DAT archives and `bgm`. For Steam Classic, select `th06c`.
4. Wait for **Assets ready**. The converter creates an `assets` folder beside the executable.
5. Copy that folder to `/3ds/th06/assets/` on your SD card. For wireless transfers, use [FTPD](https://github.com/mtheall/ftpd).

- **3DSX:** Copy `th06.3dsx` to `/3ds/th06/` and launch Touhou 6 from Homebrew Launcher.
- **CIA:** Copy `th06.cia` to your SD card and install it with FBI. You can also install directly through FBI’s **Remote Install > Scan QR Code** using the download QR code. Launch Touhou 6 from the home menu.

[![Download the latest CIA with FBI](docs/download-cia-qr.png)](https://github.com/ItsPoofy/th06-3ds/releases/latest/download/th06.cia)

## Updates

Open **Option > Check for Updates** and press A to install the update. If you use assets from version 1.1 or earlier, [convert the original files](#installation) again. Replace only the `assets` folder.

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

Touhou 6 uses [Prismriver](https://github.com/ItsPoofy/Prismriver), a shared engine for future Touhou ports.

See the [build instructions](docs/build.md) for the game and asset converter.

## Credits

- ZUN / Team Shanghai Alice (original game)
- [GensokyoClub/th06](https://github.com/GensokyoClub/th06) (original reimplementation)
- [thprac](https://github.com/touhouworldcup/thprac) (Custom Practice)
- ItsPoofy (3DS port)
- Emarrel (EoSD Retexture Pack v0.3)
- [Touhou Patch Center](https://www.thpatch.net/wiki/Touhou_Patch_Center:Main_page) (English translation)
