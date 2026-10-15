// The PlayerEngine for SMB1's or The Lost Levels' Mario and Luigi (Player.h,
// R6.3): a second copy of the game on a machine of its own, as the guest
// enemies' SmbEngine.cpp has, stepped through Game's guest player engine
// (Games/Guest/SmbPlayerGuest.inc).

#include <memory>
#include <vector>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/Guest/Player.h"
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
class SmbPlayerEngine final : public PlayerEngine {
public:
    SmbPlayerEngine(uint8_t game, uint8_t character, Soup::Bus& hostBus, Soup::PPU& hostPpu)
        : bank_(PlayerBankFor(game)), hostPpu_(hostPpu), machine_(std::make_unique<Machine>()) {
        machine_->bus.CopyRomFrom(hostBus);
        // The shell's settings his code reads from SRAM (the controller type,
        // ApplyControllerTypeRemap's): the host's whole SRAM.
        machine_->bus.AllocateSRAM(hostBus.SRAMSize());
        for (uint32_t i = 0; i < hostBus.SRAMSize(); ++i) {
            machine_->bus.Write8(0x700000 + i, hostBus.Read8(0x700000 + i));
        }
        game_ = std::make_unique<GameT>(machine_->bus, machine_->ppu, machine_->apu, machine_->input, machine_->irq);
        game_->GuestPlayerEngineInit(character);
        game_->GuestGraphics(vram_, colors_);
    }

    void Begin(uint8_t powerUp, uint8_t frameCounter) override { game_->GuestPlayerEngineBegin(powerUp, frameCounter); }
    void Place(int x, int y, bool facingRight, const PlayerHostView& view, PlaceStyle style) override {
        game_->GuestPlayerEnginePlace(x, y, facingRight, view, style);
    }
    void Step(const PlayerHostView& view) override { game_->GuestPlayerEngineStep(view); }
    void PushX(int x, bool stop) override { game_->GuestPlayerEnginePushX(x, stop); }
    void FollowCamera(const PlayerHostView& view) override { game_->GuestPlayerEngineFollowCamera(view); }
    void SetPowerUp(uint8_t powerUp) override { game_->GuestPlayerEngineSetPowerUp(powerUp); }
    bool Hurt() override { return game_->GuestPlayerEngineHurt(); }
    void Bounce() override { game_->GuestPlayerEngineBounce(); }
    void Give(Item item) override { game_->GuestPlayerEngineGive(item); }
    void AttackUsed(int id) override { game_->GuestPlayerEngineAttackUsed(id); }
    void Spring(bool tall) override { game_->GuestPlayerEngineSpring(tall); }
    // SMB1's player carries nothing.
    void SetCarrying(bool) override {}
    Cell CarryPosition() const override { return {}; }
    void KickPose() override {}
    void Ride(int x, int y) override { game_->GuestPlayerEngineRide(x, y); }
    void HitCeiling() override { game_->GuestPlayerEngineHitCeiling(); }
    PlayerState State() const override { return game_->GuestPlayerEngineState(); }
    void Draw(std::vector<Soup::PPU::GuestObj>& out) override {
        game_->GuestPlayerEnginePose(vram_.data(), colors_.data());
        hostPpu_.SetGuestBank(bank_, vram_.data(), colors_.data(), true);
        game_->GuestPlayerEngineObjs(out, bank_);
    }
    uint8_t PowerUp() const override { return game_->GuestPlayerEnginePowerUp(); }
    uint8_t DebugPeek(uint32_t address) const override { return game_->GuestPlayerEnginePeek(address); }
    bool DebugSelfCheck() override { return game_->GuestPlayerEngineSelfCheck(); }

private:
    uint8_t bank_;
    Soup::PPU& hostPpu_;
    std::unique_ptr<Machine> machine_;
    std::unique_ptr<GameT> game_;
    std::vector<uint8_t> vram_, colors_;
};

} // namespace

std::unique_ptr<PlayerEngine> MakeSmbPlayerEngine(uint8_t game, uint8_t character, Soup::Bus& hostBus, Soup::PPU& ppu) {
    if (game == kSmbll) {
        return std::make_unique<SmbPlayerEngine<SMBLL::Game>>(game, character, hostBus, ppu);
    }
    return std::make_unique<SmbPlayerEngine<SMB1::Game>>(game, character, hostBus, ppu);
}

} // namespace Games::Guest
