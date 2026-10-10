// Levels from other games (docs/RANDOMIZER_PLAN.md §4.4, R4): SMB2U as the
// guest. Not in the cartridge; none of it runs unless Cartridge starts the
// game with StartForeignLevel.
//
// The way in is the reset (which unpacks the save buffer's world, level and
// lives: Boot::PrepareDetourLaunch put the content's there), then the
// character select as a death's return rebuilds it, but never shown: its
// screen built blank (the title's VRAM clear, then CODE_14DA0A, whose tilemap
// holds the level preview's picture), CODE_1189EC's set-up with the preview's
// graphics streamed one chunk a VBlank, and the curtain closing, which leaves
// the preview showing, lit. Then the path the select returns to: the fresh
// sublevel state, the preview and the level (CODE_11817F onwards).
//
// The way out is CODE_118B8D, which every level exit reaches: a death, a
// clear (7-2's before the ending) or a warp jar (LeaveLevel_CODE_118B8D).
//
// As a host, the preview (CODE_118921) notes a slot whose level-map entry
// names another game's level, and shows as ever (the slot's world and level).
// The level load's loop (CODE_1181A8) then plays the other game's level in
// place of the sublevel and its main loop: it asks Cartridge for it, waits
// on the fiber for the result, and leaves as SMB2U's own level would, through
// CODE_118B8D with the exit action the result stands for:
//  - cleared or cleared-boss: 3 -- the bonus chance and the next slot (or
//    world, or 7-2's ending: the slot's own);
//  - died: PlayerState07_Dead's life and action (1, or 2 on the last);
//  - quit: back to the shell.
// CODE_118B8D reports no check for it: the guest reported its own.

#include "Games/SMB2U/Game.h"

#include <utility>

#include "Core/Fiber.h"
#include "Games/Common/ForeignContent.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {


void Game::StartForeignLevel(const ForeignStart& start) {
    foreign_ = true;
    slotGuest_ = start.player.guest; // another game's character as the level's guest player (R6.4)
    foreignStart_ = start;
    foreignResult_ = ForeignResult::None;
    Init(Entry::ForeignLevel);
}

// ForeignStart::star, on the level's first frame of play: as a Starman
// collected (CODE_12E0E2's $3F and the music); a guest player's is his own
// game's, which SMB2U's timer follows (GuestPlayerWriteProxy).
void Game::ForeignStarAtStart() {
    foreignStart_.star = false;
    if (Guest::PlayerEngine* player = GuestPlayerAcquire()) {
        player->Give(Guest::Item::Star);
        return;
    }
    W8(Ram::Player_StarPowerTimer, 0x3F);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_HaveStar));
}

void Game::ForeignEnterLevel() {
    W8(Ram::Player_CurrentLifeCount, foreignStart_.lives);
    // None of the calls below is the path into a level: the registers they
    // leave (ClearVram's A = X = $80, say) must not reach the level load,
    // which indexes tables with them.
    const Regs saved = cpu_;
    // AfterTitleScreen_CODE_11815B's writes, up to the character select.
    W8(0x06BF, static_cast<uint8_t>(R8(0x06BF) + 1));
    W8(0x059E, 0x02);
    W8(0x02E6, 0xFF);
    W8(0x0217, 0x00);
    // The character (R4 unit 6), as the select would leave him. Then what a
    // death's return (CODE_118B8D) finds in RAM from the
    // first character select: the character's data and the stripe templates
    // (CODE_12FA39; CODE_14DA0A loads them again, but only after uploading the
    // preview's progress squares from them, which from zeroed RAM wrote a
    // seam down BG2), and the life counter's header and last stripe.
    W8(Ram::Player_CharacterGFXSet, CharacterGfxSet(foreignStart_.player.character));
    LoadCharacterData_CODE_12FA39();
    W8(Ram::CharacterSelect_LifeCounterStripeImage, 0x69);
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x01, 0x48);
    W8(Ram::CharacterSelect_BufferGlitchedStripeImageIndex, 0x15);
    EnableNmi_CODE_11913B();
    // The select screen, blank. The title's VRAM clear matters beyond it: the
    // level load never writes every BG1/BG2 tilemap cell, and the ones it
    // skips would keep the host's tilemaps from the machine snapshot.
    ClearVram_CODE_14F953();
    CharacterSelectScreen_CODE_14DA0A();
    // CODE_1189EC's set-up: the preview's graphics, streamed one chunk a
    // VBlank, and its palette.
    W8(Ram::Global_UploadLevelPreviewGraphicsIndex, 0x10);
    W8(0x0217, static_cast<uint8_t>(R8(0x0217) + 1));
    BufferLevelPreviewPaletteData();
    ResetColorSettings_CODE_14D194();
    ResetBGLayerPositions();
    W8(0x0636, 0xA5);
    W8(0x0404, R8(Ram::Player_CharacterGFXSet));
    W8(0x0405, R8(Ram::Level_CurrentWorld));
    while ((R16(Ram::Global_UploadLevelPreviewGraphicsIndex) & 0x00FF) != 0) {
        WaitForVBlank_Global(FBlank::Keep);
    }
    // CODE_118AB9: a choice closes the curtain over the select screen, which
    // leaves the preview showing. Still blank, so the select screen is never
    // seen.
    InitializeMode2ScreenScrolling(0x02);
    W8(Ram::Global_Layer1XPosHi, 0x01);
    do {
        WaitForVBlank_Global(FBlank::Keep);
        UpdateMode2ScreenScrollingData();
        W8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo,
           static_cast<uint8_t>(R8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo) - 1));
    } while (!(R8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo) & 0x80));
    WaitForVBlank_Global(FBlank::Keep);
    W8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo, 0x00);
    W8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo + 1, 0x00);
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
    // The character select leaves the screen lit ($0F), and the preview's
    // fade-out steps down from there, clearing a quarter of the level buffer
    // (to $40, empty) on each of its first steps: from 0 it would skip them.
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x0F);
    cpu_ = saved;
    // CODE_11817F's path on from the character select.
    ResetSublevelState_CODE_118896();
    LevelPreviewHoldAndExit_CODE_118921();
    W8(0x0547, 0xFF);
    if (foreignStart_.startHere) {
        // Not in the cartridge: the editor's "Play from here" (ForeignStart):
        // the level begins in the sublevel and on the page asked for, with
        // its own start's entrance (0), and its checkpoint there.
        const uint8_t sublevel = foreignStart_.startArea, page = static_cast<uint8_t>(foreignStart_.startX >> 8);
        W8(Ram::Level_CurrentSublevelOfLevel, sublevel);
        W8(Ram::Player_CheckpointSublevel, sublevel);
        W8(0x0535, page);
        W8(Ram::Player_CheckpointScreen, page);
    }
    LoadLevel_CODE_1181A8(); // the level; it never returns here
}

ForeignPlayer Game::ForeignPlayerNow() const {
    // SMB2U keeps no power-up between levels: its extra hearts are the
    // level's (Keep Extra Hearts aside).
    return {CharacterGfxSet(R8(Ram::Player_CharacterGFXSet)), 0};
}

ForeignResult Game::TakeForeignResult() {
    if (!foreign_) {
        return ForeignResult::None;
    }
    if (exitToShellRequested_) {
        exitToShellRequested_ = false;
        return ForeignResult::Quit;
    }
    const ForeignResult result = foreignResult_;
    foreignResult_ = ForeignResult::None;
    return result;
}

void Game::EndForeignLevel(ForeignResult result) {
    foreignResult_ = result;
    for (;;) {
        Soup::Fiber::YieldToHost();
    }
}

void Game::HostNoteForeignSlot() {
    hostSlot_.reset();
    if (!RandoLevelShuffleOn() || rando_.inContent) {
        return;
    }
    const uint8_t slot = R8(Ram::Level_CurrentLevel);
    if (slot < options_.levelMap.size()) {
        hostSlot_ = ForeignRequestFor(options_.levelMap[slot], R8(Ram::Player_CurrentLifeCount), slot);
    }
}

void Game::HostPlayForeignLevel() {
    hostResult_ = ForeignResult::None;
    SaveBeforeForeignLevel(bus_, [this] { SaveGame(); }); // the run, saved (Foreign.h)
    hostRequest_ = hostSlot_;
    while (hostResult_ == ForeignResult::None) {
        Soup::Fiber::YieldToHost(); // Cartridge runs it; the result comes back here
    }
    uint8_t action = 0x03;
    switch (std::exchange(hostResult_, ForeignResult::None)) {
        case ForeignResult::Died:
            action = 0x01;
            if (Dec8(Ram::Player_CurrentLifeCount) == 0) ++action;
            ++deaths_; // DeathLink: the host takes the life, so the host counts it
            break;
        case ForeignResult::Quit:
            ExitToShell();
            break;
        default:
            break;
    }
    W8(Ram::Level_ExitLevelAction, action);
}

} // namespace Games::SMB2U
