#pragma once
#include <cstdint>

namespace CtrSfxMixer
{
// Split the output range equally so simultaneous full-scale peaks fit.
constexpr float ChannelGain = 0.5f;
constexpr unsigned SampleRate = 44100, EffectCount = 32;
void SetEffect(unsigned id, const int16_t *pcm, unsigned frames, unsigned channels, float gain);
void ResetVoices();
void Clear();
void Trigger(uint32_t mask);
void Render(int16_t *stereo, unsigned frames, int volume);
}
