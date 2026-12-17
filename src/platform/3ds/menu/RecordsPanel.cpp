#include "platform/3ds/menu/MenuCoordinates.hpp"
#include "platform/3ds/menu/RecordsPanel.hpp"
#include "platform/3ds/menu/RecordHeadings.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/menu/MenuCaption.hpp"
#include "platform/3ds/system/ContentAssets.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "core/GameWindow.hpp"
#include "../../../../assets/records_labels.hpp"
#include <cstdio>
#include <cstring>
#include <cmath>

namespace
{
using HeadingId = CtrRecordHeadings::Id;
CtrAssets::PackedTexture atlas;
bool atlasEnglish = false;
struct Shown
{
    bool on = false;
    CtrRecordsPanel::View view;
};
Shown boardShown, spellShown;
bool controlsShown = false, titleShown = false;
float titleY = 0;
CtrRecordsPanel::Board board;

constexpr float LabelScale = CtrMenuCoordinates::ScreenPerLayer;
// Distance from a lower-screen label's top to the middle of its letters, in layer pixels.
constexpr float InkCenter = 25.5f;
constexpr unsigned Dimmed = 135;

const CtrRecordsAssets::Label *Find(CtrRecordsAssets::Id name)
{
    return &CtrRecordsAssets::labels[static_cast<unsigned>(name)];
}
int Width(const CtrRecordsAssets::Label &label)
{
    return atlasEnglish ? label.english_w : label.japanese_w;
}
float LabelLayerWidth(CtrRecordsAssets::Id name)
{
    const auto *label = Find(name);
    return Width(*label) * 2;
}

bool Ready()
{
    if (atlas.ready && atlasEnglish == CtrSettings::English())
        return true;
    atlasEnglish = CtrSettings::English();
    return atlas.Load(CtrContent::Path("ui", "records-atlas.bin").c_str());
}

void Label(CtrRecordsAssets::Id name, float x, float y, unsigned alpha = 255, float scale = LabelScale,
           unsigned tint = 0xffffff)
{
    const auto *label = Find(name);
    scale *= 2;
    const int width = Width(*label);
    const float w = atlas.gpu.width, h = atlas.gpu.height;
    Tex3DS_SubTexture sub{u16(width),       u16(label->h),          label->x / w,
                          1 - label->y / h, (label->x + width) / w, 1 - (label->y + label->h) / h};
    CtrNative::DrawImage({&atlas.gpu, &sub}, std::round(x), std::round(y),
                         TouhouCtr::Rgba((tint >> 16) & 255, (tint >> 8) & 255, tint & 255, alpha), scale, scale);
}
void DrawCenteredInLayer(CtrRecordsAssets::Id name, float cx, float cy, bool selected, float opacity)
{
    Label(name, (cx - LabelLayerWidth(name) / 2) * LabelScale, (cy - InkCenter) * LabelScale,
          unsigned((selected ? 255 : Dimmed) * opacity));
}
void DrawCaptionCell(CtrRecordsAssets::Id name, float x, float y, bool active, unsigned alpha)
{
    const auto *label = Find(name);
    const float w = atlas.gpu.width, h = atlas.gpu.height;
    Tex3DS_SubTexture sub{
        u16(Width(*label)),           u16(label->h), label->x / w, 1 - label->y / h, (label->x + Width(*label)) / w,
        1 - (label->y + label->h) / h};
    CtrMenuCaption::Draw({&atlas.gpu, &sub}, x, y, label->inkCenterY, active, alpha);
}
void Line(float x0, float y, float x1, unsigned color)
{
    CtrNative::ScreenBatch::Solid(x0, y, 0, x1 - x0, 1, color);
}

void DifficultyEdges(float *left, float *width)
{
    float total = 0;
    for (int i = 0; i < 5; i++)
    {
        const auto name = CtrRecordsAssets::DifficultyIds[i];
        total += width[i] = LabelLayerWidth(name);
    }
    const float gap = (CtrRecordsPanel::Right - CtrRecordsPanel::Left - total) / 4;
    float x = CtrRecordsPanel::Left;
    for (int i = 0; i < 5; i++)
    {
        left[i] = x;
        x += width[i] + gap;
    }
}
} // namespace

CtrRecordsPanel::Board &CtrRecordsPanel::Current()
{
    return board;
}
void CtrRecordsPanel::Show(bool controls, View view)
{
    boardShown = {true, view};
    controlsShown = controls;
    CtrPresentation::ShowListBox(24 + view.slide, TableTop - 34, 424 + view.slide, TableTop + 10 * TableSpacing + 6,
                                 false, false, view.opacity);
}
void CtrRecordsPanel::ShowSpellCards(View view)
{
    spellShown = {true, view};
}
void CtrRecordsPanel::ShowTitle(float y)
{
    titleShown = CtrRecordHeadings::Prepare();
    titleY = y;
}
void CtrRecordsPanel::Clear()
{
    boardShown.on = spellShown.on = titleShown = false;
}
void CtrRecordsPanel::Release()
{
    atlas.Clear();
}
bool CtrRecordsPanel::PrepareLabels()
{
    return Ready();
}
float CtrRecordsPanel::LabelWidth(CtrRecordsAssets::Id name)
{
    return LabelLayerWidth(name);
}
void CtrRecordsPanel::DrawLabel(CtrRecordsAssets::Id name, float x, float y, unsigned alpha, float scale, unsigned tint)
{
    Label(name, x, y, alpha, scale, tint);
}

namespace
{
constexpr float HeaderX = 40 + CtrRecordsPanel::RankX / 2, HeaderY = 40;
// The 24px heading sits below the Records subtitle and above the list box.
constexpr float SpellHeaderY = 33;
constexpr float HeaderScale = LabelScale;
unsigned Rule(float opacity)
{
    return TouhouCtr::Rgba(120, 60, 60, unsigned(255 * opacity));
}
void Move(const CtrRecordsPanel::View &view, bool lower)
{
    CtrNative::ScreenBatch::Translate();
    CtrNative::ScreenBatch::Translate((lower ? view.LowerSlide() : view.slide) * LabelScale, 0);
}

void DrawSpellCards(C3D_RenderTarget *top, C3D_RenderTarget *bottom, CtrRecordsPanel::View view)
{
    using namespace CtrRecordsPanel;
    const float opacity = view.opacity;
    CtrNative::ScreenBatch::Begin(top);
    Move(view, false);
    Label(CtrRecordsAssets::Id::SmallSpellcards, HeaderX, SpellHeaderY, unsigned(255 * opacity), HeaderScale);
    CtrNative::ScreenBatch::Begin(bottom);
    Move(view, true);
    // The caption "SPELL CARD No.00" is 16 characters.
    Line((Left + 14 * 16 * CaptionScale + 12) * LabelScale, (SectionTop(0) + Caption / 2) * LabelScale,
         Right * LabelScale, Rule(opacity));
}

void DrawBoard(C3D_RenderTarget *top, C3D_RenderTarget *bottom, CtrRecordsPanel::View view)
{
    using namespace CtrRecordsPanel;
    const float opacity = view.opacity;
    CtrNative::ScreenBatch::Begin(top);
    Move(view, false);
    const unsigned alpha = unsigned(255 * opacity);
    auto name = CtrRecordsAssets::DifficultyIds[board.difficulty];
    Label(name, HeaderX, HeaderY, alpha, LabelScale);
    const float difficultyWidth = LabelLayerWidth(name);
    name = CtrRecordsAssets::HeaderIds[board.character * 2 + board.shot];
    Label(name, HeaderX + (difficultyWidth + 20) * LabelScale, HeaderY, alpha, LabelScale);
    Line(40 + RankX / 2, (TableTop - 6) / 2, 40 + 412 / 2.f, TouhouCtr::Rgba(255, 192, 192, unsigned(110 * opacity)));
    if (!controlsShown)
        return;

    CtrNative::ScreenBatch::Begin(bottom);
    Move(view, true);
    const unsigned rule = Rule(opacity);
    static constexpr CtrRecordsAssets::Id captionLabels[] = {CtrRecordsAssets::Id::CaptionDifficulty,
                                                             CtrRecordsAssets::Id::CaptionCharacter,
                                                             CtrRecordsAssets::Id::CaptionShot};
    for (int row = 0; row < 3; row++)
    {
        DrawCaptionCell(captionLabels[row], Left * LabelScale, SectionTop(row) * LabelScale, row == board.focus,
                        unsigned(255 * opacity));
        CtrMenuCaption::Rule(Left * LabelScale, SectionTop(row) * LabelScale,
                             LabelLayerWidth(captionLabels[row]) * LabelScale, Right * LabelScale,
                             unsigned(255 * opacity));
    }
    Line(Left * LabelScale, Divider * LabelScale, Right * LabelScale, rule);

    float left[5], width[5];
    DifficultyEdges(left, width);
    for (int i = 0; i < 5; i++)
    {
        name = CtrRecordsAssets::DifficultyIds[i];
        DrawCenteredInLayer(name, left[i] + width[i] / 2, RowCenter(DifficultyRow), i == board.difficulty, opacity);
    }
    const float half = (Right - Left) / 2;
    for (int i = 0; i < 2; i++)
    {
        name = CtrRecordsAssets::CharacterIds[i];
        DrawCenteredInLayer(name, Left + half * (i + .5f), RowCenter(CharacterRow), i == board.character, opacity);
        name = CtrRecordsAssets::ShotIds[board.character * 2 + i];
        DrawCenteredInLayer(name, Left + half * (i + .5f), RowCenter(ShotRow), i == board.shot, opacity);
    }
    const bool buttons = board.focus == ButtonRow;
    DrawCenteredInLayer(CtrRecordsAssets::Id::Spellcards, Left + half * .5f, ButtonCenter,
                        !buttons || board.button == SpellCardsButton, opacity);
    DrawCenteredInLayer(CtrRecordsAssets::Id::Quit, Left + half * 1.5f, ButtonCenter,
                        !buttons || board.button == QuitButton, opacity);
}
} // namespace

void CtrRecordsPanel::Draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom)
{
    if ((!boardShown.on && !spellShown.on && !titleShown) || !Ready())
        return;
    if (titleShown)
    {
        CtrNative::ScreenBatch::Translate();
        CtrNative::ScreenBatch::Begin(top);
        CtrRecordHeadings::Draw(HeadingId::Records, 52, titleY + 4, 0xffffffff, 300);
        CtrRecordHeadings::Draw(HeadingId::Subtitle, 65, titleY + 19, 0xffffffff, 280);
    }
    if (boardShown.on)
        DrawBoard(top, bottom, boardShown.view);
    if (spellShown.on)
        DrawSpellCards(top, bottom, spellShown.view);
    CtrNative::ScreenBatch::Translate();
}

CtrRecordsPanel::Hit CtrRecordsPanel::Touch(int x, int y)
{
    const float layerX = CtrMenuCoordinates::ToLayer(x), layerY = CtrMenuCoordinates::ToLayer(y);
    Hit hit;
    if (layerY >= Divider)
    {
        hit.row = ButtonRow;
        hit.index = layerX < 320 ? SpellCardsButton : QuitButton;
        return hit;
    }
    for (int row = 0; row < 3; row++)
    {
        if (layerY < SectionTop(row) || layerY >= SectionTop(row) + Section)
            continue;
        hit.row = row;
        if (row == DifficultyRow)
        {
            // Tap cells extend halfway into adjacent gaps.
            float left[5], width[5];
            DifficultyEdges(left, width);
            hit.index = 0;
            for (int i = 1; i < 5; i++)
                if (layerX >= (left[i - 1] + width[i - 1] + left[i]) / 2)
                    hit.index = i;
        }
        else
            hit.index = layerX < 320 ? 0 : 1;
        return hit;
    }
    return hit;
}
