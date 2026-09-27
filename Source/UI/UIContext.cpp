#include "UI/UIContext.h"

#include "Games/SMAS/Cartridge.h"

namespace UI {

Games::SMAS::Cartridge* UIContext::Cart() const {
    return (cart && cart->has_value()) ? &**cart : nullptr;
}

GameID UIContext::ActiveGame() const {
    const Games::SMAS::Cartridge* c = Cart();
    return c ? GameIDFromGameX2(c->ActiveGameX2()) : GameID::None;
}

} // namespace UI
