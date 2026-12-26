#include <touhou_ctr/AssetConversion.hpp>
#include "platform/3ds/rendering/NativeImage.hpp"
#include <bunbunmaru.hpp>
#include "platform/3ds/system/Runtime.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/Touch.hpp"
#include "platform/3ds/system/AssetRoot.hpp"
#include <3ds.h>
#include "platform/3ds/diagnostics/Diagnostics.hpp"
#include <SDL2/SDL.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
extern "C"
{
    // libctru sizes the heaps from the memory this process was granted. The
    // game's own data needs a fixed 30 MB heap; a linear (GPU) heap size of 0
    // gives the linear heap everything else. An Old 3DS grants about 64 MB,
    // leaving it the 26 MB this port was built around; a New 3DS can grant
    // more, which then goes to textures and audio.
    u32 __ctru_heap_size = 30 * 1024 * 1024;
    u32 __ctru_linear_heap_size = 0;
    u32 __stacksize__ = 512 * 1024;
}
bool CtrRuntime::Initialize(const char *launchPath)
{
    osSetSpeedupEnable(true);
    mkdir("sdmc:/3ds", 0755);
    mkdir("sdmc:/3ds/th06", 0755);
    if (chdir("sdmc:/3ds/th06"))
        return false;
    CtrDiagnostics::Initialize();
    std::atexit(CtrDiagnostics::Shutdown);
    const auto menu = Bunbunmaru::MenuRenderer::ForScreen<CtrNative::ScreenBatch>();
    if (!Bunbunmaru::Initialize(launchPath, menu))
        return false;
    TouhouCtr::Log::Startup("Memory: heap %lu KiB, linear heap %lu KiB",
                            static_cast<unsigned long>(__ctru_heap_size / 1024),
                            static_cast<unsigned long>(__ctru_linear_heap_size / 1024));
    mkdir("sdmc:/3ds/th06/replay", 0755);
#ifdef TH06_EMBED_ASSETS
    if (R_FAILED(romfsInit()))
    {
        TouhouCtr::Log::Error("Failed to mount embedded assets");
        return false;
    }
    std::atexit([] { romfsExit(); });
#endif
#ifndef TH06_EMBED_ASSETS
    if (!TouhouCtr::ConvertOriginalAssets("sdmc:/3ds/th06"))
        return false;
#endif
    FILE *f = fopen(TH06_ASSET_ROOT "asset-version.txt", "rb");
    char assetVersion[32]{};
    const auto versionBytes = f ? fread(assetVersion, 1, sizeof(assetVersion), f) : 0;
    if (f)
        fclose(f);
    constexpr char expectedVersion[] = "TH06-3DS assets 3\n";
    if (versionBytes != sizeof(expectedVersion) - 1 ||
        std::memcmp(assetVersion, expectedVersion, sizeof(expectedVersion) - 1))
    {
        TouhouCtr::Log::Error("Assets are missing or outdated");
        gfxInitDefault();
        consoleInit(GFX_BOTTOM, nullptr);
        printf("Touhou 6 for the 3DS\n\nAssets are missing or outdated.\n\n"
               "Copy the six DAT files and bgm folder\ninto an empty /3ds/th06/assets/\n"
               "folder. For Steam Classic, use all\nseven DAT files and bgm from th06c.\n"
               "Restart with Wi-Fi to convert.\n\nPress START to exit.\n");
        while (aptMainLoop())
        {
            hidScanInput();
            if (hidKeysDown() & KEY_START)
                break;
            gspWaitForVBlank();
        }
        gfxExit();
        return false;
    }
    CtrSettings::Load();
    CtrDisplay::Load();
    TouhouCtr::Log::Startup("Runtime initialized");
    if (SDL_Init(SDL_INIT_TIMER))
        return false;
    CtrDiagnostics::SetPerformanceLog(CtrSettings::Enabled(CtrSettings::Toggle::PerformanceLog));
    return true;
}
bool CtrRuntime::Poll()
{
    if (Bunbunmaru::ExitRequested() || !aptMainLoop())
        return false;
    hidScanInput();
    CtrTouch::Scan();
    return (hidKeysHeld() & (KEY_START | KEY_SELECT)) != (KEY_START | KEY_SELECT);
}
