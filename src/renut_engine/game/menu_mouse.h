#pragma once

#include <rex/ppc/hook.h>

#include <cstdint>

namespace rex {
struct InputEvent;
}

namespace renut::game {

// Any thread: the pause menu or the main menu is up, so the mouse is a cursor.
bool MenuOpen();
// Any thread: how many times a menu has come up.
uint32_t MenuCount();

// UI thread, while a menu is up and the mouse is free: the window's mouse events.
void MenuMouseEvent(const rex::InputEvent &event);

// Game thread: the pad buttons the mouse holds for the menu now.
uint32_t MenuMouseButtons();
// Presses A for the menu, as a click on the selected row does.
void PressMenuA();

// A left click that landed on something.
struct MenuClick {
  enum class Kind { kNone, kTab, kRow, kControl } kind = Kind::kNone;
  uint32_t list = 0;   // the list of the tab or row
  uint32_t index = 0;  // which one
  bool left_half = false;
};

// Game thread, each update of a menu whose scene object is 'menu': what the cursor moved over takes the
// selection, and the click made since. 'tabs' is a list only a click picks from, or 0; while 'editing'
// (a slider) the selection stays and the wheel is left / right.
MenuClick UpdateMenuMouse(PPCContext &ctx, uint8_t *base, uint32_t menu, bool editing, uint32_t tabs);

} // namespace renut::game
