#include <bunbunmaru.hpp>
#include "platform/3ds/system/Runtime.hpp"
#include "platform/3ds/system/GameLoop.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/Touch.hpp"
#include "platform/3ds/system/AssetRoot.hpp"
#include <3ds.h>
#include "platform/3ds/diagnostics/Performance.hpp"
#include <SDL2/SDL.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
namespace
{
aptHookCookie lifecycleHook;
void OnLifecycle(APT_HookType type, void *)
{
    if (type == APTHOOK_ONRESTORE || type == APTHOOK_ONWAKEUP)
        CtrGameLoop::RequestClockReset();
}
} // namespace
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
void CtrRuntime::Log(const char *text)
{
    FILE *f = fopen("sdmc:/3ds/th06/startup.log", "a");
    if (f)
    {
        fprintf(f, "%s\n", text);
        fclose(f);
    }
    svcOutputDebugString(text, strlen(text));
}
void CtrRuntime::LoadingCheckpoint(const char *operation, int stage)
{
    char message[192];
    const auto heap = mallinfo();
    snprintf(message, sizeof(message), "Stage %d: %s; heap used %d KiB, linear free %lu KiB", stage, operation,
             heap.uordblks / 1024, static_cast<unsigned long>(linearSpaceFree() / 1024));
    Log(message);
}
bool CtrRuntime::Initialize(const char *launchPath)
{
    osSetSpeedupEnable(true);
    mkdir("sdmc:/3ds", 0755);
    mkdir("sdmc:/3ds/th06", 0755);
    if (chdir("sdmc:/3ds/th06"))
        return false;
    if (!Bunbunmaru::Initialize(launchPath))
        return false;
    FILE *f = fopen("startup.log", "w");
    if (f)
        fclose(f);
    {
        char message[96];
        snprintf(message, sizeof(message), "Memory: heap %lu KiB, linear heap %lu KiB",
                 static_cast<unsigned long>(__ctru_heap_size / 1024),
                 static_cast<unsigned long>(__ctru_linear_heap_size / 1024));
        Log(message);
    }
    mkdir("sdmc:/3ds/th06/replay", 0755);
#ifdef TH06_EMBED_ASSETS
    if (R_FAILED(romfsInit()))
    {
        Log("Failed to mount embedded assets");
        return false;
    }
    std::atexit([] { romfsExit(); });
#endif
    f = fopen(TH06_ASSET_ROOT "asset-version.txt", "rb");
    char assetVersion[32]{};
    const auto versionBytes = f ? fread(assetVersion, 1, sizeof(assetVersion), f) : 0;
    if (f)
        fclose(f);
    constexpr char expectedVersion[] = "TH06-3DS assets 3\n";
    if (versionBytes != sizeof(expectedVersion) - 1 ||
        std::memcmp(assetVersion, expectedVersion, sizeof(expectedVersion) - 1))
    {
        Log("Assets are missing or outdated");
        gfxInitDefault();
        consoleInit(GFX_BOTTOM, nullptr);
        printf("Touhou 6 for the 3DS\n\nAssets are missing or outdated.\n\nRun TH06 Asset Converter on your PC.\nCopy "
               "its assets folder to:\n\n sd:/3ds/th06/assets/\n\nPress START to exit.\n");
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
    Log("Runtime initialized");
    if (SDL_Init(SDL_INIT_TIMER))
        return false;
    std::atexit(CtrPerformance::Shutdown);
    CtrPerformance::SetEnabled(CtrSettings::Enabled(CtrSettings::Toggle::PerformanceLog));
    aptHook(&lifecycleHook, OnLifecycle, nullptr);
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
