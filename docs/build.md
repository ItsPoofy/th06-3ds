# Build from source

## Build the 3DSX

Install [devkitPro](https://devkitpro.org/wiki/Getting_Started), the `3ds-dev` group, and the 3DS libraries for SDL2, SDL2_image, and SDL2_ttf. Install CMake, Ninja, and Python 3. Install the Python build dependencies with `python -m pip install Pillow certifi`. CMake fetches Mbed TLS 3.6.8 and verifies its SHA-256. Set `BUNBUNMARU_TLS_ARCHIVE` to a local archive for offline builds. Set `DEVKITPRO` and `DEVKITARM` to your SDK folders.

Clone the repository with Prismriver and Bunbunmaru.

```sh
git clone --recurse-submodules https://github.com/ItsPoofy/th06-3ds.git
cd th06-3ds
```

In a devkitPro shell, configure and build the game:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The output is `build/th06.3dsx`. For a Windows SDK with `.exe` tools, set `CMAKE_TOOLCHAIN_FILE` to `cmake/Windows3DS.cmake`.

To run the game, generate assets with the converter and copy them to `/3ds/th06/assets/` on your SD card. See [Installation](../README.md#installation).

## Package the CIA

Install [makerom v0.18.4](https://github.com/3DSGuy/Project_CTR/releases/tag/makerom-v0.18.4) and [bannertool](https://github.com/Epicpkmn11/bannertool/releases). After building the game, run:

```sh
python tools/package_cia.py build \
  --makerom /path/to/makerom \
  --bannertool /path/to/bannertool
```

The output is `build/th06.cia`. Its title ID is `000400000F706000`. The icon, banner, and permissions come from `packaging/`.

## Build the Windows converter

Install Python 3.12 with Tkinter on Windows. From the repository root, run:

```powershell
python -m pip install -r tools/converter/requirements.txt
python tools/build_converter.py
```

The output is `dist/TH06-Asset-Converter.exe`. It includes Python and its dependencies. The music helper requires .NET Framework 4.5 or later.

The converter reads the user's PC game files, prepares textures and audio, applies translations, and installs the bundled graphics and sound sets. Its resources are in `tools/converter/resources/`. Converted cosmetics are in `bundled-assets/`, and notices are in `licenses/`.

### Rebuild the music helper

Download [VGAudio 2.2.1](https://www.nuget.org/packages/VGAudio/2.2.1). With its `lib/net45/VGAudio.dll` and the .NET Framework C# compiler available, run:

```powershell
csc /optimize+ /reference:VGAudio.dll /out:PrepareAudio.exe tools/PrepareAudio.cs
```

Copy `PrepareAudio.exe` and `VGAudio.dll` to `tools/converter/resources/` before building the converter.

Keep generated assets, PC game files, saves, settings, and crash dumps outside the repository. Set the release version in `updates.json` before building the public binaries. Run the following commands from the repository root with empty output directories outside the checkout.

```sh
python external/Bunbunmaru/package.py updates.json build ui ../th06-update
```

Create a draft release with a matching `vX.Y.Z` tag. Upload the contents of `../th06-update` and the Windows converter before publishing. The release workflow checks the manifest and can generate missing update packages from the public binaries.

## Converter resources

Install the 3DS JPEG, PNG and zlib portlibs. CMake fetches OpenDSP, Zstandard and zlib-ng. For an offline build, point `FETCHCONTENT_SOURCE_DIR_OPENDSP`, `FETCHCONTENT_SOURCE_DIR_CLASSIC_ZSTD` and `FETCHCONTENT_SOURCE_DIR_CLASSIC_ZNG` at the matching checkouts.

Run the desktop converter on the original Japanese game files first. Use its freshly generated assets folder to build the conversion index, audio parameters and supplemental resources. From the repository root, run this command before compiling the game.

```sh
python external/Prismriver/cmake/converter_resources.py 6 tools ORIGINAL_GAME_DIRECTORY CONVERTED_ASSETS_DIRECTORY build/converter/converter.bin
```

Run the desktop converter on the Steam Classic `th06c` folder with a separate output directory. Use Pillow 12.3.0 with zlib-ng 2.3.3 to reproduce the PNG files byte for byte. Generate the Steam index alongside the original index.

```sh
python external/Prismriver/cmake/converter_resources.py 6 tools STEAM_TH06C_DIRECTORY CLASSIC_ASSETS_DIRECTORY build/converter/classic.bin
```

Rebuild `classic.bin` whenever you replace `converter.bin` because the indexes share UI and font resources.

Run the following command from the game repository to prepare the download and record its size and SHA-256 in `updates.json`. Rebuild the game after changing the download.

```sh
python external/Prismriver/cmake/package_converter.py build/converter
```

Upload `build/th06-converter.bin` to the same release as the CIA and 3DSX. Both builds verify the download before conversion.
