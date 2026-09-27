// The guests of the level being played (Guest.h).

#include "Games/Guest/Guest.h"

#include "Core/Bus.h"

namespace Games::Guest {

Director::Director(Soup::Bus& hostBus, Soup::PPU& ppu) : hostBus_(hostBus), ppu_(ppu) {}

Director::~Director() = default;

bool Director::Available(uint8_t game) {
    return game == kSmb1 || game == kSmbll;
}

Engine* Director::EngineFor(uint8_t game) {
    if (game >= kGameCount || !Available(game)) {
        return nullptr;
    }
    if (!engines_[game]) {
        engines_[game] = MakeSmbEngine(game, hostBus_, ppu_);
    }
    return engines_[game].get();
}

bool Director::Spawn(uint8_t game, uint8_t id, int x, int y, uint32_t cookie, const HostView& view) {
    Engine* engine = EngineFor(game);
    return engine != nullptr && engine->Spawn(id, x, y, cookie, view);
}

void Director::Step(const HostView& view, Events& events) {
    for (auto& engine : engines_) {
        if (engine && !engine->Empty()) {
            engine->Step(view, events);
        }
    }
}

void Director::Present() {
    std::vector<Soup::PPU::GuestObj> objs;
    for (auto& engine : engines_) {
        if (engine && !engine->Empty()) {
            engine->Draw(objs);
        }
    }
    if (objs.empty()) {
        if (presented_) {
            ppu_.ClearGuestObjs();
            presented_ = false;
        }
        return;
    }
    ppu_.SetGuestObjs(objs);
    presented_ = true;
}

void Director::Clear() {
    for (auto& engine : engines_) {
        if (engine) {
            engine->Clear();
        }
    }
    ppu_.ClearGuestObjs();
    presented_ = false;
}

bool Director::Empty() const {
    for (const auto& engine : engines_) {
        if (engine && !engine->Empty()) {
            return false;
        }
    }
    return true;
}

} // namespace Games::Guest
