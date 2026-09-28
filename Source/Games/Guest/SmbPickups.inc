// The check catalogue's coins and blocks (Randomizer/Checks.h, plan §9
// AP0), shared by SMB1 and The Lost Levels: the report a pickup makes, and
// the scanner's way into an area. Included once by each game's
// Randomizer.cpp, inside its namespace; it uses only members both games
// name alike (and, for The Lost Levels, kPickupHardMode).
//
// A pickup is named by where it sits: the area it was loaded as
// (pickupArea_, noted by LoadLevelHeader, since a sprite-list entry can
// rewrite $0750 to the next pipe's area mid-level), its absolute column
// (page * 16 + column) and its row (0 = Y $20). The probe that found a coin
// or the block the player's head hit records the column and row
// (ProbeLevelTile's lastProbeColumn_/lastProbeRow_); the scanner reads the
// same Map16 ring the probes read, so both sides agree on every key.

void Game::ReportPickup(Randomizer::CheckKind kind, int column, int row) {
    if (!options_.reportChecks || column < 0 || row < 0) {
        return;
    }
    const uint16_t position = static_cast<uint16_t>(((column & 0x7FF) << 4) | (row & 0x0F));
    // LoadLevelHeader reads only the area's type and index (bits 0-6): bit 7
    // does not change the area, so it is not part of the key.
    checks_.push_back(Randomizer::PickupLocation(kPickupGame, kind, static_cast<uint8_t>(pickupArea_ & 0x7F), position,
                                                 pickupVariant_));
}

void Game::DebugEnterArea(uint8_t area, uint8_t world, uint8_t level, uint8_t display, bool hard) {
    // As a pipe or a vine leads into an area: $0750 set, the level state
    // restarted (Level_State00 rebuilds the area from it), from its first
    // screen. The hidden 1-up blocks are laid only when earned: here they
    // always are, so a scan sees them.
    currentWorld_ = world;
    currentLevel_ = level;
    currentLevelNumberDisplay_ = display;
    sublevelIDAndTileset_ = area;
    triggeredScreenExitFlag_ = 0x00;
    currentStartingScreen_ = 0x00;
    canFindHidden1upFlag_ = 0x01;
    DebugSetHardMode(hard);
    FadeOutAndRestartState();
}

uint16_t Game::DebugPipelineColumn() const {
    // The next column the pipeline will lay: $0725 * 16 + $0726.
    return static_cast<uint16_t>((unknownRAM0725_ << 4) | (unknownRAM0726_ & 0x0F));
}

uint8_t Game::DebugPipelineRingSlot() const { return unknownRAM06A0_; }

// Archipelago's item-class colours (Randomizer/CheckTints.h). BG1 is a
// 64x32 map at VRAM $0000 (BG1SC $01) holding the Map16 ring: absolute
// column C's metatiles sit at map tile column (2C) & 63, and row r (Y $20 +
// r * 16) at tile row 4 + 2r -- the column stripe's four blank status-bar
// rows first. A pickup is tinted while the ring holds its column, its
// column is on screen, and its cell still holds the tile the scan found (a
// coin taken or a block hit changes it).
void Game::UpdateCheckTints() {
    if (options_.itemClasses && gameMode_ == 0x01 && currentState_ >= 0x02) {
        const int left = layer1XPosHi_ * 256 + unknownRAM071C_;
        const int firstVisible = left / 16, lastVisible = (left + 255) / 16;
        // The ring holds the 32 columns before the next one to decode, one
        // further on while a laid column waits for its advance step.
        const int next = (unknownRAM0725_ << 4) | (unknownRAM0726_ & 0x0F);
        const int step = unknownRAM071F_;
        const int laid = (step >= 1 && step <= 7 && step != 4) ? 1 : 0;
        const int ringFirst = next - 32 + laid, ringLast = next - 1 + laid;
        for (const Randomizer::Pickup& pk :
             Randomizer::PickupsInArea(kPickupGame, static_cast<uint8_t>(pickupArea_ & 0x7F), pickupVariant_)) {
            const int column = pk.position >> 4, row = pk.position & 0x0F;
            if (column < firstVisible || column > lastVisible || column < ringFirst || column > ringLast || row > 12) {
                continue;
            }
            const int cell = ((column >> 4) & 1) * 0xD0 + (column & 0x0F) + row * 0x10;
            if (levelDataMap16_[cell] != pk.tile) {
                continue;
            }
            checkTints_.AddMetatile(ppu_, 0, (column * 2) & 63, 4 + row * 2, options_.itemClasses(pk.Id()));
        }
    }
    checkTints_.Commit(ppu_);
}
