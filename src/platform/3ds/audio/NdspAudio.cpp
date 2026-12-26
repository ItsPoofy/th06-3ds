#include <opendsp.h>
#include "platform/3ds/audio/AudioAssetFormat.hpp"
#include <touhou_ctr/Log.hpp>
#include <string>
#include "platform/3ds/audio/NdspAudio.hpp"
#include "platform/3ds/audio/SfxMixer.hpp"
#include "platform/3ds/audio/SfxVoices.hpp"
#include "platform/3ds/system/AssetPath.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/Runtime.hpp"
#include <3ds.h>
#include <SDL2/SDL_thread.h>
#include <SDL2/SDL_timer.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
constexpr unsigned BlockBytes = 8192, Slots = 3;
using CtrAudioAssets::Block;
struct Slot
{
    ndspWaveBuf wave[2]{};
    ndspAdpcmData context[2]{};
    u8 *data[2]{};
    u32 block = 0;
};
enum class Lifecycle
{
    Off,
    Starting,
    Ready,
    Stopping
};
enum class Playback
{
    Stopped,
    Playing,
    Paused
};
struct AudioState
{
    std::string loadedMusic;
    Slot slots[Slots];
    FILE *music = nullptr;
    std::vector<Block> blocks;
    u16 coefficients[2][16]{};
    // First sample of each block, and the track length, for position and seeking.
    std::vector<u32> blockStarts;
    u32 totalSamples = 0, lastPosition = 0;
    u32 rate = 0, nextBlock = 0, loopBlock = 0;
    unsigned nextSlot = 0;
    Lifecycle lifecycle = Lifecycle::Off;
    Playback playback = Playback::Stopped;
    bool looping = false;
    float lastMusicGain = -1;
    u64 clearedAt = 0, fadeStart = 0, fadeDuration = 0;
    SDL_Thread *worker = nullptr;
    std::atomic_bool quit = false;
    LightLock musicLock;
    LightEvent streamEvent;
    std::atomic_bool streamActive = false, fadeActive = false;
    std::atomic_int musicVolume = 100;
};
AudioState audio;
bool Ready()
{
    return audio.lifecycle == Lifecycle::Ready;
}
bool Playing()
{
    return audio.playback != Playback::Stopped;
}
bool Paused()
{
    return audio.playback == Playback::Paused;
}
void OnAudioFrame(void *)
{
    CtrSfx::OnAudioFrame();
    // NDSP callback: signal the worker without file I/O or the stream lock.
    if (!audio.streamActive.load(std::memory_order_acquire))
        return;
    if (audio.fadeActive.load(std::memory_order_relaxed))
    {
        LightEvent_Signal(&audio.streamEvent);
        return;
    }
    for (const auto &slot : audio.slots)
        if (slot.wave[0].status == NDSP_WBUF_DONE && slot.wave[1].status == NDSP_WBUF_DONE)
        {
            LightEvent_Signal(&audio.streamEvent);
            return;
        }
}
struct Guard
{
    Guard() { LightLock_Lock(&audio.musicLock); }
    ~Guard() { LightLock_Unlock(&audio.musicLock); }
};
std::string Path(const char *input, const char *ext)
{
    auto name = CtrAssets::Normalize(input);
    name = name.substr(name.find_last_of('/') + 1);
    if (auto dot = name.find_last_of('.'); dot != std::string::npos)
        name.resize(dot);
    return TH06_ASSET_ROOT "audio/" + name + ext;
}
void Mix(int channel, float left, float right)
{
    float mix[12]{};
    mix[0] = left * CtrSfxMixer::ChannelGain;
    mix[1] = right * CtrSfxMixer::ChannelGain;
    ndspChnSetMix(channel, mix);
}
void ClearChannelsLocked()
{
    for (int c = 0; c < 2; c++)
    {
        ndspChnSetPaused(c, true);
        ndspChnWaveBufClear(c);
    }
    audio.clearedAt = ndspGetFrameCount();
}
void StopLocked()
{
    audio.streamActive.store(false, std::memory_order_release);
    audio.fadeActive = false;
    audio.playback = Playback::Stopped;
    audio.fadeStart = audio.fadeDuration = 0;
    audio.lastMusicGain = -1;
    ClearChannelsLocked();
    if (audio.music)
        fclose(audio.music);
    audio.music = nullptr;
    audio.blocks.clear();
    audio.blockStarts.clear();
    audio.totalSamples = audio.lastPosition = 0;
}
bool Fill(unsigned slot)
{
    if (audio.nextBlock >= audio.blocks.size())
    {
        if (!audio.looping)
            return false;
        audio.nextBlock = audio.loopBlock;
    }
    auto &s = audio.slots[slot];
    s.block = audio.nextBlock;
    const auto &b = audio.blocks[audio.nextBlock++];
    if (fseek(audio.music, b.offset, SEEK_SET) != 0)
        return false;
    for (int c = 0; c < 2; c++)
    {
        if (fread(s.data[c], 1, b.bytes, audio.music) != b.bytes)
            return false;
        DSP_FlushDataCache(s.data[c], b.bytes);
        s.context[c] = b.context[c];
        s.wave[c] = {};
        s.wave[c].data_adpcm = s.data[c];
        s.wave[c].nsamples = b.samples;
        s.wave[c].adpcm_data = &s.context[c];
    }
    for (int c = 0; c < 2; c++)
        ndspChnWaveBufAdd(c, &s.wave[c]);
    return true;
}
int StreamThread(void *)
{
    if (SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH) != 0)
        TouhouCtr::Log::Error("NDSP: could not raise music refill thread priority");
    while (!audio.quit)
    {
        LightEvent_Wait(&audio.streamEvent);
        if (audio.quit)
            break;
        {
            Guard guard;
            if (Playing())
            {
                float gain = audio.musicVolume.load(std::memory_order_relaxed) * .01f;
                if (audio.fadeDuration)
                {
                    const u64 elapsed = osGetTime() - audio.fadeStart;
                    if (elapsed >= audio.fadeDuration)
                    {
                        StopLocked();
                        gain = 0;
                    }
                    else
                        gain *= std::pow(10.f, -2.5f * float(elapsed) / audio.fadeDuration);
                }
                if (gain != audio.lastMusicGain)
                {
                    Mix(0, gain, 0);
                    Mix(1, 0, gain);
                    audio.lastMusicGain = gain;
                }
                for (unsigned refilled = 0; Playing() && refilled < Slots; refilled++)
                {
                    auto &s = audio.slots[audio.nextSlot];
                    if (s.wave[0].status != NDSP_WBUF_DONE || s.wave[1].status != NDSP_WBUF_DONE)
                        break;
                    if (Fill(audio.nextSlot))
                        audio.nextSlot = (audio.nextSlot + 1) % Slots;
                    else
                    {
                        if (audio.nextBlock < audio.blocks.size() || audio.looping)
                        {
                            TouhouCtr::Log::Error("NDSP: music read failed");
                            StopLocked();
                        }
                        else if (!ndspChnIsPlaying(0) && !ndspChnIsPlaying(1))
                            StopLocked();
                        break;
                    }
                }
            }
        }
    }
    return 0;
}
} // namespace
bool CtrAudio::Initialize()
{
    if (Ready())
        return true;
    const Result result = opendspInit();
    if (R_FAILED(result))
    {
        TouhouCtr::Log::Error("NDSP initialization failed (0x%08lX). Continuing without audio.",
                              static_cast<unsigned long>(result));
        return false;
    }
    audio.lifecycle = Lifecycle::Starting;
    LightLock_Init(&audio.musicLock);
    LightEvent_Init(&audio.streamEvent, RESET_ONESHOT);
    audio.musicVolume = CtrSettings::BgmVolume();
    audio.streamActive = false;
    audio.fadeActive = false;
    if (!CtrSfx::Initialize(CtrSettings::SfxVolume()))
    {
        Shutdown();
        return false;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    // The default cubic curve also changes loud solo music.
    ndspSetClippingMode(NDSP_CLIP_NORMAL);
    for (auto &s : audio.slots)
        for (int c = 0; c < 2; c++)
        {
            s.data[c] = static_cast<u8 *>(linearAlloc(BlockBytes));
            if (!s.data[c])
            {
                Shutdown();
                return false;
            }
        }
    audio.quit = false;
    audio.worker = SDL_CreateThread(StreamThread, "th06-ndsp", nullptr);
    if (!audio.worker)
    {
        Shutdown();
        return false;
    }
    ndspSetCallback(OnAudioFrame, nullptr);
    audio.lifecycle = Lifecycle::Ready;
    TouhouCtr::Log::Audio("NDSP: DSP-ADPCM music and 32-voice software-mixed PCM16 effects");
    return true;
}
void CtrAudio::Shutdown()
{
    if (audio.lifecycle == Lifecycle::Off)
        return;
    audio.lifecycle = Lifecycle::Stopping;
    TouhouCtr::Log::Audio("Audio shutdown: stopping workers");
    // DSP cancellation stops frame progress. Keep queued buffers alive through ndspExit.
    CtrSfx::StopForDspShutdown();
    audio.streamActive = false;
    audio.quit = true;
    LightEvent_Signal(&audio.streamEvent);
    if (audio.worker)
        SDL_WaitThread(audio.worker, nullptr);
    audio.worker = nullptr;
    {
        Guard guard;
        StopLocked();
    }
    for (int ch = 0; ch < 24; ch++)
        ndspChnWaveBufClear(ch);
    // Keep the static callback valid until NDSP's own thread has stopped.
    TouhouCtr::Log::Audio("Audio shutdown: stopping DSP");
    opendspExit();
    ndspSetCallback(nullptr, nullptr);
    audio.lifecycle = Lifecycle::Off;
    for (auto &s : audio.slots)
        for (auto &data : s.data)
        {
            if (data)
                linearFree(data);
            data = nullptr;
        }
    CtrSfx::ReleaseAfterDspShutdown();
    TouhouCtr::Log::Audio("Audio shutdown complete");
}
bool CtrAudio::LoadMusic(const char *path)
{
    if (!Ready())
        return false;
    Guard guard;
    StopLocked();
    audio.loadedMusic = path;
    audio.music = fopen(Path(path, ".ndsp").c_str(), "rb");
    if (!audio.music)
        return false;
    CtrAudioAssets::MusicHeader header{};
    bool ok = fread(&header, 1, sizeof(header), audio.music) == sizeof(header) && CtrAudioAssets::Valid(header);
    if (ok)
    {
        audio.rate = header.rate;
        audio.loopBlock = header.loopBlock;
        audio.blocks.resize(header.blockCount);
        ok = fread(audio.coefficients, 1, sizeof(audio.coefficients), audio.music) == sizeof(audio.coefficients) &&
             fread(audio.blocks.data(), sizeof(Block), audio.blocks.size(), audio.music) == audio.blocks.size();
        fseek(audio.music, 0, SEEK_END);
        const long size = ftell(audio.music);
        for (const auto &b : audio.blocks)
            ok = ok && b.samples > 0 && b.samples <= CtrAudioAssets::MaximumBlockSamples &&
                 b.bytes == ((b.samples + CtrAudioAssets::AdpcmFrameSamples - 1) / CtrAudioAssets::AdpcmFrameSamples) *
                                CtrAudioAssets::AdpcmFrameBytes &&
                 b.offset >= sizeof(header) + sizeof(audio.coefficients) + audio.blocks.size() * sizeof(Block) &&
                 u64(b.offset) + 2 * b.bytes <= u64(size) && (b.context[0].index >> 4) < 8 &&
                 (b.context[1].index >> 4) < 8;
    }
    if (!ok)
    {
        TouhouCtr::Log::Error("NDSP: invalid music asset");
        StopLocked();
        return false;
    }
    audio.blockStarts.resize(audio.blocks.size());
    for (size_t i = 0; i < audio.blocks.size(); i++)
    {
        audio.blockStarts[i] = audio.totalSamples;
        audio.totalSamples += audio.blocks[i].samples;
    }
    return true;
}
bool CtrAudio::MusicPlaying(const char *path)
{
    if (!Ready())
        return false;
    Guard guard;
    return audio.music && Playing() && (!path || audio.loadedMusic == path);
}
bool CtrAudio::HasLoop()
{
    if (!Ready())
        return false;
    Guard guard;
    return audio.music && audio.loopBlock < audio.blocks.size();
}
namespace
{
// Queues the loaded track from firstBlock. Expects the lock and cleared channels.
bool StartLocked(u32 firstBlock)
{
    // The DSP must acknowledge queue clearing before those fixed buffers are reused.
    const u32 waitStart = SDL_GetTicks();
    while (u32(ndspGetFrameCount() - audio.clearedAt) < 2)
    {
        if (audio.quit.load(std::memory_order_acquire) || aptShouldClose())
            return false;
        if (SDL_GetTicks() - waitStart >= 1000)
        {
            TouhouCtr::Log::Error("Music stopped: DSP did not acknowledge the cleared queue");
            return false;
        }
        SDL_Delay(1);
    }
    audio.nextBlock = firstBlock;
    audio.nextSlot = 0;
    audio.lastPosition = audio.blockStarts[firstBlock];
    audio.fadeStart = audio.fadeDuration = 0;
    audio.fadeActive = false;
    audio.musicVolume = CtrSettings::BgmVolume();
    for (int c = 0; c < 2; c++)
    {
        ndspChnReset(c);
        ndspChnSetPaused(c, true);
        ndspChnSetFormat(c, NDSP_FORMAT_MONO_ADPCM);
        ndspChnSetRate(c, audio.rate);
        ndspChnSetInterp(c, NDSP_INTERP_POLYPHASE);
        ndspChnSetAdpcmCoefs(c, audio.coefficients[c]);
        const float gain = CtrSettings::BgmVolume() * .01f;
        Mix(c, c == 0 ? gain : 0, c == 1 ? gain : 0);
    }
    for (unsigned i = 0; i < Slots; i++)
        if (!Fill(i))
        {
            StopLocked();
            return false;
        }
    // Release both queued channels in the same DSP update.
    if (!Paused())
    {
        ndspChnSetPaused(0, false);
        ndspChnSetPaused(1, false);
    }
    if (!Paused())
        audio.playback = Playback::Playing;
    audio.streamActive.store(true, std::memory_order_release);
    LightEvent_Signal(&audio.streamEvent);
    return true;
}
} // namespace
bool CtrAudio::PlayMusic(bool loop)
{
    if (!Ready() || aptShouldClose())
        return false;
    Guard guard;
    if (!audio.music || audio.blocks.empty())
        return false;
    audio.looping = loop;
    audio.playback = Playback::Playing;
    if (StartLocked(0))
        return true;
    audio.playback = Playback::Stopped;
    return false;
}
void CtrAudio::PauseMusic(bool pause)
{
    if (!Ready())
        return;
    Guard guard;
    if (!Playing() || Paused() == pause)
        return;
    audio.playback = pause ? Playback::Paused : Playback::Playing;
    ndspChnSetPaused(0, pause);
    ndspChnSetPaused(1, pause);
}
bool CtrAudio::MusicPaused()
{
    if (!Ready())
        return false;
    Guard guard;
    return Playing() && Paused();
}
void CtrAudio::StopMusic()
{
    if (Ready())
    {
        Guard guard;
        StopLocked();
    }
}
bool CtrAudio::MusicPosition(float &seconds, float &duration)
{
    if (!Ready())
        return false;
    Guard guard;
    if (!Playing() || !audio.rate)
        return false;
    for (const auto &slot : audio.slots)
        if (slot.wave[0].status == NDSP_WBUF_PLAYING)
        {
            audio.lastPosition = audio.blockStarts[slot.block] + ndspChnGetSamplePos(0);
            break;
        }
    seconds = float(audio.lastPosition) / audio.rate;
    duration = float(audio.totalSamples) / audio.rate;
    return true;
}
void CtrAudio::SeekMusic(float fraction)
{
    if (!Ready())
        return;
    Guard guard;
    if (!Playing() || audio.blocks.empty())
        return;
    const u32 target = u32(std::clamp(fraction, 0.f, 1.f) * float(audio.totalSamples - 1));
    const u32 block =
        u32(std::upper_bound(audio.blockStarts.begin(), audio.blockStarts.end(), target) - audio.blockStarts.begin()) -
        1;
    audio.streamActive.store(false, std::memory_order_release);
    ClearChannelsLocked();
    if (!StartLocked(block))
        StopLocked();
}
void CtrAudio::FadeMusic(float seconds)
{
    if (!Ready())
        return;
    Guard guard;
    if (seconds <= 0)
        StopLocked();
    else
    {
        audio.fadeStart = osGetTime();
        audio.fadeDuration = u64(seconds * 1000);
        audio.fadeActive = true;
        LightEvent_Signal(&audio.streamEvent);
    }
}
bool CtrAudio::LoadEffect(int id, const char *path, float gain)
{
    auto filename = Path(path, ".pcm");
    const auto slash = filename.find_last_of('/');
    filename = TH06_ASSET_ROOT "variants/sound-" + std::string(CtrSettings::SoundPackName()) + "/audio/" +
               filename.substr(slash + 1);
    if (!Ready())
        return false;
    if (CtrSfx::Load(id, filename.c_str(), gain))
        return true;
    if (CtrSettings::SoundPack() != 0 && CtrSfx::Load(id, Path(path, ".pcm").c_str(), gain))
        return true;
    TouhouCtr::Log::Error("NDSP: failed to load SFX %d: %s; linear free %lu KiB", id, filename.c_str(),
                          static_cast<unsigned long>(linearSpaceFree() / 1024));
    return false;
}
void CtrAudio::PlayEffect(int id)
{
    if (Ready())
        CtrSfx::Request(id);
}
void CtrAudio::UpdateEffects()
{
    if (!Ready())
        return;
    const int bgm = CtrSettings::BgmVolume();
    if (audio.musicVolume.exchange(bgm, std::memory_order_relaxed) != bgm && audio.streamActive)
        LightEvent_Signal(&audio.streamEvent);
    CtrSfx::SetVolume(CtrSettings::SfxVolume());
    static u32 reportedDrops = 0;
    const u32 drops = ndspGetDroppedFrames();
    if (drops - reportedDrops >= 60)
    {
        TouhouCtr::Log::Audio("NDSP: dropped audio frames %lu", static_cast<unsigned long>(drops));
        reportedDrops = drops;
    }
}
