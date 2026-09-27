#pragma once

// The level engine, register level (M4 on): CODE_23BFA7, the player's
// frame -- the first frame's placement, the controls, the four physics
// modes (ground, water, the Kuribo's shoe, climbing), the tile collision,
// the power-ups and their transformations, the tail and the P-meter, the
// death, the pipes and doors -- and CODE_20E237, the player's drawing
// (CODE_22E000 picks the graphics, then the OAM).
//
// M5's sprites join the same class: the player and the sprites call into
// each other throughout (holding a shell, the throw blocks, the bank-$27
// helpers the sprites share), so they are one unit, not two.
//
// Translated at register level, like LevelLoader (see LevelLoader.h for the
// style, RegisterMachine.h for the helpers, including DiscardCallerReturn()
// for the routines that end `PLA / PLA / RTS`). Game calls it through Run()
// once a frame from the level loop; `Smb3Probe --oracle-player` checks it
// against the cartridge's code frame by frame along scripted trajectories.

#include <cstdint>

#include "Games/SMB3/RegisterMachine.h"

namespace Soup {
class Bus;
}

namespace Games::SMB3 {

class LevelEngine : public RegisterMachine {
public:
    explicit LevelEngine(Soup::Bus& bus) : RegisterMachine(bus, "LevelEngine") {}

    // `JSL`/`JSR routine` as main code calls it: 8-bit A/X/Y, D = 0, DB =
    // $21. `address` is any routine in LevelEngineRoutines.inc (SMAS (USA)
    // address; CODE_23BFA7 is the level loop's); returns false for an
    // address it does not know.
    bool Run(uint32_t address, uint8_t entryA, uint8_t entryX, uint8_t entryY);
    // The X Run() left: the spade intro's glitched JSR reads it.
    uint16_t RegX() const { return x; }
    // Game::Options::enhancedSave, for CODE_238BA7: a cleared level panel
    // can be entered again. Game sets it on the engines it runs; every
    // other LevelEngine keeps the cartridge's behaviour.
    bool enhancedSaveReentry = false;
    // The randomizer's GuGFX (Game::EngineSlotHook): called before and after
    // each normal (kind 0) and extended (kind 1) sprite slot's routines, so
    // the OAM entries a slot writes can be told apart. Null for every
    // engine but the ones Game runs with the enemy shuffle on.
    using SlotHook = void (*)(void* context, uint8_t kind, uint8_t slot, bool after);
    void SetSlotHook(SlotHook hook, void* context) {
        slotHook_ = hook;
        slotContext_ = context;
    }

    // Guest enemies (Game::EngineSpawnHook): asked where the spawner is about
    // to put an ordinary list entry into a slot (CODE_299BB7, or CODE_299E3F
    // in a vertical level), with the entry's ID offset in the list; true
    // means a guest took the entry, which is then marked spawned without a
    // slot. Null for every engine but the ones Game runs with guests on.
    // Guest mode (GuestEngine.cpp): CODE_27A4C7's hurt and CODE_27A547's
    // death are the host's, so with this set they only report.
    struct GuestReport {
        bool hurt = false;
        bool killed = false;
    };
    void SetGuestReport(GuestReport* report) { guestReport_ = report; }
    using SpawnHook = bool (*)(void* context, uint16_t idOffset, bool vertical);
    void SetSpawnHook(SpawnHook hook, void* context) {
        spawnHook_ = hook;
        spawnContext_ = context;
    }

private:
    GuestReport* guestReport_ = nullptr;
    SpawnHook spawnHook_ = nullptr;
    void* spawnContext_ = nullptr;
    bool SpawnHookCall(bool vertical) {
        return spawnHook_ != nullptr && spawnHook_(spawnContext_, static_cast<uint16_t>(y - 1), vertical);
    }
    SlotHook slotHook_ = nullptr;
    void* slotContext_ = nullptr;
    void SlotHookCall(uint8_t kind, bool after) {
        if (slotHook_ != nullptr) slotHook_(slotContext_, kind, static_cast<uint8_t>(x), after);
    }

#include "Games/SMB3/LevelEngineRoutines.inc"
};

} // namespace Games::SMB3
