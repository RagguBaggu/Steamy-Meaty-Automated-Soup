// The guests of the level being played (Guest.h).

#include "Games/Guest/Guest.h"
#include "Games/Guest/Player.h"

#include <algorithm>

#include "Core/Bus.h"

namespace Games::Guest {

Director::Director(Soup::Bus& hostBus, Soup::PPU& ppu) : hostBus_(hostBus), ppu_(ppu) {}

Director::~Director() = default;

bool Director::Available(uint8_t game) {
    return game < kGameCount;
}

PlayerEngine* Director::PlayerFor(uint8_t game, uint8_t character) {
    if (game >= kGameCount || character > (game == kSmb2u ? 3 : 1)) {
        return nullptr;
    }
    auto& player = players_[game][character];
    if (!player) {
        player = game == kSmb3    ? MakeSmb3PlayerEngine(hostBus_, ppu_, character)
                 : game == kSmb2u ? MakeSmb2uPlayerEngine(hostBus_, ppu_, character)
                                  : MakeSmbPlayerEngine(game, character, hostBus_, ppu_);
    }
    return player.get();
}

bool Director::Identify(const PlayerEngine* player, uint8_t& game, uint8_t& character) const {
    for (uint8_t g = 0; g < kGameCount; ++g) {
        for (uint8_t c = 0; c < 4; ++c) {
            if (player != nullptr && players_[g][c].get() == player) {
                game = g;
                character = c;
                return true;
            }
        }
    }
    return false;
}

Engine* Director::EngineFor(uint8_t game) {
    if (game >= kGameCount || !Available(game)) {
        return nullptr;
    }
    if (!engines_[game]) {
        switch (game) {
            case kSmb2u: engines_[game] = MakeSmb2uEngine(hostBus_, ppu_); break;
            case kSmb3: engines_[game] = MakeSmb3Engine(hostBus_, ppu_); break;
            default: engines_[game] = MakeSmbEngine(game, hostBus_, ppu_); break;
        }
    }
    return engines_[game].get();
}

bool Director::Near(const Pending& p, const HostView& view) const {
    return p.x >= view.cameraX - 0x10 - kSpawnMargin && p.x <= view.cameraX + 0x100 + kSpawnMargin;
}

bool Director::Spawn(uint8_t game, uint8_t id, int x, int y, uint32_t cookie, const HostView& view) {
    Engine* engine = EngineFor(game);
    if (engine == nullptr) {
        return false;
    }
    const Pending p{game, id, x, y, cookie};
    if (!Near(p, view)) {
        pending_.push_back(p);
        return true;
    }
    return engine->Spawn(id, x, y, cookie, view);
}

void Director::Step(const HostView& view, Events& events) {
    // Held spawns whose entries have come near the screen, or that the
    // camera has left behind.
    for (size_t i = 0; i < pending_.size();) {
        const Pending& p = pending_[i];
        if (p.x < view.cameraX - 0x40) {
            events.despawned.push_back({p.cookie, true});
        } else if (!Near(p, view)) {
            ++i;
            continue;
        } else if (Engine* engine = EngineFor(p.game); engine == nullptr || !engine->Spawn(p.id, p.x, p.y, p.cookie, view)) {
            events.despawned.push_back({p.cookie, true}); // no room: its entry may come back
        }
        pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    std::vector<Attack> hazards;
    std::vector<Attack> current[kGameCount];
    for (size_t g = 0; g < kGameCount; ++g) {
        Engine* engine = engines_[g].get();
        if (engine == nullptr || engine->Empty()) continue;
        // One game's kicked shell knocks over another's guests, as the host's
        // own shells do (a tester's report, 2026-10-19: in SMB2's and SMB3's
        // levels they passed through each other). Its own game's are its
        // engine's to collide.
        bool others = false;
        for (size_t o = 0; o < kGameCount && !others; ++o) others = o != g && !hazards_[o].empty();
        // His hands hold one guest at a time: while another engine's is in
        // them, this one's cannot be picked up.
        bool handsFull = false;
        for (size_t o = 0; o < kGameCount && !handsFull; ++o) handsFull = o != g && engines_[o] && engines_[o]->Holding();
        const size_t despawnedBefore = events.despawned.size();
        if (others || (handsFull && view.player.wantsCarry)) {
            HostView withShells = view;
            if (handsFull) withShells.player.wantsCarry = false;
            int id = kHazardId;
            for (size_t o = 0; o < kGameCount; ++o) {
                if (o == g) continue;
                for (Attack a : hazards_[o]) {
                    a.id = id++;
                    withShells.attacks.push_back(a);
                }
            }
            engine->Step(withShells, events);
        } else {
            engine->Step(view, events);
        }
        for (size_t d = despawnedBefore; d < events.despawned.size(); ++d) debugKilledBy_[g] += events.despawned[d].offscreen ? 0 : 1;
        engine->Hazards(current[g]);
        hazards.insert(hazards.end(), current[g].begin(), current[g].end());
    }
    for (size_t g = 0; g < kGameCount; ++g) hazards_[g] = std::move(current[g]);
    for (const Despawn& d : events.despawned) debugKilled_ += d.offscreen ? 0 : 1;
    events.attacksUsed.erase(std::remove_if(events.attacksUsed.begin(), events.attacksUsed.end(),
                                            [](int id) { return id >= kHazardId; }),
                             events.attacksUsed.end());
    // A guest's shell against the host's own enemies.
    for (const Attack& h : hazards) {
        for (const HostEnemy& e : view.enemies) {
            if (h.x > e.x + e.width || h.x + h.width < e.x || h.y > e.y + e.height || h.y + h.height < e.y) continue;
            if (std::find(events.enemiesHit.begin(), events.enemiesHit.end(), e.id) == events.enemiesHit.end()) {
                events.enemiesHit.push_back(e.id);
            }
        }
    }
}

void Director::Present() {
    std::vector<Soup::PPU::GuestObj> objs;
    if (shownPlayer_ != nullptr) {
        shownPlayer_->Draw(objs); // in front of the guest enemies
        if (playerWrapsX_) {
            const size_t drawn = objs.size();
            for (size_t i = 0; i < drawn; ++i) {
                Soup::PPU::GuestObj o = objs[i];
                const int width = o.large ? 16 : 8;
                if (o.x + width > 256) {
                    o.x = static_cast<int16_t>(o.x - 256);
                } else if (o.x < 0) {
                    o.x = static_cast<int16_t>(o.x + 256);
                } else {
                    continue;
                }
                objs.push_back(o);
            }
        }
    }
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

void Director::Hide() {
    if (presented_) {
        ppu_.ClearGuestObjs();
        presented_ = false;
    }
}

void Director::Clear() {
    pending_.clear();
    for (auto& h : hazards_) h.clear();
    shownPlayer_ = nullptr;
    playerWrapsX_ = false;
    for (auto& engine : engines_) {
        if (engine) {
            engine->Clear();
        }
    }
    ppu_.ClearGuestObjs();
    presented_ = false;
}

bool Director::Empty() const {
    if (!pending_.empty()) return false;
    for (const auto& engine : engines_) {
        if (engine && !engine->Empty()) {
            return false;
        }
    }
    return true;
}

int SlopeFloor(const HostView& view, int x, int y) {
    if (!view.slopeAt) return -1;
    const int slope = view.slopeAt(x, y);
    if (slope >= 0) return slope;
    auto solid = [&view](int px, int py) {
        const Tile t = view.tileAt(px, py);
        return t == Tile::Solid || t == Tile::Top;
    };
    if (solid(x, y) && !solid(x, y - 0x10) && (view.slopeAt(x - 0x10, y) >= 0 || view.slopeAt(x + 0x10, y) >= 0)) {
        return y & ~0x0F;
    }
    return -1;
}

} // namespace Games::Guest
