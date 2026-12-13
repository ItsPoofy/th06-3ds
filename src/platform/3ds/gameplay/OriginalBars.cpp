#include "platform/3ds/gameplay/OriginalBars.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/system/ContentAssets.hpp"
#include "gameplay/GameManager.hpp"
#include <algorithm>
namespace
{
// Sheet layout written by tools/prepare_original_bars.py.
constexpr int BarWidth = 40, BarHeight = 240;
constexpr int LabelLeft = 2 * BarWidth, LabelWidth = 16, LabelHeight = 96;
constexpr int LabelsPerRow = (256 - LabelLeft) / LabelWidth;
constexpr int StageLabels = 7, DifficultyLabels = 5;
// Label strips sit 12 pixels into the right bar, centring them on its banner.
constexpr float LabelOffset = 12;
constexpr float StageLabelTop = 20, DifficultyLabelTop = 124;
static_assert(CtrLayout::OriginalBarWidth == BarWidth);

CtrAssets::PackedTexture sheet;

Tex3DS_SubTexture Region(int x, int y, int width, int height)
{
    const float textureWidth = sheet.gpu.width, textureHeight = sheet.gpu.height;
    return {u16(width), u16(height), x / textureWidth, 1 - y / textureHeight, (x + width) / textureWidth,
            1 - (y + height) / textureHeight};
}
void DrawRegion(const Tex3DS_SubTexture &region, float x, float y)
{
    CtrNative::DrawImage({&sheet.gpu, &region}, x, y);
}
void DrawLabel(int index, float x, float y)
{
    const int row = index / LabelsPerRow, column = index % LabelsPerRow;
    DrawRegion(Region(LabelLeft + column * LabelWidth, row * LabelHeight, LabelWidth, LabelHeight), x, y);
}
} // namespace
bool CtrOriginalBars::Load()
{
    return sheet.Load(CtrContent::Path("ui", "original-bars.bin").c_str());
}
void CtrOriginalBars::Shutdown()
{
    sheet.Clear();
}
void CtrOriginalBars::Draw(C3D_RenderTarget *top)
{
    if (!sheet.ready)
        return;
    C2D_SceneBegin(top);
    constexpr float rightBar = 400 - BarWidth;
    DrawRegion(Region(0, 0, BarWidth, BarHeight), 0, 0);
    DrawRegion(Region(BarWidth, 0, BarWidth, BarHeight), rightBar, 0);
    const float labelX = rightBar + LabelOffset;
    const int stage = std::clamp(int(g_GameManager.currentStage), 1, StageLabels) - 1;
    const int difficulty = std::clamp(int(g_GameManager.difficulty), 0, DifficultyLabels - 1);
    DrawLabel(stage, labelX, StageLabelTop);
    DrawLabel(StageLabels + difficulty, labelX, DifficultyLabelTop);
}
