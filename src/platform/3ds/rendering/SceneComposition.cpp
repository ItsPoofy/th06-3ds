#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/rendering/SceneComposition.hpp"
#include "platform/3ds/rendering/SceneResolution.hpp"
#include "platform/3ds/diagnostics/Diagnostics.hpp"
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
#include <touhou_ctr/FrameLifecycle.hpp>
#include <touhou_ctr/ScreenBatch.hpp>
namespace
{
void ClearTarget(C3D_RenderTarget *target, u32 color)
{
    CtrNative::ScreenBatch::Flush();
    TouhouCtr::ClearTarget(target, color);
    TouhouCtr::Profiler::NoteGpuEntries(TouhouCtr::Profiler::ComposePass);
}
void NativeBlend(bool premultiplied = false)
{
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, premultiplied ? GPU_ONE : GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
}
// The world layer holds the playfield at OG scale; the UI layer holds the whole PC frame at 640x480.
void DrawOriginalFrame(C3D_Tex &scene, C3D_RenderTarget *top, bool uiLayer)
{
    const auto field = CtrSceneResolution::Playfield(CtrLayout::OriginalScale);
    Tex3DS_SubTexture world{u16(field.width),
                            u16(field.height),
                            field.left / 1024.f,
                            (field.bottom + field.height) / 512.f,
                            (field.left + field.width) / 1024.f,
                            field.bottom / 512.f};
    CtrNative::ScreenBatch::Begin(top);
    CtrNative::ScreenBatch::WorldImage(true);
    CtrNative::ScreenBatch::Blit({&scene, &world}, CtrLayout::Left(), CtrLayout::Offset());
    CtrNative::ScreenBatch::WorldImage(false);
    if (uiLayer)
    {
        constexpr float uiLeft = CtrSceneResolution::UiLeft;
        Tex3DS_SubTexture ui{640, 480, uiLeft / 1024, 480.f / 512, (uiLeft + 640) / 1024, 0};
        CtrNative::ScreenBatch::Flush();
        NativeBlend(true);
        CtrNative::ScreenBatch::Blit({&scene, &ui}, CtrLayout::OriginalFrameLeft, 0, {}, CtrLayout::OriginalScale, CtrLayout::OriginalScale);
        CtrNative::ScreenBatch::Flush();
        NativeBlend();
    }
    CtrOriginalBars::Draw();
}
} // namespace
void CtrSceneComposition::Draw(C3D_Tex &scene, CtrMenuLayer &menuLayer, C3D_RenderTarget *top, C3D_RenderTarget *bottom,
                               bool gameplayLayout, bool uiLayer)
{
    CtrPresentation::BeginPresentationFrame();
    CtrReplayPanel::BeginPresentationFrame();
    {
        TouhouCtr::Profiler::SectionScope timing(CtrDiagnostics::Section::ComposeBackground);
        CtrNative::ScreenBatch::Translate();
        NativeBlend();
        ClearTarget(top, 0xff000000);
        TouhouCtr::stereo.ClearTop(0x000000ff);
        ClearTarget(bottom, 0xff000000);
        CtrPresentation::DrawBackground(top, bottom, gameplayLayout);
        if (!gameplayLayout)
        {
            CtrReplayPanel::DrawBackground(top);
            CtrPresentation::DrawListBox(top);
        }
    }
    TouhouCtr::Profiler::SectionScope sceneTiming(CtrDiagnostics::Section::ComposeScene);
    if (gameplayLayout && CtrLayout::Original())
        DrawOriginalFrame(scene, top, uiLayer);
    else if (gameplayLayout)
    {
        const bool native = CtrLayout::Single();
        const float offset = CtrLayout::Offset(), scale = native ? 1.f : CtrLayout::Scale();
        const auto source = CtrSceneResolution::Playfield(native ? CtrLayout::WorldScale() : 1.f);
        CtrNative::ScreenBatch::Begin(top);
        CtrDecorations::DrawPortrait();
        CtrNative::ScreenBatch::Flush();
        Tex3DS_SubTexture sub{u16(source.width),
                              u16(source.height),
                              source.left / 1024.f,
                              (source.bottom + source.height) / 512.f,
                              (source.left + source.width) / 1024.f,
                              source.bottom / 512.f};
        TouhouCtr::ScreenImage image{&scene, &sub};
        const float left = native ? float((400 - source.width) / 2) : CtrLayout::Left();
        CtrNative::ScreenBatch::WorldImage(true);
        CtrNative::ScreenBatch::Blit(image, left, offset, {}, scale, scale);
        CtrNative::ScreenBatch::WorldImage(false);
        if (native && uiLayer)
        {
            const float uiLeft = CtrSceneResolution::UiLeft;
            Tex3DS_SubTexture ui{384, 448, (uiLeft + 32) / 1024, 464.f / 512, (uiLeft + 416) / 1024, 16.f / 512};
            CtrNative::ScreenBatch::Flush();
            NativeBlend(true);
            CtrNative::ScreenBatch::Blit({&scene, &ui}, CtrLayout::Left(), 0, {}, CtrLayout::Scale(), CtrLayout::Scale());
            CtrNative::ScreenBatch::Flush();
            NativeBlend();
        }
        if (!CtrLayout::Single())
        {
            CtrNative::ScreenBatch::Flush();
            CtrNative::ScreenBatch::Begin(bottom);
            CtrNative::ScreenBatch::Blit(image, CtrLayout::Left(false), offset - 240, {}, scale, scale);
        }
    }
    else
    {
        const u16 width = CtrMenuCanvas::FullWidth() ? CtrMenuCanvas::Width : 640;
        Tex3DS_SubTexture sub{width, 480, 0, 480.0f / 512, float(width) / 1024, 0};
        TouhouCtr::ScreenImage image{&scene, &sub};
        // The menu target has premultiplied RGB. Apply its alpha once.
        CtrNative::ScreenBatch::Flush();
        NativeBlend(true);
        CtrNative::ScreenBatch::Begin(top);
        CtrNative::ScreenBatch::Blit(image, CtrMenuCanvas::ScreenLeft(), 0, {}, 0.5f, 0.5f);
        CtrNative::ScreenBatch::Flush();
        NativeBlend();
    }
    sceneTiming.Stop();
    if (gameplayLayout)
    {
        TouhouCtr::Profiler::SectionScope timing(CtrDiagnostics::Section::ComposeHud);
        CtrDecorations::DrawHitbox(top, bottom);
        CtrHud::Draw(scene, top, bottom);
        CtrPause::Draw(top, bottom);
        CtrPracticeReturn::Draw(top, bottom);
    }
    else
    {
        TouhouCtr::Profiler::SectionScope timing(CtrDiagnostics::Section::ComposeMenu);
        CtrSelection::DrawBottomPortraits(bottom);
        CtrNative::ScreenBatch::Flush();
        NativeBlend(true);
        menuLayer.Draw(bottom);
        CtrNative::ScreenBatch::Flush();
        NativeBlend();
        CtrPresentation::DrawMenu(bottom);
        CtrMusicControls::DrawNative(bottom);
        CtrRecordsPanel::Draw(top, bottom);
        CtrReplayPanel::Draw(top, bottom);
        CtrSelection::DrawTop(top);
        CtrPresentation::DrawContentFade(top, bottom);
        CtrHud::DrawMenuFps(top);
    }
    TouhouCtr::Profiler::SectionScope timing(CtrDiagnostics::Section::ComposeOverlays);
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
