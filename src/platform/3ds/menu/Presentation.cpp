#include <bunbunmaru.hpp>
#include <touhou_ctr/Log.hpp>
#include "platform/3ds/menu/MenuSlots.hpp"
#include "platform/3ds/menu/MenuAnimation.hpp"
#include "platform/3ds/menu/MenuInput.hpp"
#include "platform/3ds/menu/RecordsPanel.hpp"
#include "platform/3ds/menu/RecordHeadings.hpp"
#include "platform/3ds/menu/ReplayPanel.hpp"
#include "platform/3ds/menu/ReplayFlow.hpp"
#include "platform/3ds/menu/MenuTiming.hpp"
#include "platform/3ds/menu/PracticeSelection.hpp"
#include "platform/3ds/menu/PracticeMenu.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "platform/3ds/menu/MenuTypeface.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/gameplay/PracticeReturn.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/menu/OptionsMenu.hpp"
#include "platform/3ds/menu/SelectionLayout.hpp"
#include "platform/3ds/menu/SelectionArt.hpp"
#include "platform/3ds/gameplay/CharacterPortraits.hpp"
#include "platform/3ds/gameplay/GameDecorations.hpp"
#include "platform/3ds/menu/PanelTransition.hpp"
#include "platform/3ds/menu/SelectionReturn.hpp"
#include "platform/3ds/gameplay/GameplayHud.hpp"
#include "platform/3ds/system/Controls.hpp"
#include "menu/MainMenu.hpp"
#include "gameplay/GameManager.hpp"
#include "platform/3ds/system/AssetPath.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "core/GameWindow.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/menu/MenuBackdrop.hpp"
#include "platform/3ds/gameplay/OriginalBars.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/menu/MenuCanvas.hpp"
#include "../../../../assets/ui-font/ui_labels.hpp"
#include "../../../../assets/ui-font/diagnostics_labels.hpp"
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
#include <cmath>
namespace
{
struct Texture : CtrAssets::PackedTexture
{
    bool Load(const std::string &name)
    {
        return PackedTexture::Load(CtrContent::Path("ui", (name + ".bin").c_str()).c_str());
    }
    void Draw(float x = 0, float y = 0, unsigned alpha = 255, unsigned brightness = 255)
    {
        if (ready)
            CtrNative::DrawImage({&gpu, &sub}, x, y, TouhouCtr::Rgba(brightness, brightness, brightness, alpha));
    }
    // Draws the columns left of from and right of to at 1:1.
    void DrawBeside(int from, int to)
    {
        if (!ready)
            return;
        const auto strip = [this](int left, int right) {
            if (right <= left)
                return;
            const float scale = (sub.right - sub.left) / sub.width;
            Tex3DS_SubTexture part = sub;
            part.width = u16(right - left);
            part.left = sub.left + left * scale;
            part.right = sub.left + right * scale;
            CtrNative::DrawImage({&gpu, &part}, float(left), 0, TouhouCtr::Rgba(255, 255, 255, 255));
        };
        strip(0, std::min<int>(from, sub.width));
        strip(std::max(to, 0), sub.width);
    }
    // Sample inside artwork edge texels to avoid seams.
    void DrawArtwork(unsigned alpha = 255, unsigned brightness = 255)
    {
        if (!ready)
            return;
        Tex3DS_SubTexture inner = sub;
        inner.width = sub.width - 2;
        inner.height = sub.height - 2;
        inner.left += 1.f / gpu.width;
        inner.right -= 1.f / gpu.width;
        inner.top -= 1.f / gpu.height;
        inner.bottom += 1.f / gpu.height;
        CtrNative::DrawImage({&gpu, &inner}, 0, 0, TouhouCtr::Rgba(brightness, brightness, brightness, alpha),
                             float(sub.width) / inner.width, float(sub.height) / inner.height);
    }
};
Texture previousArtwork;
int backgroundFrame = CtrMenuTiming::Frames;
float backgroundMix = 1;
// Preserve outgoing artwork brightness during crossfades.
unsigned shownBrightness = 255, previousBrightness = 255;
float contentOpacity = 1;
Texture returnArtwork;
struct ListBox
{
    float left = 0, top = 0, right = 0, bottom = 0;
    bool above = false, below = false;
    float opacity = 1;
};
std::array<ListBox, 2> listBoxes;
unsigned listBoxCount = 0;
Texture artwork, mainBottom, creditsBottom, material, font, contentFont, diagnosticsFont;
bool diagnosticsFontTried = false;
bool menuTextReady = false;
bool menuArtworkReady = false;
bool EnsureMenuAssets()
{
    if (!menuTextReady)
        menuTextReady = CtrMenuTypeface::Initialize() && CtrPractice::Initialize();
    if (!menuArtworkReady)
        menuArtworkReady = mainBottom.Load("Bottom Screen Main Menu") && CtrCharacterPortraits::Initialize();
    return menuTextReady && menuArtworkReady;
}
std::string surfaceName, surfaceVariant, previousSurfaceName, returnName, returnVariant;
// Artwork name and its file variant for a surface path, as LoadSurface keys them.
std::string SurfaceName(const char *path)
{
    auto name = CtrAssets::Normalize(path);
    name = name.substr(name.find_last_of('/') + 1);
    return name.substr(0, name.find_last_of('.'));
}
bool UsesBackdrop(const std::string &name)
{
    return name == "result" || name == "music";
}
void DrawLowerArtwork(const std::string &name, unsigned alpha, unsigned brightness = 255)
{
    if (UsesBackdrop(name))
        CtrMenuBackdrop::Draw(alpha);
    else
        mainBottom.Draw(0, 0, alpha, brightness);
}
bool MenuSceneChange()
{
    const auto side = [](int state) {
        return state == SUPERVISOR_STATE_RESULTSCREEN || state == SUPERVISOR_STATE_MUSICROOM;
    };
    const int from = g_Supervisor.wantedState, to = g_Supervisor.curState;
    return (from == SUPERVISOR_STATE_MAINMENU && side(to)) || (side(from) && to == SUPERVISOR_STATE_MAINMENU);
}
enum class Panel
{
    None,
    Main,
    Options,
    Controls,
    Loading,
    Selection
};
Panel panel = Panel::None;
bool selectionBackdrop = false;
struct Row
{
    std::string label, value;
    bool selected = false;
    bool disabled = false;
    unsigned opacity = 255;
    float slideX = 0, slideY = 0;
};
std::array<Row, 11> rows;
int rowCount = 0;
std::array<unsigned, 8> shades{};
std::array<unsigned, 8> overlays{};
unsigned shadeCount = 0;
unsigned overlayCount = 0, logoOpacity = 255;
float headingX = 0, headingY = 0;
unsigned headingOpacity = 255;
bool hasScene = false;
bool openingTitle = false;
int animationFrame = 0;
int optionPage = 0;
// The page row of the first captured option row, and whether rows are hidden above or below.
int rowOffset = 0;
bool moreAbove = false, moreBelow = false;
struct PanelSnapshot
{
    Panel panel;
    std::array<Row, 11> rows;
    int rowCount;
    float headingX, headingY;
    unsigned headingOpacity;
    bool opening;
    int optionPage;
    bool moreAbove, moreBelow;
};
struct PanelKey
{
    Panel panel;
    int page;
    bool operator==(const PanelKey &) const = default;
};
CtrPanelTransition<PanelSnapshot, PanelKey> panelTransition;
bool panelBackwards = false, nativeMainEntrance = true;
PanelSnapshot Snapshot()
{
    return {panel, rows, rowCount, headingX, headingY, headingOpacity, openingTitle, optionPage, moreAbove, moreBelow};
}

unsigned RGBA(unsigned argb)
{
    return (argb & 0xff00ff00) | ((argb & 255) << 16) | ((argb >> 16) & 255);
}
void Shade(float w, float h)
{
    for (unsigned i = 0; i < shadeCount; i++)
        CtrNative::ScreenBatch::Solid(0, 0, 0, w, h, RGBA(shades[i]));
}
const CtrUiAssets::Label *Find(Panel style, const std::string &text)
{
    const CtrUiAssets::Label *fallback = nullptr;
    for (const auto &entry : CtrUiAssets::labels)
        if (text == entry.text)
        {
            if (!strcmp(entry.style, "option"))
            {
                if (style == Panel::Options)
                    return &entry;
            }
            else if (!fallback)
                fallback = &entry;
        }
    if (!fallback)
        for (const auto &entry : CtrDiagnosticsAssets::labels)
            if (text == entry.text)
                return &entry;
    return fallback;
}
void Label(Panel style, const std::string &text, float x, float y, bool selected = false, bool disabled = false,
           bool centered = false, unsigned opacity = 255, float sx = 1, float sy = 1)
{
    const auto *l = Find(style, text);
    if (!l || !font.ready || !opacity)
        return;
    const bool diagnostics = !strcmp(l->style, "diagnostics");
    if (diagnostics && !diagnosticsFontTried)
    {
        // A failed allocation must not reopen the file for every row of every frame.
        diagnosticsFontTried = true;
        if (!diagnosticsFont.Load("diagnostics-font"))
            TouhouCtr::Log::Error("Could not load diagnostics-font.bin, using menu text");
    }
    auto &sheet = diagnostics ? diagnosticsFont : !strcmp(l->style, "content") ? contentFont : font;
    const unsigned color =
        disabled   ? TouhouCtr::Rgba(125, 125, 125, opacity)
        : selected ? ((style == Panel::Main || style == Panel::Loading) ? TouhouCtr::Rgba(255, 0, 0, opacity)
                                                                        : TouhouCtr::Rgba(255, 255, 128, opacity))
                   : TouhouCtr::Rgba(255, 255, 255, opacity);
    if (diagnostics && !sheet.ready)
    {
        CtrMenuTypeface::Draw(text.c_str(), x, y + l->faceTop, 18, color, l->w, centered, true);
        return;
    }
    if (!sheet.ready)
        return;
    Tex3DS_SubTexture sub{static_cast<u16>(l->w),
                          static_cast<u16>(l->h),
                          float(l->x) / sheet.gpu.width,
                          1 - float(l->y) / sheet.gpu.height,
                          float(l->x + l->w) / sheet.gpu.width,
                          1 - float(l->y + l->h) / sheet.gpu.height};
    const float left = std::round(centered ? x - l->w * sx / 2.f : x - 5 * sx), top = std::round(y - 5 * sy);
    if (selected && !disabled)
        CtrNative::DrawTextGradient({&sheet.gpu, &sub}, left, top, color, l->faceTop, l->faceBottom, sx, sy);
    else
        CtrNative::DrawImage({&sheet.gpu, &sub}, left, top, color, sx, sy);
}
} // namespace
namespace
{
// The graphic set the frame materials were loaded for.
bool materialRetexture = false;
bool LoadMaterials()
{
    if (!material.Load("gameplay-material") || !CtrOriginalBars::Load())
        return false;
    materialRetexture = CtrSettings::Retexture();
    return true;
}
} // namespace
bool CtrPresentation::Initialize()
{
    return EnsureMenuAssets() && CtrSelectionArt::Initialize() && CtrHud::Initialize() && LoadMaterials() &&
           font.Load("ui-font") && contentFont.Load("content-font");
}
bool CtrPresentation::RefreshMaterial()
{
    CtrTexture::Synchronize();
    return LoadMaterials();
}
bool CtrPresentation::FollowGraphicSet()
{
    return materialRetexture == CtrSettings::Retexture() || RefreshMaterial();
}
namespace
{
void ReleaseMenuTextResources()
{
    CtrReplayPanel::Release();
    CtrRecordsPanel::Release();
    CtrRecordHeadings::Release();
    CtrPractice::Shutdown();
    CtrMenuTypeface::Shutdown();
    diagnosticsFont.Clear();
    diagnosticsFontTried = false;
    menuTextReady = false;
}
void ReleaseMenuArtworkResources()
{
    for (Texture *texture : {&previousArtwork, &artwork, &returnArtwork, &mainBottom, &creditsBottom})
        texture->Clear();
    CtrCharacterPortraits::Shutdown();
    surfaceName.clear();
    surfaceVariant.clear();
    previousSurfaceName.clear();
    returnName.clear();
    returnVariant.clear();
    menuArtworkReady = false;
}
} // namespace
void CtrPresentation::ReleaseMenuAssets()
{
    ReleaseMenuTextResources();
    if (menuArtworkReady)
        ReleaseMenuArtworkResources();
}
void CtrPresentation::ReleaseMenuText()
{
    ReleaseMenuTextResources();
    CtrTexture::Synchronize();
}
void CtrPresentation::Shutdown()
{
    ReleaseMenuTextResources();
    ReleaseMenuArtworkResources();
    CtrDecorations::Shutdown();
    CtrSelectionArt::Shutdown();
    CtrHud::Shutdown();
    CtrPracticeReturn::ReleaseAssets();
    for (Texture *texture : {&material, &font, &contentFont})
        texture->Clear();
    CtrOriginalBars::Shutdown();
}
void CtrPresentation::BeginScene()
{
    FollowGraphicSet();
    CtrSelection::BeginScene();
    CtrRecordsPanel::Clear();
    CtrReplayPanel::Clear();
    panel = Panel::None;
    shadeCount = overlayCount = 0;
    hasScene = false;
    logoOpacity = 255;
    contentOpacity = 1;
    listBoxCount = 0;
}
void CtrPresentation::MarkScene()
{
    hasScene = true;
}
bool CtrPresentation::HasScene()
{
    return hasScene;
}
bool CtrPresentation::ReplacesSurface(int slot)
{
    return slot == 0 && artwork.ready;
}
void CtrPresentation::LoadSurface(int slot, const char *path)
{
    if (slot != 0)
        return;
    if (!EnsureMenuAssets())
        return;
    const auto name = SurfaceName(path);
    if (name.starts_with("end") || name == "staff00")
    {
        if (!creditsBottom.ready && !creditsBottom.Load("Bottom Screen Credits"))
            return;
    }
    else
        creditsBottom.Clear();
    const auto variant = CtrContent::Path("ui", (name + ".bin").c_str());
    if (returnArtwork.ready && name == returnName && variant == returnVariant)
    {
        previousArtwork.Clear();
        previousSurfaceName.clear();
        artwork.Clear();
        artwork = std::move(returnArtwork);
        surfaceName = returnName;
        surfaceVariant = returnVariant;
        returnName.clear();
        returnVariant.clear();
        backgroundFrame = CtrMenuTiming::Frames;
        backgroundMix = 1;
        if (g_GfxBackend)
            static_cast<CtrRenderer *>(g_GfxBackend)->DiscardMenuLayer();
        return;
    }
    if (artwork.ready && name == surfaceName && variant == surfaceVariant)
        return;
    if (artwork.ready || !previousArtwork.ready)
    {
        previousArtwork.Clear();
        previousSurfaceName = surfaceName;
        // Discard artwork hidden by the loading fade.
        if (panel == Panel::Loading && g_MainMenu.gameState != STATE_REPLAY_LOAD)
            artwork.Clear();
        else
            previousArtwork = std::move(artwork);
        previousBrightness = shownBrightness;
    }
    artwork = {};
    backgroundFrame = previousArtwork.ready ? 0 : CtrMenuTiming::Frames;
    surfaceName.clear();
    surfaceVariant.clear();
    if (artwork.Load(name))
    {
        surfaceName = name;
        surfaceVariant = variant;
    }
}
void CtrPresentation::ReleaseSurface(int slot)
{
    if (slot != 0 || (!artwork.ready && !previousArtwork.ready))
        return;
    // Wait for GPU reads before discarding the crossfade source.
    CtrTexture::Synchronize();
    previousArtwork.Clear();
    previousSurfaceName.clear();
    backgroundFrame = CtrMenuTiming::Frames;
    backgroundMix = 1;
    if (MenuSceneChange() && g_GfxBackend)
        static_cast<CtrRenderer *>(g_GfxBackend)->DiscardMenuLayer();
    if (MenuSceneChange() && returnArtwork.ready)
    {
        artwork.Clear();
        artwork = std::move(returnArtwork);
        surfaceName = returnName;
        surfaceVariant = returnVariant;
        return;
    }
    if (MenuSceneChange() && artwork.ready)
    {
        previousArtwork = std::move(artwork);
        artwork = {};
        previousSurfaceName = surfaceName;
        previousBrightness = shownBrightness;
    }
    else
        artwork.Clear();
    surfaceName.clear();
    surfaceVariant.clear();
}
void CtrPresentation::PrepareReturn(const char *path)
{
    if (returnArtwork.ready || !EnsureMenuAssets())
        return;
    returnName = SurfaceName(path);
    returnVariant = CtrContent::Path("ui", (returnName + ".bin").c_str());
    if (!returnArtwork.Load(returnName))
        returnName.clear();
}
void CtrPresentation::CaptureShade(float left, float top, float right, float bottom, unsigned color,
                                   bool backgroundOnly)
{
    if (left > 0 || top > 0 || right < 640 || bottom < 480)
        return;
    if (backgroundOnly)
    {
        if (shadeCount < shades.size())
            shades[shadeCount++] = color;
        if (panel == Panel::Loading && (color & 0xffffff) == 0)
            logoOpacity = 255 - (color >> 24);
    }
    else if (overlayCount < overlays.size())
        overlays[overlayCount++] = color;
}
bool CtrPresentation::ReplacesMenu(const MainMenu &menu, int vmIndex)
{
    if (vmIndex >= CtrMenuSlots::ReplayBegin &&
        (menu.gameState == STATE_REPLAY_ANIM || menu.gameState == STATE_REPLAY_SELECT ||
         menu.gameState == STATE_REPLAY_UNLOAD))
        return true;
    if (vmIndex >= CtrMenuSlots::SharedBegin && vmIndex < CtrMenuSlots::SharedEnd)
        return !(menu.gameState == STATE_PRE_INPUT || menu.gameState == STATE_MAIN_MENU ||
                 menu.gameState == STATE_OPTIONS || menu.gameState == STATE_KEYCONFIG ||
                 menu.gameState == STATE_DIFFICULTY_LOAD || menu.gameState == STATE_CHARACTER_LOAD);
    if (vmIndex >= CtrMenuSlots::SelectionBegin && vmIndex < CtrMenuSlots::SelectionEnd)
        return true;
    // Replace title text VMs throughout their exit animation.
    return vmIndex < CtrMenuSlots::SelectionBegin;
}
void CtrPresentation::CaptureMenu(const MainMenu &menu)
{
    MarkScene();
    rowOffset = 0;
    moreAbove = moreBelow = false;
    openingTitle = menu.gameState == STATE_PRE_INPUT;
    animationFrame = menu.stateTimer;
    selectionBackdrop = false;
    auto add = [&](int i, const char *label, const std::string &value = "") {
        rows[i] = {label, value, i == menu.cursor, false};
    };
    // Keep the replacement panel active through delayed native VM entrances.
    auto styleRow = [&](int i, float selectionOffset) {
        auto &row = rows[i];
        row.opacity = row.selected ? 255 : 128;
        row.slideX = row.slideY = row.selected ? selectionOffset : 0;
    };
    auto captureMain = [&]() {
        rowCount = 7;
        const char *labels[] = {"Start", "Extra Start", "Practice Start", "Replay", "Score", "Music Room", "Option"};
        for (int i = 0; i < 7; i++)
        {
            add(i, labels[i]);
            const auto &vm = menu.vm[i];
            rows[i].opacity = vm.flags.isVisible ? (vm.color >> 24) : 0;
            const float restingX = CtrMenuAnimation::MainRestX(i);
            rows[i].slideX = (vm.pos.x - restingX) / (640 - restingX) * 302 + vm.posOffset.x * 0.5f;
            rows[i].slideY = vm.posOffset.y * 0.5f;
        }
        rows[1].disabled = !(g_GameManager.HasReachedMaxClears(0, 0) || g_GameManager.HasReachedMaxClears(0, 1) ||
                             g_GameManager.HasReachedMaxClears(1, 0) || g_GameManager.HasReachedMaxClears(1, 1));
    };
    if (menu.gameState == STATE_CHARACTER_LOAD || menu.gameState == STATE_STARTUP)
    {
        // Hold the lower screen black until the returning title scene is ready.
        panel = Panel::Selection;
        rowCount = 0;
    }
    else if (menu.gameState == STATE_DIFFICULTY_LOAD || menu.gameState == STATE_REPLAY_LOAD ||
             menu.gameState == STATE_SCORE || menu.gameState == STATE_MUSIC_ROOM)
    {
        panel = Panel::Loading;
        captureMain();
        const float opacity = CtrMenuTiming::ReturnOpacity(animationFrame);
        if (menu.gameState == STATE_DIFFICULTY_LOAD && returnArtwork.ready)
            SetContentOpacity(opacity);
        else
            for (auto &row : rows)
                row.opacity = unsigned(row.opacity * opacity);
    }
    else if (IsSelection(menu))
    {
        panel = Panel::Selection;
        rowCount = 0;
        selectionBackdrop = true;
    }
    else if (menu.gameState == STATE_MAIN_MENU || menu.gameState == STATE_PRE_INPUT || menu.gameState == STATE_QUIT)
    {
        panel = Panel::Main;
        captureMain();
    }
    else if (menu.gameState == STATE_OPTIONS)
    {
        panel = Panel::Options;
        const int total = CtrOptions::RowCount();
        optionPage = CtrOptions::Page();
        rowOffset = CtrOptions::FirstShownRow(menu.cursor);
        rowCount = optionPage < 0 ? total : std::min(total - rowOffset, CtrOptions::VisibleRows);
        moreAbove = rowOffset > 0;
        moreBelow = rowOffset + rowCount < total;
        for (int i = 0; i < rowCount; i++)
        {
            const int row = rowOffset + i;
            rows[i] = {CtrOptions::Label(row), CtrOptions::Value(row), row == menu.cursor, false};
            rows[i].disabled = !CtrOptions::Adjustable(row) && !rows[i].value.empty();
        }
        for (int i = 0; i < rowCount; i++)
            styleRow(i, optionPage < 0 ? 0 : -3);
        headingX = headingY = 0;
        headingOpacity = 255;
    }
    else if (menu.gameState == STATE_KEYCONFIG)
    {
        panel = Panel::Controls;
        rowCount = 10;
        const char *labels[] = {"Shot", "Bomb", "Focus", "Pause", "Up", "Down", "Left", "Right", "Skip"};
        for (int i = 0; i < 9; i++)
            add(i, labels[i],
                CtrControls::Capturing() && i == menu.cursor ? "Press Button"
                                                             : CtrControls::Name(menu.controlMapping[i]));
        add(9, "Reset Defaults");
        for (int i = 0; i < rowCount; i++)
            styleRow(i, -2);
        headingX = headingY = 0;
        headingOpacity = 255;
    }
    if (panel == Panel::Main || panel == Panel::Options || panel == Panel::Controls)
    {
        const PanelKey next{panel, panel == Panel::Options ? optionPage : 0};
        if ((!panelTransition.key || next != *panelTransition.key))
            panelBackwards = CtrSelectionReturn::From(STATE_DIFFICULTY_SELECT) ||
                             (panelTransition.key.has_value() &&
                              (int(panel) < int(panelTransition.current.panel) ||
                               (panel == Panel::Options && panelTransition.current.panel == Panel::Options &&
                                optionPage < panelTransition.current.optionPage)));
        if (!panelTransition.key && CtrSelectionReturn::From(STATE_DIFFICULTY_SELECT))
        {
            panelTransition.StartFromEmpty();
        }
        if (panel == Panel::Main)
        {
            if ((!panelTransition.key || next != *panelTransition.key))
                nativeMainEntrance = !panelTransition.key && !panelTransition.animateFirstCapture;
            if (!nativeMainEntrance)
                for (int i = 0; i < rowCount; i++)
                    styleRow(i, -2);
        }
        panelTransition.Capture(next, Snapshot());
    }
}
void CtrPresentation::BeginPresentationFrame()
{
    panelTransition.AdvancePresentedFrame();
}
void CtrPresentation::EndPresentationFrame()
{
    if (backgroundFrame < CtrMenuTiming::Frames)
        ++backgroundFrame;
    CtrReplayFlow::AdvancePresentedFrame();
}
void CtrPresentation::DrawBackground(C3D_RenderTarget *top, C3D_RenderTarget *bottom, bool gameplay)
{
    const bool replayMenu = g_Supervisor.wantedState == SUPERVISOR_STATE_MAINMENU &&
                            (g_MainMenu.gameState == STATE_REPLAY_ANIM || g_MainMenu.gameState == STATE_REPLAY_SELECT ||
                             g_MainMenu.gameState == STATE_REPLAY_UNLOAD);
    CtrNative::ScreenBatch::Begin(top);
    if (gameplay)
    {
        // OG mode covers the whole top screen with the PC frame and its side bars.
        // Top Only draws the opaque playfield over the middle at 1:1.
        if (CtrLayout::Single())
        {
            const int width = CtrSceneResolution::Playfield(CtrLayout::WorldScale()).width;
            const int left = (400 - width) / 2;
            material.DrawBeside(left, left + width);
        }
        else if (!CtrLayout::Original())
            material.Draw();
    }
    else if (artwork.ready)
    {
        artwork.DrawArtwork();
        if (backgroundFrame < CtrMenuTiming::Frames)
        {
            backgroundMix = CtrMenuTiming::Progress(backgroundFrame);
            previousArtwork.DrawArtwork(unsigned(255 * (1 - backgroundMix)), previousBrightness);
        }
        else
        {
            previousArtwork.Clear();
            backgroundMix = 1;
        }
        Shade(400, 240);
        shownBrightness = CtrPresentation::SceneOpacity();
    }
    else
        material.Draw();
    CtrNative::ScreenBatch::Begin(bottom);
    if (gameplay)
        material.Draw(-40, -240);
    else if (surfaceName == "th06logo")
        CtrNative::ScreenBatch::Solid(0, 0, 0, 320, 240, 0xffffffff);
    else if (panel == Panel::Selection)
    {
        CtrNative::ScreenBatch::Solid(0, 0, 0, 320, 240, 0xff000000);
        if (selectionBackdrop)
            CtrMenuBackdrop::Draw(CtrPresentation::SceneOpacity());
    }
    else if (surfaceName.starts_with("end") || surfaceName == "staff00")
        creditsBottom.Draw();
    else if (replayMenu || UsesBackdrop(surfaceName))
    {
        CtrMenuBackdrop::Draw();
        if (backgroundMix < 1 && !replayMenu && !previousSurfaceName.empty())
            DrawLowerArtwork(previousSurfaceName, unsigned(255 * (1 - backgroundMix)), previousBrightness);
    }
    else
    {
        mainBottom.Draw();
        if (backgroundMix < 1 && UsesBackdrop(previousSurfaceName))
            CtrMenuBackdrop::Draw(unsigned(255 * (1 - backgroundMix)));
        if (CtrSelectionReturn::From(STATE_DIFFICULTY_SELECT))
            CtrNative::ScreenBatch::Solid(0, 0, 0, 320, 240, unsigned(255 * (1 - CtrSelectionReturn::Progress())) << 24);
        Shade(320, 240);
    }
}
void DrawPanelInternal(const PanelSnapshot &view, C3D_RenderTarget *bottom)
{
    const auto panel = view.panel;
    const auto &rows = view.rows;
    const auto rowCount = view.rowCount;
    const auto headingX = view.headingX, headingY = view.headingY;
    const auto headingOpacity = view.headingOpacity;
    const auto openingTitle = view.opening;
    const auto optionPage = view.optionPage;
    if (panel == Panel::None)
        return;
    if (panel == Panel::Selection)
    {
        CtrNative::ScreenBatch::Begin(bottom);
        CtrSelection::DrawTouchPanel();
        return;
    }
    CtrNative::ScreenBatch::Begin(bottom);
    if (panel == Panel::Main || panel == Panel::Loading)
    {
        if (openingTitle)
        {
            const unsigned pulse = 160 + unsigned(95 * (.5f + .5f * std::sin(animationFrame * .06f)));
            Label(panel, "Press any button", 160, 112, false, false, true, pulse);
            return;
        }
        for (int i = 0; i < rowCount; i++)
            Label(panel, rows[i].label, 24 + rows[i].slideX, 14 + i * 26 + rows[i].slideY, rows[i].selected,
                  rows[i].disabled, false, rows[i].opacity);
        unsigned opacity = 0;
        for (int i = 0; i < rowCount; i++)
            opacity = std::max(opacity, rows[i].opacity);
        constexpr char version[] = "3DS Version " TH06_MENU_VERSION;
        constexpr float height = 15;
        const float left = 310 - CtrMenuTypeface::Width(version, height);
        CtrMenuTypeface::Draw(version, left, 215, height, TouhouCtr::Rgba(255, 255, 255, opacity));
    }
    else
    {
        Label(panel, panel == Panel::Controls ? "Controls" : CtrOptions::Heading(optionPage), 160 + headingX,
              6 + headingY, false, false, true, headingOpacity);
        const bool categories = panel == Panel::Options && optionPage < 0;
        const float y0 = panel == Panel::Controls ? 30 : categories ? CtrOptions::CategoriesTop : CtrOptions::RowsTop;
        const float spacing = panel == Panel::Controls ? 17
                              : categories             ? CtrOptions::CategorySpacing
                                                       : CtrOptions::RowSpacing(rowCount);
        for (int i = 0; i < rowCount; i++)
        {
            const auto &r = rows[i];
            const float y = y0 + i * spacing + r.slideY;
            Label(panel, r.label, 22 + r.slideX, y, r.selected, r.disabled, false, r.opacity);
            if (!r.value.empty())
            {
                const auto *value = Find(panel, r.value);
                Label(panel, r.value, (panel == Panel::Options && value ? 315 - value->w : 196) + r.slideX, y,
                      r.selected, r.disabled, false, r.opacity);
            }
            if (r.selected && panel == Panel::Controls)
            {
                const unsigned pulse = 192 + unsigned(63 * (0.5f + 0.5f * std::sin(animationFrame * .15f)));
                Label(panel, ">", 7 + r.slideX, y, true, false, false, r.opacity * pulse / 255);
            }
        }
        if (panel == Panel::Options && (view.moreAbove || view.moreBelow))
        {
            const float last = y0 + (rowCount - 1) * spacing;
            const unsigned color = TouhouCtr::Rgba(255, 255, 255, headingOpacity);
            if (view.moreAbove)
                CtrNative::ScreenBatch::Triangle(300 + headingX, y0 - 4, 308 + headingX, y0 - 4, 304 + headingX, y0 - 10, color);
            if (view.moreBelow)
                CtrNative::ScreenBatch::Triangle(300 + headingX, last + 22, 308 + headingX, last + 22, 304 + headingX, last + 28, color);
        }
        if (panel == Panel::Controls)
            Label(panel, "A: Change   B: Save   SELECT: Unbind", 160 + headingX, 222 + headingY, true, false, true,
                  headingOpacity);
    }
}

void CtrPresentation::DrawMenu(C3D_RenderTarget *bottom)
{
    if (panel != Panel::Main && panel != Panel::Options && panel != Panel::Controls)
    {
        panelTransition.Reset();
        DrawPanelInternal(Snapshot(), bottom);
        return;
    }
    const auto saved = Snapshot();
    const float p = panelTransition.Progress();
    const float direction = panelBackwards ? 1.f : -1.f;
    if (p < 1)
    {
        auto outgoing = panelTransition.previous;
        for (auto &row : outgoing.rows)
        {
            row.slideX += direction * 320 * p;
            row.opacity = unsigned(row.opacity * (1 - p));
        }
        outgoing.headingX += direction * 320 * p;
        outgoing.headingOpacity = unsigned(outgoing.headingOpacity * (1 - p));
        DrawPanelInternal(outgoing, bottom);
        auto incoming = saved;
        for (auto &row : incoming.rows)
        {
            row.slideX += -direction * 320 * (1 - p);
            row.opacity = unsigned(row.opacity * p);
        }
        incoming.headingX += -direction * 320 * (1 - p);
        incoming.headingOpacity = unsigned(incoming.headingOpacity * p);
        DrawPanelInternal(incoming, bottom);
        return;
    }
    DrawPanelInternal(saved, bottom);
    Bunbunmaru::Draw();
}

bool CtrPresentation::IsSelection(const MainMenu &menu)
{
    return menu.gameState == STATE_DIFFICULTY_SELECT || menu.gameState == STATE_CHARACTER_SELECT ||
           menu.gameState == STATE_SHOT_SELECT || menu.gameState == STATE_PRACTICE_LVL_SELECT ||
           menu.gameState == STATE_PRACTICE_TYPE || menu.gameState == STATE_PRACTICE_SETUP;
}
void CtrPresentation::DrawOverlays(C3D_RenderTarget *top, C3D_RenderTarget *bottom)
{
    if (!overlayCount)
        return;
    for (bool upper : {true, false})
    {
        CtrNative::ScreenBatch::Begin(upper ? top : bottom);
        for (unsigned i = 0; i < overlayCount; ++i)
            CtrNative::ScreenBatch::Solid(0, 0, 0, upper ? 400 : 320, 240, RGBA(overlays[i]));
    }
}
void CtrPresentation::DrawText(const char *text, float x, float y, bool selected, unsigned opacity, bool centered,
                               float sx, float sy)
{
    Label(panel, text, x, y, selected, false, centered, opacity, sx, sy);
}
unsigned CtrPresentation::LogoOpacity()
{
    return logoOpacity;
}
unsigned CtrPresentation::SceneOpacity()
{
    unsigned opacity = 255;
    for (unsigned i = 0; i < shadeCount; i++)
        if ((shades[i] & 0xffffff) == 0)
            opacity = opacity * (255 - (shades[i] >> 24)) / 255;
    return opacity;
}
void CtrPresentation::TouchMenu(MainMenu &menu, int x, int y)
{
    if (CtrReplayFlow::Touch(x, y))
        return;
    if (CtrSelectionFlow::Touch(x, y))
        return;
    if (CtrPracticeMenu::Touch(menu, x, y))
        return;
    auto press = CtrMenuInput::Press;
    if (menu.gameState == STATE_PRE_INPUT)
    {
        press(TH_BUTTON_ENTER);
        return;
    }
    if (menu.stateTimer < CtrMenuTiming::Frames)
        return;
    if (const int button = CtrReplayPanel::TouchButton(x, y))
    {
        press(button);
        return;
    }
    if (panel == Panel::Main || panel == Panel::Options || panel == Panel::Controls)
    {
        const bool categories = panel == Panel::Options && optionPage < 0;
        const float start = panel == Panel::Main      ? 14
                            : panel == Panel::Options ? (categories ? CtrOptions::CategoriesTop : CtrOptions::RowsTop)
                                                      : 30;
        const float spacing = panel == Panel::Main ? 26
                              : panel == Panel::Options
                                  ? (categories ? CtrOptions::CategorySpacing : CtrOptions::RowSpacing(rowCount))
                                  : 17;
        for (int i = 0; i < rowCount; i++)
        {
            const auto &r = rows[i];
            const float rowY = start + i * spacing + r.slideY;
            if (r.disabled || !r.opacity || x < r.slideX || x >= 320 + r.slideX || y < rowY - 4 ||
                y >= rowY + spacing - 4)
                continue;
            menu.cursor = rowOffset + i;
            if (panel == Panel::Controls)
                CtrControls::SelectByTouch();
            else
                press(panel == Panel::Options && CtrOptions::Adjustable(rowOffset + i) ? TH_BUTTON_RIGHT
                                                                                       : TH_BUTTON_SELECTMENU);
            return;
        }
    }
    CtrSelection::Touch(menu, x, y);
}

void CtrPresentation::SetContentOpacity(float opacity)
{
    contentOpacity = std::clamp(opacity, 0.f, 1.f);
}
void CtrPresentation::ShowListBox(float left, float top, float right, float bottom, bool moreAbove, bool moreBelow,
                                  float opacity)
{
    if (listBoxCount < listBoxes.size())
        listBoxes[listBoxCount++] = {left, top, right, bottom, moreAbove, moreBelow, std::clamp(opacity, 0.f, 1.f)};
}
void CtrPresentation::DrawListBox(C3D_RenderTarget *top)
{
    if (!listBoxCount)
        return;
    CtrNative::ScreenBatch::Begin(top);
    for (unsigned i = 0; i < listBoxCount; i++)
    {
        const auto &box = listBoxes[i];
        const float origin = CtrMenuCanvas::ScreenLeft();
        const float left = origin + box.left / 2, right = origin + box.right / 2, y0 = box.top / 2, y1 = box.bottom / 2;
        CtrNative::ScreenBatch::Solid(left, y0, 0, right - left, y1 - y0, TouhouCtr::Rgba(0, 0, 0, unsigned(150 * box.opacity)));
        const unsigned color = TouhouCtr::Rgba(255, 255, 255, unsigned(200 * box.opacity));
        const float x = right - 8, half = 4, height = 4;
        if (box.above)
            CtrNative::ScreenBatch::Triangle(x - half, y0 + 3 + height, x + half, y0 + 3 + height, x, y0 + 3, color);
        if (box.below)
            CtrNative::ScreenBatch::Triangle(x - half, y1 - 3 - height, x + half, y1 - 3 - height, x, y1 - 3, color);
    }
}
void CtrPresentation::DrawContentFade(C3D_RenderTarget *top, C3D_RenderTarget *bottom)
{
    if (!artwork.ready)
        return;
    if (returnArtwork.ready)
    {
        const unsigned cover = unsigned(255 * (1 - contentOpacity));
        CtrNative::ScreenBatch::Begin(top);
        returnArtwork.DrawArtwork(cover);
        CtrNative::ScreenBatch::Begin(bottom);
        if (returnName == "select00")
            CtrMenuBackdrop::Draw(cover);
        else
            mainBottom.Draw(0, 0, cover);
        return;
    }
    const bool crossfading = backgroundMix < 1 && previousArtwork.ready;
    const float shown = std::min(contentOpacity, crossfading ? backgroundMix : 1.f);
    if (shown >= 1)
        return;
    // Composite current and outgoing artwork to match backgroundMix at content opacity.
    const float cover = 1 - shown, mix = crossfading ? backgroundMix : 1;
    const float outgoing = cover * (1 - mix), incoming = outgoing < 1 ? cover * mix / (1 - outgoing) : 0;
    CtrNative::ScreenBatch::Begin(top);
    artwork.DrawArtwork(unsigned(255 * incoming));
    if (crossfading)
        previousArtwork.DrawArtwork(unsigned(255 * outgoing), previousBrightness);
    CtrNative::ScreenBatch::Begin(bottom);
    DrawLowerArtwork(surfaceName, unsigned(255 * incoming));
    if (crossfading && !previousSurfaceName.empty())
        DrawLowerArtwork(previousSurfaceName, unsigned(255 * outgoing), previousBrightness);
}
