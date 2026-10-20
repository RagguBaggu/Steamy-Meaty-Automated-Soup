#include "Games/SMAS/PauseCarousel.h"

#include "Core/Input.h"
#include "Games/SMAS/Cartridge.h"
#include "Randomizer/Items.h"
#include "Randomizer/Record.h"

namespace Games::SMAS {

void UsePauseItem(Cartridge& cart, Randomizer::PauseCarousel& carousel, uint16_t kind) {
    carousel.Queue(cart.ActiveGameX2(), kind);
    cart.PlayPauseSound(PauseSound::Use);
}

PauseCarouselView ServicePauseCarousel(Cartridge& cart, Randomizer::Store& store, int file,
                                       Randomizer::PauseCarousel& carousel, uint16_t pressed, bool askSuits) {
    PauseCarouselView view;
    const uint8_t gameX2 = cart.ActiveGameX2();
    while (!carousel.Pending().empty()) {
        const Randomizer::PauseCarousel::Waiting w = carousel.Pending().front();
        if (w.gameX2 != gameX2) {
            carousel.ClearPending();
            break;
        }
        if (!cart.ApplyPauseItem(w.kind)) break;
        store.AddInventory(file, w.kind, -1);
        carousel.PopFront();
    }

    view.player = cart.PauseCarouselPlayer();
    if (!view.player) return view;
    const Randomizer::GameItemOptions caps =
        Randomizer::ItemOptionsFor(Randomizer::UnlocksFrom(store.ArchipelagoItems(file)), view.player->game);
    auto count = [&](uint16_t kind) { return static_cast<int>(store.InventoryCount(file, kind)); };
    view.entries = carousel.Entries(*view.player, count, caps);
    if (!view.entries.empty()) {
        const int step = (pressed & Soup::Input::kR) ? 1 : (pressed & Soup::Input::kL) ? -1 : 0;
        if (carousel.Step(view.entries, view.player->game, step)) cart.PlayPauseSound(PauseSound::Move);
        const int at = carousel.Cursor(view.entries, view.player->game);
        if ((pressed & Soup::Input::kA) && at >= 0) {
            const Randomizer::PauseCarousel::Entry e = view.entries[static_cast<size_t>(at)];
            if (e.verdict != Randomizer::PauseVerdict::Use) {
                cart.PlayPauseSound(PauseSound::Refuse);
            } else if (askSuits && Randomizer::PauseUseWarns(e.kind, carousel.Projected(*view.player))) {
                view.ask = e.kind;
            } else {
                UsePauseItem(cart, carousel, e.kind);
                view.entries = carousel.Entries(*view.player, count, caps); // the count shown, less the use
            }
        }
    }
    view.cursor = carousel.Cursor(view.entries, view.player->game);
    return view;
}

} // namespace Games::SMAS
