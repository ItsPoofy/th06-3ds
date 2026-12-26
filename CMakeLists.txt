cmake_minimum_required(VERSION 3.20)
project(th06_3ds LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
option(TH06_EMBED_ASSETS "Embed prepared assets in an internal testing 3DSX" OFF)
set(TH06_ASSET_DIR "" CACHE PATH "Prepared assets folder for the integrated 3DSX")
find_package(SDL2 REQUIRED CONFIG)
find_package(SDL2_image REQUIRED CONFIG)
find_package(SDL2_ttf REQUIRED CONFIG)
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS
    src/animation/*.cpp src/audio/*.cpp src/core/*.cpp src/gameplay/*.cpp
    src/menu/*.cpp src/records/*.cpp src/replay/*.cpp src/pbg3/*.cpp
    src/thirdparty/sjis_converter.cpp)
list(APPEND CORE_SOURCES src/main.cpp
    src/graphics/AsciiManager.cpp src/graphics/TextHelper.cpp
    src/graphics/ScreenEffect.cpp src/graphics/StageCaptionSurface.cpp src/graphics/LinearStretch.cpp)
add_executable(th06 ${CORE_SOURCES}
    src/platform/3ds/rendering/CtrRenderer.cpp
    src/platform/3ds/rendering/BulletAtlas.cpp
    src/platform/3ds/rendering/TextureFormat.cpp
    src/platform/3ds/rendering/SceneComposition.cpp
    src/platform/3ds/rendering/MenuLayer.cpp
    src/platform/3ds/diagnostics/Diagnostics.cpp
    src/platform/3ds/menu/MusicControls.cpp
    src/platform/3ds/menu/MusicDescription.cpp
    src/platform/3ds/menu/RecordsFlow.cpp
    src/platform/3ds/menu/RecordsPanel.cpp
    src/platform/3ds/menu/RecordHeadings.cpp
    src/platform/3ds/menu/ReplayPanel.cpp
    src/platform/3ds/menu/ReplayNames.cpp
    src/platform/3ds/menu/ReplayPortraits.cpp
    src/platform/3ds/menu/ReplayFlow.cpp
    src/platform/3ds/gameplay/GameplayHud.cpp
    src/platform/3ds/gameplay/GameplayLogo.cpp
    src/platform/3ds/gameplay/PauseMenu.cpp
    src/platform/3ds/menu/ExtraRecordsCode.cpp
    src/platform/3ds/menu/RecordsLayout.cpp
    src/platform/3ds/menu/ResultKeyboard.cpp
    src/platform/3ds/system/Touch.cpp
    src/platform/3ds/menu/Presentation.cpp
    src/platform/3ds/system/DisplaySettings.cpp
    src/platform/3ds/system/Settings.cpp
    src/platform/3ds/system/ContentAssets.cpp
    src/platform/3ds/system/LatchedInput.cpp
    src/platform/3ds/menu/OptionsMenu.cpp
    src/platform/3ds/menu/OptionActions.cpp
    src/platform/3ds/menu/TitleLogo.cpp
    src/platform/3ds/gameplay/BossHealthBar.cpp
    src/platform/3ds/menu/MenuAnimation.cpp
    src/platform/3ds/menu/SelectionArt.cpp
    src/platform/3ds/menu/SelectionFlow.cpp
    src/practice/Session.cpp
    src/practice/Completion.cpp
    src/practice/Retry.cpp
    src/practice/RunTransition.cpp
    src/practice/Th06.cpp
    src/practice/Th06Selection.cpp
    src/practice/Th06Progress.cpp
    src/practice/EclEntry.cpp
    src/practice/Th06Run.cpp
    src/platform/3ds/menu/MenuTypeface.cpp
    src/platform/3ds/menu/PracticeMenu.cpp
    src/platform/3ds/gameplay/PracticeReturn.cpp
    src/platform/3ds/menu/PracticeSelection.cpp
    src/platform/3ds/menu/SelectionLayout.cpp
    src/platform/3ds/gameplay/StageScores.cpp
    src/platform/3ds/menu/SelectionReturn.cpp
    src/platform/3ds/gameplay/GameDecorations.cpp
    src/platform/3ds/gameplay/OriginalBars.cpp
    src/platform/3ds/gameplay/BossCounters.cpp
    src/platform/3ds/gameplay/BossPresentation.cpp
    src/platform/3ds/gameplay/DialogueReveal.cpp
    src/platform/3ds/gameplay/PlayfieldText.cpp
    src/platform/3ds/gameplay/BossSpellHud.cpp
    src/platform/3ds/gameplay/ClassicBossHud.cpp
    src/platform/3ds/gameplay/SpellTitleDecoration.cpp
    src/platform/3ds/gameplay/FocusEffect.cpp
    src/platform/3ds/gameplay/StageDepth.cpp
    src/platform/3ds/gameplay/CharacterInfo.cpp
    src/platform/3ds/gameplay/CharacterPortraits.cpp
    src/platform/3ds/system/Controls.cpp
    src/platform/3ds/system/GameLoop.cpp
    src/platform/3ds/system/Runtime.cpp
    src/platform/3ds/audio/NdspAudio.cpp
    src/platform/3ds/audio/SfxVoices.cpp
    src/platform/3ds/audio/SfxMixer.cpp
    src/platform/3ds/audio/SoundPlayerNdsp.cpp)
target_include_directories(th06 PRIVATE src "$ENV{DEVKITPRO}/portlibs/3ds/include")
target_compile_options(th06 PRIVATE -O3 -ffunction-sections -fdata-sections -fno-strict-aliasing)
target_link_options(th06 PRIVATE -Wl,--gc-sections -Wl,-Map,th06.map)
target_link_libraries(th06 PRIVATE SDL2::SDL2main SDL2_image::SDL2_image-static
    SDL2_ttf::SDL2_ttf-static SDL2::SDL2-static citro3d freetype png bz2 z touhou_opendsp ctru m)
# Prismriver
set(PRISMRIVER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/Prismriver" CACHE PATH
    "Prismriver source tree (may be shared across ports)")
add_subdirectory("${PRISMRIVER_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/external/Prismriver")
include("${PRISMRIVER_SOURCE_DIR}/cmake/OpenDSP.cmake")
include("${PRISMRIVER_SOURCE_DIR}/cmake/AssetConversion.cmake")
touhou_ctr_converter(th06 6)
set(BUNBUNMARU_EMBEDDED "${TH06_EMBED_ASSETS}")
add_subdirectory(external/Bunbunmaru)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/updates.json")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/updates.json" update_manifest)
string(JSON menu_version GET "${update_manifest}" version)
string(REGEX REPLACE "[.]0$" "" menu_version "${menu_version}")
set_property(SOURCE src/platform/3ds/menu/Presentation.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS TH06_MENU_VERSION="${menu_version}")
target_link_libraries(th06 PRIVATE bunbunmaru)
# Sprite colors are swizzled on the CPU (CtrGraphics::SpriteColor).
touhou_ctr_add_sprite_shader(th06 COLOR rgba)
ctr_generate_smdh(OUTPUT th06.smdh NAME "Touhou 6" DESCRIPTION "Touhou 6 for the 3DS" AUTHOR "ItsPoofy" ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png")
if(TH06_EMBED_ASSETS)
    get_filename_component(TH06_ASSET_DIR "${TH06_ASSET_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT EXISTS "${TH06_ASSET_DIR}/asset-version.txt")
        message(FATAL_ERROR "TH06_ASSET_DIR must point to a complete converter-generated assets folder")
    endif()
    target_compile_definitions(th06 PRIVATE TH06_EMBED_ASSETS=1)
    file(GLOB_RECURSE TH06_EMBEDDED_FILES CONFIGURE_DEPENDS LIST_DIRECTORIES false "${TH06_ASSET_DIR}/*")
    dkp_add_asset_target(th06_romfs "${TH06_ASSET_DIR}")
    set_property(TARGET th06_romfs PROPERTY DKP_ASSET_FILES "${TH06_EMBEDDED_FILES}")
    ctr_create_3dsx(th06 SMDH th06.smdh ROMFS th06_romfs OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/th06-integrated.3dsx")
else()
    ctr_create_3dsx(th06 SMDH th06.smdh)
endif()
