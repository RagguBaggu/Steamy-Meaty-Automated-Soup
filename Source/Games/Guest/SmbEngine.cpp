// The Engine for SMB1 or The Lost Levels as a guest (Guest.h): a second
// copy of the game on a machine of its own -- a Soup::Bus with the
// cartridge's ROM copied in, and the devices Game's constructor takes but
// its sprite code never touches -- stepped through Game's guest mode
// (Games/Guest/SmbGuest.inc).

#include <array>
#include <memory>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/Guest/Guest.h"
#include "Games/SMB1/Game.h"
#include "Games/SMBLL/Game.h"

namespace Games::Guest {

namespace {

struct Machine {
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Soup::Input input;
    Soup::IRQ irq;
};

template <class GameT>
class SmbEngine final : public Engine {
public:
    SmbEngine(uint8_t game, Soup::Bus& hostBus, Soup::PPU& hostPpu)
        : bank_(BankFor(game)), machine_(std::make_unique<Machine>()) {
        machine_->bus.CopyRomFrom(hostBus);
        game_ = std::make_unique<GameT>(machine_->bus, machine_->ppu, machine_->apu, machine_->input, machine_->irq);
        game_->GuestInitialize();
        std::vector<uint8_t> vram, colors;
        game_->GuestGraphics(vram, colors);
        hostPpu.SetGuestBank(bank_, vram.data(), colors.data(), true); // the Director's: kept through a detour's restore
    }

    bool Spawn(uint8_t id, int x, int y, uint32_t cookie, const HostView& view) override {
        const int slot = game_->GuestSpawn(id, x, y, view);
        if (slot < 0 || slot >= static_cast<int>(cookies_.size())) {
            return false;
        }
        cookies_[static_cast<size_t>(slot)] = cookie;
        live_[static_cast<size_t>(slot)] = true;
        lastX_[static_cast<size_t>(slot)] = x;
        return true;
    }

    void Step(const HostView& view, Events& events) override {
        game_->GuestStep(view, events);
        for (uint8_t slot = 0; slot < live_.size(); ++slot) {
            if (!live_[slot]) continue;
            if (game_->GuestSlotLive(slot)) {
                lastX_[slot] = game_->GuestSlotX(slot);
                continue;
            }
            // Gone: off either side of the screen (CullSpriteOffCamera's
            // margins), or killed where it stood.
            live_[slot] = false;
            const bool offscreen = lastX_[slot] < view.cameraX - 0x30 || lastX_[slot] > view.cameraX + 0x100 + 0x30;
            events.despawned.push_back({cookies_[slot], offscreen});
        }
    }

    void Draw(std::vector<Soup::PPU::GuestObj>& out) override { game_->GuestDraw(out, bank_); }
    void Hazards(std::vector<Attack>& out) override { game_->GuestHazards(out); }
    bool Holding() const override { return game_->GuestHolding(); }

    void Clear() override {
        game_->GuestClear();
        live_.fill(false);
    }

    bool Empty() const override {
        for (bool live : live_) {
            if (live) return false;
        }
        return true;
    }

private:
    uint8_t bank_;
    std::unique_ptr<Machine> machine_;
    std::unique_ptr<GameT> game_;
    std::array<uint32_t, 8> cookies_{};
    std::array<bool, 8> live_{};
    std::array<int, 8> lastX_{};
};

} // namespace

std::unique_ptr<Engine> MakeSmbEngine(uint8_t game, Soup::Bus& hostBus, Soup::PPU& ppu) {
    if (game == kSmbll) {
        return std::make_unique<SmbEngine<SMBLL::Game>>(game, hostBus, ppu);
    }
    return std::make_unique<SmbEngine<SMB1::Game>>(game, hostBus, ppu);
}

} // namespace Games::Guest
