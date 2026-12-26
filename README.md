# Touhou 6 for the 3DS

<img src="assets/icon.png" width="48" height="48" alt="Touhou 6 icon" />

Touhou 6 for the 3DS is a port of **Touhou Koumakyou ~ the Embodiment of Scarlet Devil** for Old and New Nintendo 3DS, based on [GensokyoClub/th06](https://github.com/GensokyoClub/th06).

## Features

- Custom Practice
- 3D stereoscopic mode
- Split-screen mode
- Sidebar lives and bombs
- Classic and circular boss health bars
- Retexture Pack and modern player sprites
- Sound sets from Touhou 7, 8 and 11
- English menus, dialogue and endings

[New features and settings](docs/features.md)

> [!IMPORTANT]
> Fixes for bugs in the original game can cause replays recorded on the 3DS to desync on PC. Turn **Gameplay Bug Fixes** off before recording for PC. The port automatically disables these fixes when playing original PC replays. See [New features](docs/features.md#gameplay-bug-fixes) for the full list.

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

### Drag and drop (CIA or 3DSX)

[Download the latest release](https://github.com/ItsPoofy/th06-3ds/releases/latest). Install `th06.cia` with FBI or copy `th06.3dsx` to `/3ds/th06/` for the Homebrew Launcher.

Drag the original files into an empty `/3ds/th06/assets/` folder on the SD card. Use the files for your edition.

- **Original Japanese 1.02h** — Copy the six original DAT archives and the `bgm` folder with WAV music.
- **Steam Classic** — Open `th06c` and copy its seven `th06*.dat` archives and the `bgm` folder with WAV music.

Launch the game and press **A**. The game downloads `th06-converter.bin` over Wi-Fi and converts the files on the 3DS. An interrupted download resumes on the next attempt. Conversion on the console may take much longer than [conversion on Windows](#convert-on-windows-optional).

After verification, the game moves the original files to `/3ds/th06/backup/`. Press **A** to keep them or **X** twice to delete them.

[OpenDSP](https://github.com/Cellenseres/OpenDSP) supplies the audio firmware.

### Convert on Windows (optional)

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
