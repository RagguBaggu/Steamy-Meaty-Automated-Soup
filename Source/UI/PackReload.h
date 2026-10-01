// Live reload's question (docs/EDITOR_PLAN.md §4): the pack in use changed on
// disk while a Custom-mode game was playing its levels. A small window at the
// top of the game picture offers to reload it, which restarts at the title
// (UIContext::reloadPack), or to wait; leaving the game by itself reloads it
// too. Drawn over the game, menu open or not; F1 does not hide it.

#pragma once

namespace UI {

struct UIContext;

void DrawPackReloadNotice(UIContext& ctx);

} // namespace UI
