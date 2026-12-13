#include "platform/3ds/rendering/SceneComposition.hpp"
#include "platform/3ds/rendering/SceneResolution.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/ReplayPanel.hpp"
#include "platform/3ds/menu/RecordsPanel.hpp"
#include "platform/3ds/menu/RecordsFlow.hpp"
#include "platform/3ds/menu/SelectionLayout.hpp"
#include "platform/3ds/gameplay/GameDecorations.hpp"
#include "platform/3ds/gameplay/GameplayHud.hpp"
#include "platform/3ds/gameplay/PauseMenu.hpp"
#include "platform/3ds/gameplay/PracticeReturn.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/rendering/MenuLayer.hpp"
#include "platform/3ds/menu/MenuCanvas.hpp"
#include "platform/3ds/menu/MusicControls.hpp"
#include "platform/3ds/menu/SelectionArt.hpp"
#include "platform/3ds/gameplay/OriginalBars.hpp"
#include "platform/3ds/gameplay/OriginalFrame.hpp"
namespace
{
void NativeBlend(bool premultiplied = false)
{
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, premultiplied ? GPU_ONE : GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
}
// The world layer holds the playfield at OG scale; the UI layer holds the whole PC frame at 640x480.
void DrawOriginalFrame(C3D_Tex &scene, C3D_RenderTarget *top)
{
    const auto field = CtrSceneResolution::Playfield(CtrLayout::OriginalScale);
    Tex3DS_SubTexture world{u16(field.width),
                            u16(field.height),
                            field.left / 1024.f,
                            (field.bottom + field.height) / 512.f,
                            (field.left + field.width) / 1024.f,
                            field.bottom / 512.f};
    CtrOriginalFrame::Draw(top);
    C2D_DrawImageAt({&scene, &world}, CtrLayout::Left(), CtrLayout::Offset(), 0);
    constexpr float uiLeft = CtrSceneResolution::UiLeft;
    Tex3DS_SubTexture ui{640, 480, uiLeft / 1024, 480.f / 512, (uiLeft + 640) / 1024, 0};
    C2D_Flush();
    NativeBlend(true);
    C2D_DrawImageAt({&scene, &ui}, CtrLayout::OriginalFrameLeft, 0, 0, nullptr, CtrLayout::OriginalScale,
                    CtrLayout::OriginalScale);
    C2D_Flush();
    NativeBlend();
    CtrOriginalBars::Draw(top);
}
} // namespace
void CtrSceneComposition::Draw(C3D_Tex &scene, CtrMenuLayer &menuLayer, C3D_RenderTarget *top, C3D_RenderTarget *bottom,
                               bool gameplayLayout)
{
    CtrPresentation::BeginPresentationFrame();
    CtrReplayPanel::BeginPresentationFrame();
    C2D_Prepare();
    C2D_ViewReset();
    NativeBlend();
    C2D_TargetClear(top, 0xff000000);
    C2D_TargetClear(bottom, 0xff000000);
    CtrPresentation::DrawBackground(top, bottom, gameplayLayout);
    if (!gameplayLayout)
    {
        CtrReplayPanel::DrawBackground(top);
        CtrPresentation::DrawListBox(top);
    }
    if (gameplayLayout && CtrLayout::Original())
        DrawOriginalFrame(scene, top);
    else if (gameplayLayout)
    {
        const bool native = CtrLayout::Single();
        const float offset = CtrLayout::Offset(), scale = native ? 1.f : CtrLayout::Scale();
        const auto source = CtrSceneResolution::Playfield(native ? CtrLayout::WorldScale() : 1.f);
        CtrDecorations::DrawPortrait(top);
        Tex3DS_SubTexture sub{u16(source.width),
                              u16(source.height),
                              source.left / 1024.f,
                              (source.bottom + source.height) / 512.f,
                              (source.left + source.width) / 1024.f,
                              source.bottom / 512.f};
        C2D_Image image{&scene, &sub};
        C2D_SceneBegin(top);
        const float left = native ? float((400 - source.width) / 2) : CtrLayout::Left();
        C2D_DrawImageAt(image, left, offset, 0, nullptr, scale, scale);
        if (native)
        {
            const float uiLeft = CtrSceneResolution::UiLeft;
            Tex3DS_SubTexture ui{384, 448, (uiLeft + 32) / 1024, 464.f / 512, (uiLeft + 416) / 1024, 16.f / 512};
            C2D_Flush();
            NativeBlend(true);
            C2D_DrawImageAt({&scene, &ui}, CtrLayout::Left(), 0, 0, nullptr, CtrLayout::Scale(), CtrLayout::Scale());
            C2D_Flush();
            NativeBlend();
        }
        if (!CtrLayout::Single())
        {
            C2D_SceneBegin(bottom);
            C2D_DrawImageAt(image, CtrLayout::Left(false), offset - 240, 0, nullptr, scale, scale);
        }
    }
    else
    {
        const u16 width = CtrMenuCanvas::FullWidth() ? CtrMenuCanvas::Width : 640;
        Tex3DS_SubTexture sub{width, 480, 0, 480.0f / 512, float(width) / 1024, 0};
        C2D_Image image{&scene, &sub};
        // The menu target has premultiplied RGB. Apply its alpha once.
        C2D_Flush();
        NativeBlend(true);
        C2D_SceneBegin(top);
        C2D_DrawImageAt(image, CtrMenuCanvas::ScreenLeft(), 0, 0, nullptr, 0.5f, 0.5f);
        C2D_Flush();
        NativeBlend();
    }
    if (gameplayLayout)
    {
        CtrDecorations::DrawHitbox(top, bottom);
        CtrHud::Draw(scene, top, bottom);
        CtrPause::Draw(top, bottom);
        CtrPracticeReturn::Draw(top, bottom);
    }
    else
    {
        CtrSelection::DrawBottomPortraits(bottom);
        C2D_Flush();
        NativeBlend(true);
        menuLayer.Draw(bottom);
        C2D_Flush();
        NativeBlend();
        CtrPresentation::DrawMenu(bottom);
        CtrMusicControls::DrawNative(bottom);
        CtrRecordsPanel::Draw(top, bottom);
        CtrReplayPanel::Draw(top, bottom);
        CtrSelection::DrawTop(top);
        CtrPresentation::DrawContentFade(top, bottom);
        CtrHud::DrawMenuFps(top);
    }
    CtrPresentation::DrawOverlays(top, bottom);
    CtrPracticeReturn::DrawTransition(top, bottom);
    CtrRecordsFlow::EndPresentationFrame();
    CtrPresentation::EndPresentationFrame();
    CtrReplayPanel::EndPresentationFrame();
}

void CtrSceneComposition::AfterSubmit(bool gameplay)
{
    if (gameplay)
        CtrPresentation::ReleaseMenuAssets();
}
