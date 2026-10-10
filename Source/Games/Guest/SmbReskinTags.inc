// A content pack's banked metatiles (docs/EDITOR_PLAN.md, E9; Games/Common/
// LevelSource.h's GfxPatchSet), shared by SMB1 and The Lost Levels:
// each frame of a level, every cell on screen whose metatile the area's
// reskin banks has its BG1 tilemap words tagged with the reskin's pages
// (Soup::PPU::SetBgGuestTags), so they draw tiles past VRAM. Included once
// by each game's Randomizer.cpp beside SmbPickups.inc, inside its namespace.
//
// BG1 holds the Map16 ring as the check tints read it (SmbPickups.inc):
// absolute column C's metatiles at map tile column (2C) & 63, row r at tile
// row 4 + 2r. A cell is tagged while the ring holds its column and the
// column is on screen. Not in the cartridge: with no banked metatile no tag
// is ever set.

void Game::ReskinBootGraphics() {
    // (As the boot's three DMAs: $4000, $4000 and $800 bytes.)
    const std::array<std::pair<uint32_t, uint32_t>, 3> uploads{{
        {kROM_GFX_FG_GlobalTiles, 0x1000},
        {kROM_GFX_Sprite_GlobalTiles, 0x6000},
        {kROM_GFX_Layer3, 0x5000},
    }};
    const std::array<size_t, 3> sizes{0x4000, 0x4000, 0x0800};
    std::vector<uint8_t> bytes;
    for (size_t i = 0; i < uploads.size(); ++i) {
        bytes.resize(sizes[i]);
        for (size_t k = 0; k < sizes[i]; ++k) bytes[k] = bus_.Read8(uploads[i].first + static_cast<uint32_t>(k));
        ppu_.WriteVramBytes(uploads[i].second * 2, bytes.data(), bytes.size());
    }
    reskinBoot_ = reskin_.get();
}

void Game::UpdateReskinTags() {
    std::vector<Soup::PPU::BgGuestTag> tags;
    if (reskin_ && !reskin_->banked.empty() && gameMode_ == 0x01 && currentState_ >= 0x02) {
        const int left = layer1XPosHi_ * 256 + unknownRAM071C_;
        const int firstVisible = left / 16, lastVisible = (left + 255) / 16;
        const int next = (unknownRAM0725_ << 4) | (unknownRAM0726_ & 0x0F);
        const int step = unknownRAM071F_;
        const int laid = (step >= 1 && step <= 7 && step != 4) ? 1 : 0;
        const int ringFirst = next - 32 + laid, ringLast = next - 1 + laid;
        for (int column = std::max(firstVisible, ringFirst); column <= std::min(lastVisible, ringLast); ++column) {
            if (column < 0) continue;
            for (int row = 0; row <= 12; ++row) {
                const int cell = ((column >> 4) & 1) * 0xD0 + (column & 0x0F) + row * 0x10;
                const auto it = reskin_->banked.find(levelDataMap16_[cell]);
                if (it == reskin_->banked.end()) continue;
                for (int k = 0; k < 4; ++k) {
                    const uint8_t page = it->second[static_cast<size_t>(k)];
                    if (page == 0) continue;
                    const uint16_t word = ppu_.BgTilemapWordAddress(0, (column * 2 + (k & 1)) & 63, 4 + row * 2 + (k >> 1));
                    tags.push_back({word, static_cast<uint8_t>(Games::kPackBankFirst + page - 1)});
                }
            }
        }
    }
    if (!tags.empty() || reskinTagsSent_) ppu_.SetBgGuestTags(tags);
    reskinTagsSent_ = !tags.empty();
}

// E9 step 4: a reskin's skinned sprites. Each frame, from ResetSpriteOAM
// on, the OAM entries each sprite slot writes (OAM before and after
// ProcessNormalSprite, compared) take the OBJ page its sprite ID ($1C) is
// skinned with; the tags go to the PPU with the OAM (UploadOAMAndGraphics),
// and the pages are built for the game's OBSEL. Not in the cartridge: with
// no sprite page none of this runs.

void Game::SkinBeginSpriteFrame() {
    skinLive_ = reskin_ && !reskin_->objPages.empty();
    if (skinLive_) skinTags_.fill(0);
}

void Game::SkinBeforeSlot() {
    if (!skinLive_) return;
    for (uint32_t i = 0; i < skinOamBefore_.size(); ++i) skinOamBefore_[i] = bus_.Read8(kOAMBuffer + i);
}

void Game::SkinAfterSlot(uint8_t slot) {
    if (!skinLive_) return;
    const uint8_t page = reskin_->spriteSkins[SlotRead(kRAM_NorSpr_SpriteID, slot)];
    if (page == 0) return;
    const uint8_t bank = static_cast<uint8_t>(reskin_->ObjPageBank(page));
    for (uint32_t e = 0; e < 128; ++e) {
        for (uint32_t b = 0; b < 4; ++b) {
            if (bus_.Read8(kOAMBuffer + e * 4 + b) != skinOamBefore_[e * 4 + b]) {
                skinTags_[e] = bank;
                break;
            }
        }
    }
}

void Game::SkinSendTags() {
    if (skinLive_) {
        const uint8_t obsel = ppu_.DebugBG().obsel;
        if (skinPagesFor_ != reskin_.get() || skinObsel_ != obsel) {
            Games::InstallObjPages(ppu_, *reskin_, obsel);
            skinPagesFor_ = reskin_.get();
            skinObsel_ = obsel;
        }
        ppu_.SetObjGuestTags(skinTags_);
        skinTagsSent_ = true;
    } else if (skinTagsSent_) {
        ppu_.ClearObjGuestTags();
        skinTagsSent_ = false;
    }
}
