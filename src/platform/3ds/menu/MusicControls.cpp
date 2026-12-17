#include "platform/3ds/menu/MusicControls.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "platform/3ds/audio/NdspAudio.hpp"
#include "platform/3ds/menu/MenuTypeface.hpp"
#include "../../../../assets/ui-font/text_styles.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{
// Positions are menu-layer coordinates (640x480), shown at half size on the
// lower screen. ASCII glyphs advance 14 pixels at scale 1.
constexpr float GlyphAdvance = 14;
constexpr float LayerScale = 2;

constexpr float BarScale = 1.25f, BarY = 344;
constexpr int TimeChars = 6, BarCells = 20;
constexpr float BarLeft = (640 - (2 * TimeChars + BarCells) * GlyphAdvance * BarScale) / 2;
constexpr float BarCellsLeft = BarLeft + TimeChars * GlyphAdvance * BarScale;
constexpr float BarCellsRight = BarCellsLeft + BarCells * GlyphAdvance * BarScale;
constexpr float BarTouchTop = 320, BarTouchBottom = 380;

constexpr float ButtonY = 412, ButtonTouchTop = 390;
constexpr float ButtonCenters[] = {120, 320, 520};
constexpr CtrMusicControls::Action Buttons[] = {CtrMusicControls::Action::Previous, CtrMusicControls::Action::PlayPause,
                                                CtrMusicControls::Action::Next};

constexpr unsigned NormalColor = 0xe0c0c0c0, ActiveColor = 0xffffffff, PressedColor = 0xffff6060;
constexpr int HighlightFrames = 8;
CtrMusicControls::Action highlighted = CtrMusicControls::Action::None;
int highlightFrames = 0;

bool shown = false;
bool playingSnapshot = false, pausedSnapshot = false;
float secondsSnapshot = 0, durationSnapshot = 0;
unsigned buttonColors[3]{};
void Text(const char *text, float x, float y, unsigned color, bool centered = false)
{
    const unsigned alpha = unsigned((color >> 24) * CtrPresentation::SceneOpacity() / 255);
    CtrMenuTypeface::Draw(text, x, y, CtrUiTextStyles::ReplayBody, TouhouCtr::Rgba(color >> 16, color >> 8, color, alpha),
                          300, centered);
}

void DrawGauge()
{
    const auto &sprite = g_AnmManager->sprites[0x7f - 0x15];
    auto *texture =
        static_cast<CtrRenderer *>(g_GfxBackend)->TextureImage(g_AnmManager->textures[sprite.sourceFileIndex].handle);
    if (!texture)
        return;
    const float left = BarCellsLeft / LayerScale;
    const float right = BarCellsRight / LayerScale;
    const float fraction =
        playingSnapshot && durationSnapshot > 0 ? std::clamp(secondsSnapshot / durationSnapshot, 0.f, 1.f) : 0;
    const float boundary = std::round(left + (right - left) * fraction);
    const unsigned color = TouhouCtr::Rgba(255, 255, 255, CtrPresentation::SceneOpacity());
    auto segment = [&](int sourceX, float x, float width) {
        if (width <= 0)
            return;
        Tex3DS_SubTexture sub{12,
                              16,
                              (sourceX + 2) / float(texture->width),
                              1 - 128.f / texture->height,
                              (sourceX + 14) / float(texture->width),
                              1 - 144.f / texture->height};
        CtrNative::DrawImage({texture, &sub}, x, 173, color, width / 12, .5f);
    };
    segment(16, left, boundary - left);
    segment(0, boundary, right - boundary);
}
}

void CtrMusicControls::Draw()
{
    shown = true;
    playingSnapshot = CtrAudio::MusicPosition(secondsSnapshot, durationSnapshot);
    pausedSnapshot = CtrAudio::MusicPaused();
    for (int i = 0; i < 3; i++)
    {
        const bool pressed = highlightFrames > 0 && highlighted == Buttons[i];
        buttonColors[i] = pressed ? PressedColor : Buttons[i] == Action::PlayPause ? ActiveColor : NormalColor;
    }
    if (highlightFrames > 0)
        highlightFrames--;
}
void CtrMusicControls::DrawNative(C3D_RenderTarget *bottom)
{
    if (!shown)
        return;
    shown = false;
    if (!CtrMenuTypeface::Initialize())
        return;
    CtrNative::ScreenBatch::Begin(bottom);
    CtrNative::ScreenBatch::Translate();
    DrawGauge();
    char elapsed[TimeChars] = "--:--", total[TimeChars] = "--:--";
    if (playingSnapshot)
    {
        std::snprintf(elapsed, sizeof(elapsed), "%02d:%02d", int(secondsSnapshot) / 60, int(secondsSnapshot) % 60);
        std::snprintf(total, sizeof(total), "%02d:%02d", int(durationSnapshot) / 60, int(durationSnapshot) % 60);
    }
    Text(elapsed, BarLeft / LayerScale, BarY / LayerScale, NormalColor);
    Text(total, (BarCellsRight + GlyphAdvance * BarScale) / LayerScale, BarY / LayerScale, NormalColor);
    const char *labels[] = {"<< PREV", playingSnapshot && !pausedSnapshot ? "PAUSE" : "PLAY", "NEXT >>"};
    for (int i = 0; i < 3; i++)
        Text(labels[i], ButtonCenters[i] / LayerScale, ButtonY / LayerScale, buttonColors[i], true);
}

CtrMusicControls::Action CtrMusicControls::Hit(int x, int y, float &fraction)
{
    const float layerX = x * LayerScale, layerY = y * LayerScale;
    if (layerY >= BarTouchTop && layerY < BarTouchBottom && layerX >= BarCellsLeft && layerX < BarCellsRight)
    {
        fraction = (layerX - BarCellsLeft) / (BarCellsRight - BarCellsLeft);
        return Action::Seek;
    }
    if (layerY < ButtonTouchTop)
        return Action::None;
    // Each button owns a third of the lower screen's width.
    highlighted = Buttons[std::clamp(int(layerX * 3 / 640), 0, 2)];
    highlightFrames = HighlightFrames;
    return highlighted;
}
