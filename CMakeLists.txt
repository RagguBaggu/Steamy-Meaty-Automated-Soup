cmake_minimum_required(VERSION 3.21)
project(SMASPort VERSION 0.8.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# A portable build (the windows-dist preset) keeps the apps' runtime files
# -- Assets/, Save/, Packs/, Captures/, settings.ini -- beside the
# executable instead of in the working directory (Platform/DataRoot.h).
# Development builds leave it off and run from the repo root.
option(SMAS_PORTABLE "Keep runtime files beside the executable (release builds)" OFF)

find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(OpenGL REQUIRED)

# Vendored SPC700+DSP core (see ThirdParty/snes_spc/README.md for why this
# is vendored rather than a vcpkg dependency). Built as its own target so
# third-party code isn't held to our own warning settings.
add_library(snes_spc STATIC
    ThirdParty/snes_spc/Snes_Spc.cpp
    ThirdParty/snes_spc/Spc_Cpu.cpp
    ThirdParty/snes_spc/Spc_Dsp.cpp
    ThirdParty/snes_spc/Spc_Filter.cpp
)
target_include_directories(snes_spc PUBLIC ThirdParty/snes_spc)
# Upstream always defines this (gme/CMakeLists.txt), even for static builds --
# it only gates a debug_printf no-op shim and an EXPORT macro this SNES-only
# subset never actually uses, not real DLL exporting.
target_compile_definitions(snes_spc PRIVATE BLARGG_BUILD_DLL)

# The asset pipeline's ROM-independent half (manifest + importer): shared
# by the app's first-boot import and the ExtractAssets tool, with no
# libSoup dependency so the tool stays standalone. AssetStore (the runtime
# loader, which does talk to Soup::Bus) is compiled into SMASPort itself.
add_library(smas_assets STATIC
    Source/Assets/AssetManifest.cpp
    Source/Assets/RomImporter.cpp
)
target_include_directories(smas_assets PUBLIC Source)

# Everything below Source/Platform: libSoup plus the ported game modules.
# A library rather than a plain source list so headless tools (the M2f
# physics probe, and whatever M3 needs) can link the exact same engine
# the app runs, instead of re-listing every translation unit.
add_library(smas_engine STATIC
    Source/Assets/AssetStore.cpp
    Source/Core/Bus.cpp
    Source/Core/Input.cpp
    Source/Core/PPU.cpp
    Source/Core/HDMA.cpp
    Source/Core/DMA.cpp
    Source/Core/IRQ.cpp
    Source/Core/Fiber.cpp
    Source/Core/APU.cpp
    Source/Core/SilentSongProvider.cpp
    Source/Core/SpcSongProvider.cpp
    Source/Games/Common/PlayerCheats.cpp
    Source/Games/SMAS/SaveData.cpp
    Source/Games/SMAS/SaveModeOverlay.cpp
    Source/Games/SMAS/ArchipelagoItems.cpp
    Source/Games/SMAS/PauseCarousel.cpp
    Source/Randomizer/Settings.cpp
    Source/Randomizer/Record.cpp
    Source/Randomizer/Generator.cpp
    Source/Randomizer/Seeds.cpp
    Source/Randomizer/Characters.cpp
    Source/Randomizer/Catalog.cpp
    Source/Randomizer/ArchipelagoRecords.cpp
    Source/Randomizer/Items.cpp
    Source/Randomizer/Inventory.cpp
    Source/Randomizer/PauseCarousel.cpp
    Source/Games/SMB3/Inventory.cpp
    Source/Randomizer/Checks.cpp
    Source/Randomizer/CheckTints.cpp
    Source/Randomizer/ApIcon.cpp
    Source/Randomizer/ItemSprites.cpp
    Source/Randomizer/CatalogJson.cpp
    Source/Packs/ChunkIO.cpp
    Source/Packs/Pack.cpp
    Source/Packs/Music.cpp
    Source/Packs/Graphics.cpp
    Source/Packs/ExGfx.cpp
    Source/Packs/ReskinDraft.cpp
    Source/Packs/Smb2Area.cpp
    Source/Packs/Layout.cpp
    Source/Packs/Runtime.cpp
    Source/Packs/Vanilla.cpp
    Source/Packs/SmbArea.cpp
    Source/Packs/Smb3Area.cpp
    Source/Packs/Smb3Catalog.cpp
    Source/Packs/PlaySpec.cpp
    Source/Packs/Library.cpp
    Source/Packs/MapOverlay.cpp
    Source/Packs/MapTiles.cpp
    Source/Packs/MapProgress.cpp
    Source/Games/Guest/Director.cpp
    Source/Games/Guest/SmbEngine.cpp
    Source/Games/SMAS/Boot.cpp
    Source/Games/SMAS/Cartridge.cpp
    Source/Games/SMB2U/Game.cpp
    Source/Games/SMB2U/VBlank.cpp
    Source/Games/SMB2U/TitleScreen.cpp
    Source/Games/SMB2U/Screens.cpp
    Source/Games/SMB2U/CharacterSelect.cpp
    Source/Games/SMB2U/LevelLoad.cpp
    Source/Games/SMB2U/LevelGraphics.cpp
    Source/Games/SMB2U/Layer2Decode.cpp
    Source/Games/SMB2U/LayerStreamers.cpp
    Source/Games/SMB2U/LevelEntry.cpp
    Source/Games/SMB2U/LevelFrame.cpp
    Source/Games/SMB2U/Player.cpp
    Source/Games/SMB2U/PlayerGraphics.cpp
    Source/Games/SMB2U/Sprites.cpp
    Source/Games/SMB2U/Ending.cpp
    Source/Games/SMB2U/Randomizer.cpp
    Source/Games/SMB2U/PackLevels.cpp
    Source/Games/SMB2U/Campaign.cpp
    Source/Games/SMB2U/ReskinTags.cpp
    Source/Games/SMB3/ReskinTags.cpp
    Source/Games/SMB2U/Foreign.cpp
    Source/Games/SMB2U/GuestHost.cpp
    Source/Games/SMB2U/Guest.cpp
    Source/Games/SMB2U/GuestEngine.cpp
    Source/Games/SMB1/Game.cpp
    Source/Games/SMB1/GameModes.cpp
    Source/Games/SMB1/LevelLoad.cpp
    Source/Games/SMB1/LevelGraphics.cpp
    Source/Games/SMB1/LevelText.cpp
    Source/Games/SMB1/Layer2.cpp
    Source/Games/SMB1/Player.cpp
    Source/Games/SMB1/Collision.cpp
    Source/Games/SMB1/PlayerGraphics.cpp
    Source/Games/SMB1/Fireballs.cpp
    Source/Games/SMB1/LevelEnd.cpp
    Source/Games/SMB1/Blocks.cpp
    Source/Games/SMB1/Sprites.cpp
    Source/Games/SMB1/SpriteCollision.cpp
    Source/Games/SMB1/SpriteGraphics.cpp
    Source/Games/SMB1/SpritesEnemies.cpp
    Source/Games/SMB1/SpritesScenery.cpp
    Source/Games/SMB1/SpritesBowser.cpp
    Source/Games/SMB1/SpritesEffects.cpp
    Source/Games/SMB1/Cutscene.cpp
    Source/Games/SMB1/CutsceneToad.cpp
    Source/Games/SMB1/Pause.cpp
    Source/Games/SMB1/RamMap.cpp
    Source/Games/SMB1/Randomizer.cpp
    Source/Games/SMB1/Campaign.cpp
    Source/Games/SMB1/Foreign.cpp
    Source/Games/SMB1/Guest.cpp
    Source/Games/SMB1/GuestHost.cpp
    Source/Games/SMB1/GuestPlayer.cpp
    Source/Games/SMBLL/GuestPlayer.cpp
    Source/Games/Guest/SmbPlayerEngine.cpp
    Source/Games/SMB3/GuestPlayerHost.cpp
    Source/Games/SMB2U/GuestPlayer.cpp
    Source/Games/SMB2U/GuestPlayerHost.cpp
    Source/Games/SMBLL/Game.cpp
    Source/Games/SMBLL/GameModes.cpp
    Source/Games/SMBLL/LevelLoad.cpp
    Source/Games/SMBLL/LevelGraphics.cpp
    Source/Games/SMBLL/LevelText.cpp
    Source/Games/SMBLL/Player.cpp
    Source/Games/SMBLL/Collision.cpp
    Source/Games/SMBLL/Cutscene.cpp
    Source/Games/SMBLL/CutsceneToad.cpp
    Source/Games/SMBLL/PlayerGraphics.cpp
    Source/Games/SMBLL/Fireballs.cpp
    Source/Games/SMBLL/Blocks.cpp
    Source/Games/SMBLL/LevelEnd.cpp
    Source/Games/SMBLL/Sprites.cpp
    Source/Games/SMBLL/SpriteCollision.cpp
    Source/Games/SMBLL/SpriteGraphics.cpp
    Source/Games/SMBLL/SpritesBowser.cpp
    Source/Games/SMBLL/SpritesEffects.cpp
    Source/Games/SMBLL/SpritesEnemies.cpp
    Source/Games/SMBLL/SpritesScenery.cpp
    Source/Games/SMBLL/Wind.cpp
    Source/Games/SMBLL/Layer2.cpp
    Source/Games/SMBLL/Pause.cpp
    Source/Games/SMBLL/RamMap.cpp
    Source/Games/SMBLL/Randomizer.cpp
    Source/Games/SMBLL/Campaign.cpp
    Source/Games/SMBLL/Foreign.cpp
    Source/Games/SMBLL/Guest.cpp
    Source/Games/SMBLL/GuestHost.cpp
    Source/Games/SMB3/Game.cpp
    Source/Games/SMB3/VBlank.cpp
    Source/Games/SMB3/IRQ.cpp
    Source/Games/SMB3/Common.cpp
    Source/Games/SMB3/TitleScreen.cpp
    Source/Games/SMB3/TitleSprites.cpp
    Source/Games/SMB3/Overworld.cpp
    Source/Games/SMB3/StatusBar.cpp
    Source/Games/SMB3/LevelGraphics.cpp
    Source/Games/SMB3/LevelLoad.cpp
    Source/Games/SMB3/LevelLoadBank23.cpp
    Source/Games/SMB3/LevelLoadBank24.cpp
    Source/Games/SMB3/LevelLoadBank25.cpp
    Source/Games/SMB3/LevelLoadBank26.cpp
    Source/Games/SMB3/LevelLoadBank2A.cpp
    Source/Games/SMB3/BGTilemap.cpp
    Source/Games/SMB3/LevelSetup.cpp
    Source/Games/SMB3/LevelEntry.cpp
    Source/Games/SMB3/LevelEngine.cpp
    Source/Games/SMB3/LevelEngineBank20.cpp
    Source/Games/SMB3/LevelEngineBank20b.cpp
    Source/Games/SMB3/LevelEngineBank23.cpp
    Source/Games/SMB3/LevelEngineBank23b.cpp
    Source/Games/SMB3/LevelEngineBank27.cpp
    Source/Games/SMB3/LevelEngineExit.cpp
    Source/Games/SMB3/LevelEngineSprites22.cpp
    Source/Games/SMB3/LevelEngineSprites27a.cpp
    Source/Games/SMB3/LevelEngineSprites27b.cpp
    Source/Games/SMB3/LevelEngineSprites27c.cpp
    Source/Games/SMB3/LevelEngineSprites28a.cpp
    Source/Games/SMB3/LevelEngineSprites28b.cpp
    Source/Games/SMB3/LevelEngineSprites28c.cpp
    Source/Games/SMB3/LevelEngineSprites29.cpp
    Source/Games/SMB3/LevelEngineMap20.cpp
    Source/Games/SMB3/LevelEngineMap23.cpp
    Source/Games/SMB3/LevelEngineMap29a.cpp
    Source/Games/SMB3/LevelEngineMap29b.cpp
    Source/Games/SMB3/LevelEngineMinigames.cpp
    Source/Games/SMB3/LevelEngineSpadeIntro.cpp
    Source/Games/SMB3/LevelEngineGameOver.cpp
    Source/Games/SMB3/LevelEngineThrone.cpp
    Source/Games/SMB3/LevelEngineM7a.cpp
    Source/Games/SMB3/LevelEngineM7b.cpp
    Source/Games/SMB3/LevelEngineM7c.cpp
    Source/Games/SMB3/LevelEngineM7d.cpp
    Source/Games/SMB3/LevelEngineM7e.cpp
    Source/Games/SMB3/LevelEngineM7f.cpp
    Source/Games/SMB3/LevelEngineM7g.cpp
    Source/Games/SMB3/LevelEngineM7h.cpp
    Source/Games/SMB3/LevelEngineM9a.cpp
    Source/Games/SMB3/LevelEngineM9b.cpp
    Source/Games/SMB3/LevelEngineM9c.cpp
    Source/Games/SMB3/LevelEngineM9d.cpp
    Source/Games/SMB3/LevelEngineEnding.cpp
    Source/Games/SMB3/Ending.cpp
    Source/Games/SMB3/BattleMode.cpp
    Source/Games/SMB3/LevelLoadBattle.cpp
    Source/Games/SMB3/LevelEngineM9Duel1.cpp
    Source/Games/SMB3/LevelEngineM9Duel2.cpp
    Source/Games/SMB3/Randomizer.cpp
    Source/Games/SMB3/Foreign.cpp
    Source/Games/SMB3/GuestHost.cpp
    Source/Games/SMB3/SpriteHomes.cpp
    Source/Games/SMB3/GuestEngine.cpp
    Source/Games/SMB3/GuestPlayer.cpp
)

target_include_directories(smas_engine PUBLIC Source)

target_link_libraries(smas_engine PUBLIC
    SDL3::SDL3
    snes_spc
    smas_assets
)

# The Archipelago client (docs/AP1_PLAN.md §4, Source/Archipelago/):
# apclientpp and wswrap (header-only, MIT) over websocketpp 0.8.1 (BSD-3)
# and standalone asio 1.12.2 (BSL-1.0) -- a pair known to work together --
# all pinned submodules under ThirdParty/, with OpenSSL for wss:// and zlib
# for compression from vcpkg. Its own library, compiled as C++17 (this
# websocketpp predates C++20), with those headers private to it.
find_package(nlohmann_json CONFIG REQUIRED)
# Content packs' pack.json (Source/Packs/, docs/EDITOR_PLAN.md §5).
target_link_libraries(smas_engine PRIVATE nlohmann_json::nlohmann_json)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
# The headers, defines and libraries, shared with Tools/ApClientCheck (whose
# mock server is websocketpp's too).
add_library(ap_client_deps INTERFACE)
target_include_directories(ap_client_deps SYSTEM INTERFACE
    ThirdParty/apclientpp
    ThirdParty/wswrap/include
    ThirdParty/asio/asio/include
    ThirdParty/websocketpp
)
target_compile_definitions(ap_client_deps INTERFACE
    ASIO_STANDALONE
    AP_NO_SCHEMA
    _WEBSOCKETPP_CPP11_STL_
    $<$<BOOL:${WIN32}>:_WIN32_WINNT=0x0A00>
    $<$<BOOL:${WIN32}>:ASIO_NO_WIN32_LEAN_AND_MEAN>
    $<$<BOOL:${WIN32}>:NOMINMAX>
)
if(MSVC)
    target_compile_options(ap_client_deps INTERFACE /bigobj)
endif()
target_link_libraries(ap_client_deps INTERFACE
    nlohmann_json::nlohmann_json
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
)
if(WIN32)
    target_link_libraries(ap_client_deps INTERFACE ws2_32 crypt32)
endif()
add_library(smas_archipelago STATIC
    Source/Archipelago/Client.cpp
    Source/Archipelago/SlotData.cpp
)
set_target_properties(smas_archipelago PROPERTIES CXX_STANDARD 17)
target_include_directories(smas_archipelago PUBLIC Source)
target_link_libraries(smas_archipelago PRIVATE ap_client_deps)

# The host side both programs share -- the port and the level editor
# (docs/EDITOR_PLAN.md §6): the SDL3/GL/ImGui window, the game picture and
# the audio device (Platform/Host.h), and the emulated machine with its
# assets and cartridge (Platform/Machine.h).
add_library(smas_platform STATIC
    Source/Platform/DataRoot.cpp
    Source/Platform/Host.cpp
    Source/Platform/Machine.cpp
)
if(SMAS_PORTABLE)
    target_compile_definitions(smas_platform PUBLIC SMAS_PORTABLE)
endif()
target_include_directories(smas_platform PUBLIC Source)
target_link_libraries(smas_platform PUBLIC
    SDL3::SDL3
    imgui::imgui
    OpenGL::GL
    smas_engine
)

# The app: the platform layer plus the UI (Source/UI). The UI is compiled
# into the executable rather than a library because its menu pages and dev
# windows register themselves from static initialisers (UI_REGISTER), and
# a static library's unreferenced objects would be dropped by the linker.
add_executable(SMASPort
    Source/Platform/main.cpp
    Source/Platform/SyntheticPattern.cpp
    Source/UI/CVar.cpp
    Source/UI/UIContext.cpp
    Source/UI/Menu.cpp
    Source/UI/Widgets.cpp
    Source/UI/GameTools.cpp
    Source/UI/GameOptions.cpp
    Source/UI/FrameCapture.cpp
    Source/UI/InputBindings.cpp
    Source/UI/SaveModes.cpp
    Source/UI/Sections/Settings.cpp
    Source/UI/Sections/Controls.cpp
    Source/UI/Sections/Enhancements.cpp
    Source/UI/Sections/Randomizer.cpp
    Source/UI/Sections/Archipelago.cpp
    Source/UI/Sections/Packs.cpp
    Source/UI/Archipelago.cpp
    Source/UI/ItemToasts.cpp
    Source/UI/LevelPeek.cpp
    Source/UI/PauseCarousel.cpp
    Source/UI/ItemIcons.cpp
    Source/UI/Sections/DevTools.cpp
    Source/UI/Sections/DevWindows.cpp
)
# The port's version (project() above), shown in the window title.
target_compile_definitions(SMASPort PRIVATE SMASPORT_VERSION="${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")

target_link_libraries(SMASPort PRIVATE
    $<IF:$<TARGET_EXISTS:SDL3::SDL3main>,SDL3::SDL3main,>
    imgui::imgui
    OpenGL::GL
    smas_platform
    smas_engine
    smas_archipelago
)

# The CA bundle for wss:// (curl's extract of Mozilla's roots, MPL-2.0),
# beside the executable, where UI/Archipelago.cpp looks first.
add_custom_command(TARGET SMASPort POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/ThirdParty/cacert/cacert.pem
        $<TARGET_FILE_DIR:SMASPort>
)
if(WIN32)
    add_custom_command(TARGET SMASPort POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:SMASPort>
    )
endif()

# The level and overworld editor (docs/EDITOR_PLAN.md), its own program on
# the same platform layer and Assets/ folder as the port.
add_executable(SMASEditor Source/Editor/main.cpp Source/Editor/Canvas.cpp Source/Editor/TestMarks.cpp Source/Editor/Smb3LevelEditor.cpp Source/Editor/Smb2LevelEditor.cpp Source/Editor/MapEditor.cpp Source/Editor/MusicPicker.cpp Source/Editor/LevelEditor.cpp Source/Editor/CampaignEditor.cpp Source/Editor/ReskinEditor.cpp)
target_compile_definitions(SMASEditor PRIVATE SMASPORT_VERSION="${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
target_link_libraries(SMASEditor PRIVATE
    $<IF:$<TARGET_EXISTS:SDL3::SDL3main>,SDL3::SDL3main,>
    smas_platform
    smas_engine
)
if(WIN32)
    add_custom_command(TARGET SMASEditor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:SMASEditor>
    )
endif()

# Command-line asset extraction (see Tools/ExtractAssets/main.cpp): the
# same importer the app runs at first boot, for scripted use.
add_executable(ExtractAssets Tools/ExtractAssets/main.cpp)
target_link_libraries(ExtractAssets PRIVATE smas_assets)

# Soup::Fiber's smoke test (SMB2U plan P0.1): the resume/yield contract, the
# SMB2U WaitForVBlank model, exceptions, abandonment and the stack
# high-water mark. Exits nonzero on failure.
add_executable(FiberSmoke Tools/FiberSmoke/main.cpp)
target_link_libraries(FiberSmoke PRIVATE smas_engine)

# Soup::PPU offset-per-tile (Modes 2/4/6) smoke test (SMB2U plan P0.4):
# drives the PPU through its registers and checks every screen column
# against the documented rules. Exits nonzero on failure.
add_executable(OffsetPerTileSmoke Tools/OffsetPerTileSmoke/main.cpp)
target_link_libraries(OffsetPerTileSmoke PRIVATE smas_engine)

# BG guest tags (docs/EDITOR_PLAN.md, E9 step 1): tilemap words drawn from a
# guest bank's art and colours, and the untagged picture exactly as before.
add_executable(BgGuestSmoke Tools/BgGuestSmoke/main.cpp)
target_link_libraries(BgGuestSmoke PRIVATE smas_engine)

# The hardware SMB3 needs (SMB3 plan P0.1): the re-armable raster IRQ and
# its scanline-spanning (fiber) handlers, INIDISP/BGMODE/TM per scanline,
# the WRAM port, the multiply/divide unit and the H/V counter latch --
# each checked against the documented behaviour. Exits nonzero on failure.
add_executable(RasterAndIoSmoke Tools/RasterAndIoSmoke/main.cpp)
target_link_libraries(RasterAndIoSmoke PRIVATE smas_engine)

# The SMB2U port's headless check (docs/SMB2U_PORT_PLAN.md): boots the cart,
# drives the shell into SMB2 or debug-launches it, and reports the P0 gate.
# Kept apart from Smb1PlayerProbe, which is SMB1/SMBLL's instrument.
add_executable(Smb2uProbe Tools/Smb2uProbe/main.cpp)
target_link_libraries(Smb2uProbe PRIVATE smas_engine)
if(WIN32)
    add_custom_command(TARGET Smb2uProbe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:Smb2uProbe>
    )
endif()

# The SMB3 port's headless check (docs/SMB3_PORT_PLAN.md, P0.4): runs SMB3
# through the shell or the debug launcher, asserts the P0 gate (--check),
# and dumps states for oracle_check.py, which runs the cartridge's own code
# from them. See Tools/Smb3Probe/README.md.
add_executable(Smb3Probe Tools/Smb3Probe/main.cpp)
target_link_libraries(Smb3Probe PRIVATE smas_engine)
if(WIN32)
    add_custom_command(TARGET Smb3Probe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:Smb3Probe>
    )
endif()

# The port half of the SMB1 physics compare (milestone M2f): boots the
# cart headlessly, drives 1-1 with a fixed input script and prints one
# line of player state per frame, in the same layout the Mesen-side
# smb1_player_probe.lua prints. See Tools/Smb1PlayerProbe/README.md.
add_executable(Smb1PlayerProbe Tools/Smb1PlayerProbe/main.cpp)
target_link_libraries(Smb1PlayerProbe PRIVATE smas_engine)

if(WIN32)
    add_custom_command(TARGET Smb1PlayerProbe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:Smb1PlayerProbe>
    )
endif()

# The Enhancements menu's headless check: Enhanced Save (game select's level
# choice, SMB1's furthest-level record, SMB3's cleared levels, power-up and
# re-entry), Forgiving Damage and Keep Extra Hearts, each option off and on.
add_executable(EnhancementsCheck Tools/EnhancementsCheck/main.cpp)
target_link_libraries(EnhancementsCheck PRIVATE smas_engine)
if(WIN32)
    add_custom_command(TARGET EnhancementsCheck POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:EnhancementsCheck>
    )
endif()

# The save modes and the randomizer's records (docs/RANDOMIZER_PLAN.md, R0
# and R1): seed codes and the generator's stream against a Python model,
# the record store's format, SaveData's three modes (Normal's files
# untouched) and game select's L/R switcher and record request.
add_executable(RandomizerCheck Tools/RandomizerCheck/main.cpp)
target_link_libraries(RandomizerCheck PRIVATE smas_engine smas_archipelago) # slot_data (AP1.2)
if(WIN32)
    add_custom_command(TARGET RandomizerCheck POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:RandomizerCheck>
    )
endif()

# The randomizer's catalogue as JSON for the APWorld (Randomizer/CatalogJson.h):
# writes Source/Randomizer/Catalog.json, which RandomizerCheck keeps honest.
add_executable(CatalogExport Tools/CatalogExport/main.cpp)
target_link_libraries(CatalogExport PRIVATE smas_engine)
if(WIN32)
    add_custom_command(TARGET CatalogExport POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:CatalogExport>
    )
endif()

# The content packs' check (docs/EDITOR_PLAN.md, E0): the pack format, the
# layout, and packs built from the cartridge's own levels.
# E4's music checks (docs/EDITOR_PLAN.md §8): the engine's music muted by
# its own sound-effect voice bookkeeping.
add_executable(MusicCheck Tools/MusicCheck/main.cpp)
target_link_libraries(MusicCheck PRIVATE smas_engine)

# E7 step 1's checks (docs/EDITOR_PLAN.md): the SMB3 area codec
# (Packs/Smb3Area.h) against SMB3's own level loader.
add_executable(Smb3AreaCheck Tools/Smb3AreaCheck/main.cpp)
target_link_libraries(Smb3AreaCheck PRIVATE smas_platform)
if(WIN32)
    add_custom_command(TARGET Smb3AreaCheck POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:Smb3AreaCheck>
    )
endif()

# E8 step 1's checks (docs/EDITOR_PLAN.md): the SMB2 sublevel codec
# (Packs/Smb2Area.h) against the cartridge and SMB2's own decoder.
add_executable(Smb2AreaCheck Tools/Smb2AreaCheck/main.cpp)
target_link_libraries(Smb2AreaCheck PRIVATE smas_platform)
if(WIN32)
    add_custom_command(TARGET Smb2AreaCheck POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:Smb2AreaCheck>
    )
endif()

# E5 step 1's checks (docs/EDITOR_PLAN.md): the SMB1 / The Lost Levels area
# codec (Packs/SmbArea.h) against every vanilla area and the game's own
# decoder and sprite parser.
add_executable(SmbAreaCheck Tools/SmbAreaCheck/main.cpp)
target_link_libraries(SmbAreaCheck PRIVATE smas_platform)
if(WIN32)
    add_custom_command(TARGET SmbAreaCheck POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:SmbAreaCheck>
    )
endif()

add_executable(PackCheck Tools/PackCheck/main.cpp)
target_link_libraries(PackCheck PRIVATE smas_engine)
if(WIN32)
    add_custom_command(TARGET PackCheck POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:PackCheck>
    )
endif()

# AP1's client check (docs/AP1_PLAN.md §8): Archipelago::Client against a
# mock Archipelago server (websocketpp) on localhost.
add_executable(ApClientCheck Tools/ApClientCheck/main.cpp)
set_target_properties(ApClientCheck PROPERTIES CXX_STANDARD 17)
target_link_libraries(ApClientCheck PRIVATE smas_archipelago ap_client_deps)

# The release folder (docs/RELEASE.md): `cmake --install` after building the
# windows-dist preset copies the two programs, their DLLs (vcpkg's
# X_VCPKG_APPLOCAL_DEPS_INSTALL, set by the preset, deploys them beside each
# installed executable), the CA bundle and the licence files, and nothing
# else -- no tools, no libraries, and never Assets/ (the player's own ROM).
install(TARGETS SMASPort SMASEditor RUNTIME DESTINATION .)
install(FILES $<TARGET_FILE:SDL3::SDL3> DESTINATION .)
install(FILES
    ThirdParty/cacert/cacert.pem
    LICENSE
    NOTICES.md
    Packaging/README.txt
    DESTINATION .
)

# The Archipelago world (APWorld/), for whoever hosts a multiworld: built by
# APWorld/build_apworld.py from the port's own catalogue and shipped beside
# the apps. The windows-dist preset builds the `apworld` target.
if(SMAS_PORTABLE)
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    add_custom_target(apworld
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/APWorld/build_apworld.py --dist ${CMAKE_BINARY_DIR}/apworld
        COMMENT "Building smas.apworld"
        VERBATIM
    )
    install(FILES ${CMAKE_BINARY_DIR}/apworld/smas.apworld DESTINATION .)
endif()
