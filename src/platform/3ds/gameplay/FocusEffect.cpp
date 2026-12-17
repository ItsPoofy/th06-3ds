#include "platform/3ds/gameplay/FocusEffect.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "gameplay/Player.hpp"
#include "gameplay/Gui.hpp"
#include "core/Supervisor.hpp"
#include <algorithm>
#include <cmath>
namespace
{
CtrAssets::PackedTexture ring, dot;
constexpr float Pi = 3.1415927f;
// New Classic front.anm scripts 33/34, after their opening animation.
constexpr float RingVelocity[] = {-0.0423598811f, 0.0323598795f};
float frames = 0;
float opacity = 0;
float veil = 1;
bool Available()
{
    return CtrSettings::Enabled(CtrSettings::Toggle::Hitbox) && (!g_Gui.impl || !g_Gui.impl->finishedStage) &&
           (g_Player.playerState == PLAYER_STATE_ALIVE || g_Player.playerState == PLAYER_STATE_INVULNERABLE);
}
}
void CtrFocusEffect::BeginStage()
{
    opacity = 0;
    frames = 0;
    veil = 1;
    if (!ring.ready)
        ring.Load(TH06_ASSET_ROOT "ui/focus-th20.bin");
    if (!dot.ready)
        dot.Load(TH06_ASSET_ROOT "ui/focus-dot.bin");
}
void CtrFocusEffect::Update()
{
    if (!Available())
    {
        opacity = 0;
        frames = 0;
        return;
    }
    // Reverse from the current opacity when focus changes mid-fade.
    const float elapsed = g_Supervisor.FramerateMultiplier();
    opacity = std::clamp(opacity + (g_Player.isFocus ? elapsed : -elapsed) / 10.f, 0.f, 1.f);
    if (opacity > 0)
        frames += elapsed;
    else
        frames = 0;
}
void CtrFocusEffect::Veil(unsigned color)
{
    veil *= (255 - (color >> 24)) / 255.f;
}
void CtrFocusEffect::Draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom)
{
    const float shown = veil;
    veil = 1;
    if (!ring.ready || !Available() || opacity <= 0 || shown <= 0)
        return;
    const float fieldScale = CtrLayout::Scale();
    const float x = g_Player.positionCenter.x * fieldScale,
                y = g_Player.positionCenter.y * fieldScale + CtrLayout::Offset();
    const float angles[] = {std::fmod(frames * RingVelocity[0], 2 * Pi), std::fmod(frames * RingVelocity[1], 2 * Pi)};
    const u8 alpha = u8(255 * shown * opacity * opacity * (3 - 2 * opacity));
    auto draw = [&](C3D_RenderTarget *target, bool upper) {
        const float fieldTop = CtrLayout::Offset() - (upper ? 0 : 240);
        const float clipTop = std::max(0.f, fieldTop);
        const float clipBottom = std::min(240.f, fieldTop + 448 * fieldScale);
        if (clipTop >= clipBottom)
            return;
        CtrNative::ScreenBatch::Begin(target);
        const float screenWidth = upper ? 400.f : 320.f, fieldLeft = CtrLayout::Left(upper);
        // The tilted projection maps native (x,y) to (240-y,width-x).
        // Clip the seal to the playfield on both physical screens.
        C3D_SetScissor(GPU_SCISSOR_NORMAL, unsigned(std::floor(240 - clipBottom)),
                       unsigned(std::floor(screenWidth - fieldLeft - 384 * fieldScale)),
                       unsigned(std::ceil(240 - clipTop)), unsigned(std::ceil(screenWidth - fieldLeft)));
        const float cx = CtrLayout::Left(upper) + x, cy = y - (upper ? 0 : 240);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_ONE, GPU_ONE);
        for (float angle : angles)
            CtrNative::ScreenBatch::Centered({&ring.gpu, &ring.sub}, cx, cy, angle, fieldScale, alpha);
        CtrNative::ScreenBatch::Flush();
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                       GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
        if (dot.ready)
            CtrNative::ScreenBatch::Centered({&dot.gpu, &dot.sub}, cx, cy, 0, fieldScale, alpha);
        CtrNative::ScreenBatch::Flush();
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    };
    draw(top, true);
    if (CtrLayout::Split())
        draw(bottom, false);
}
void CtrFocusEffect::Shutdown()
{
    ring.Clear();
    dot.Clear();
}
