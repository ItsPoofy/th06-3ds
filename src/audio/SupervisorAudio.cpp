#include "core/Supervisor.hpp"
#include "audio/SoundPlayer.hpp"
#ifdef __3DS__
#include "platform/3ds/audio/NdspAudio.hpp"
#include "platform/3ds/audio/MusicHistory.hpp"
#include "practice/Session.hpp"
#endif
#include <cstdio>
#include <cstring>
ZunResult Supervisor::PlayAudio(const char *path)
{
    if (cfg.musicMode != WAV || !path)
        return ZUN_ERROR;
    char wavName[256];
    if (std::strlen(path) >= sizeof(wavName) - 4)
        return ZUN_ERROR;
    const char *extension = std::strrchr(path, '.');
    if (!extension || std::strchr(extension, '/') || std::strchr(extension, '\\'))
        return ZUN_ERROR;
    const int prefixLength = extension - path;
    std::snprintf(wavName, sizeof(wavName), "%.*s.wav", prefixLength, path);
#ifdef __3DS__
    if (Practice::Current().running && Practice::Current().KeepsMusicOnRetry() && CtrAudio::MusicPlaying(wavName))
        return ZUN_SUCCESS;
#endif
    if (g_SoundPlayer.LoadWav(wavName) != ZUN_SUCCESS)
        return ZUN_ERROR;
    const auto result = g_SoundPlayer.PlayBGM(g_SoundPlayer.HasLoop());
#ifdef __3DS__
    if (result == ZUN_SUCCESS)
        MusicHistory::Encounter(wavName);
#endif
    return result;
}
ZunResult Supervisor::StopAudio()
{
    if (cfg.musicMode != WAV)
        return ZUN_ERROR;
    g_SoundPlayer.StopBGM();
    return ZUN_SUCCESS;
}
ZunResult Supervisor::FadeOutMusic(f32 fadeOutSeconds)
{
#ifdef __3DS__
    if (Practice::Current().running && Practice::Current().KeepsMusicOnRetry())
        return ZUN_SUCCESS;
#endif
    if (cfg.musicMode != WAV)
        return ZUN_ERROR;
    if (effectiveFramerateMultiplier > 0 && effectiveFramerateMultiplier <= 1)
        fadeOutSeconds /= effectiveFramerateMultiplier;
    g_SoundPlayer.FadeOut(fadeOutSeconds);
    return ZUN_SUCCESS;
}
