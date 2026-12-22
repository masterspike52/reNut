#include "renut_engine/game/menu_mouse.h"

#include <rex/input_keys.h>
#include <rex/types.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>

#include "renut_engine/game/button_pulses.h"
#include "renut_engine/game/guest_call.h"
#include "renut_engine/game/keyboard_input.h"
#include "renut_engine/gpu/backend/present_fit.h"
#include "renut_engine/gpu/guest/widescreen.h"

REX_IMPORT(__imp__sub_82A07970, ElementData, u32(u32, u32));  // (handle, class): its data, 0 for another class
REX_IMPORT(__imp__sub_82A250C8, XuiElementGetFullXForm, u32(u32, u32));  // (handle, D3DXMATRIX *)
REX_IMPORT(__imp__sub_82229AD0, XuiDerivedHandle, u32(u32));  // (an element class's handle): the whole object's
REX_IMPORT(__imp__sub_82229C90, XuiElementGetParent, u32(u32, u32));
REX_IMPORT(__imp__sub_82263290, XuiElementGetUserFocus, u32(u32));
REX_IMPORT(__imp__sub_82A28368, XuiElementSetFocus, u32(u32, u32));
REX_IMPORT(__imp__sub_82570CA0, XuiContainerSetCurSel, u32(u32, u32));
REX_IMPORT(__imp__sub_8255E5B0, XuiContainerGetCurSel, u32(u32));
REX_IMPORT(__imp__sub_82A2FBA0, XuiContainerGetItemControl, u32(u32, u32));
REX_IMPORT(__imp__sub_823B1660, XuiListGetItemCount, u32(u32));
REX_IMPORT(__imp__sub_825D0FD0, ControlEnabled, u32(u32));

namespace {

using renut::guest::Guest;
using renut::guest::Load32;
using renut::guest::Store32;

// XUI's class handles, set as each class registers.
constexpr uint32_t kElementClass = 0x82DA3488;
constexpr uint32_t kButtonClass = 0x82DA8F78;
constexpr uint32_t kListClass = 0x82DA8FAC;
constexpr uint32_t kSliderClass = 0x82DAA850;
// An element's data: its handle, size, first child, next sibling, and flags (bit 0: shown).
constexpr uint32_t kElementHandle = 0;
constexpr uint32_t kElementWidth = 12;
constexpr uint32_t kElementHeight = 16;
constexpr uint32_t kElementChild = 24;
constexpr uint32_t kElementNext = 32;
constexpr uint32_t kElementFlags = 240;
constexpr uint32_t kElementShown = 1;

constexpr uint32_t kSceneUser = 104;            // a scene object's user
constexpr uint32_t kButtonPressed = 0x82E19A34;  // the game's button being pressed
constexpr int kMaxDepth = 32;
constexpr int kMaxSiblings = 256;

constexpr float kScreenWidth = 1280.0f;  // XUI's layout, centred on a wider screen
constexpr float kScreenHeight = 720.0f;

// XINPUT_GAMEPAD buttons.
constexpr uint32_t kDpadUp = 0x0001, kDpadDown = 0x0002, kDpadLeft = 0x0004, kDpadRight = 0x0008,
                   kA = 0x1000, kB = 0x2000;

// A menu not updated for this long is gone.
constexpr int64_t kGoneMs = 250;
std::atomic<int64_t> g_last_update{INT64_MIN / 2};
std::atomic<uint32_t> g_menus{0};

std::atomic<bool> g_moved{false}, g_clicked{false}, g_editing{false};
float g_wheel = 0.0f;  // part of a detent, on the UI thread
renut::game::ButtonPulses g_pulses;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

float LoadFloat(const uint8_t *base, uint32_t va) {
  const uint32_t bits = Load32(base, va);
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

// The cursor in XUI's 1280 x 720 layout; false off the game's picture.
bool Cursor(float &x, float &y) {
  float aspect;
  if (!renut::game::CursorPosition(x, y, aspect) || !renut::gpu::WindowToFrame(x, y))
    return false;
  const float width = float(renut::gpu::GuestScreenWidth());
  x = x * width - (width - kScreenWidth) * 0.5f;
  y *= kScreenHeight;
  return true;
}

uint32_t Data(Guest &g, uint8_t *base, uint32_t handle, uint32_t class_va) {
  const uint32_t type = Load32(base, class_va);
  return handle && type ? ElementData(g.ctx(), base, handle, type) : 0;
}

uint32_t Parent(Guest &g, uint8_t *base, uint32_t handle) {
  const uint32_t out = g.Alloc(4);
  return int32_t(XuiElementGetParent(g.ctx(), base, handle, out)) < 0 ? 0 : Load32(base, out);
}

// Whether the point is on the element, and how far across it (0..1).
bool Over(Guest &g, uint8_t *base, uint32_t handle, float x, float y, float &across) {
  const uint32_t data = Data(g, base, handle, kElementClass);
  if (!data || !(Load32(base, data + kElementFlags) & kElementShown))
    return false;
  const uint32_t matrix = g.Alloc(64);
  if (int32_t(XuiElementGetFullXForm(g.ctx(), base, handle, matrix)) < 0)
    return false;
  const float a = LoadFloat(base, matrix), b = LoadFloat(base, matrix + 4);
  const float c = LoadFloat(base, matrix + 16), d = LoadFloat(base, matrix + 20);
  const float dx = x - LoadFloat(base, matrix + 48), dy = y - LoadFloat(base, matrix + 52);
  const float det = a * d - b * c;
  const float width = LoadFloat(base, data + kElementWidth), height = LoadFloat(base, data + kElementHeight);
  if (!(std::fabs(det) > 1.0e-6f) || !(width > 0.0f) || !(height > 0.0f))
    return false;
  const float u = (dx * d - dy * c) / det, v = (dy * a - dx * b) / det;
  across = u / width;
  return u >= 0.0f && u < width && v >= 0.0f && v < height;
}

// The list's shown row under the point, or -1.
int32_t RowAt(PPCContext &ctx, uint8_t *base, uint32_t list, float x, float y, float &across) {
  uint32_t count;
  {
    Guest g(ctx, base);
    count = XuiListGetItemCount(g.ctx(), base, list);
  }
  for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i) {
    Guest g(ctx, base);
    const uint32_t control = XuiContainerGetItemControl(g.ctx(), base, list, i);
    if (control && Over(g, base, control, x, y, across))
      return int32_t(i);
  }
  return -1;
}

// The button or slider under the point beside the focused one, or 0.
uint32_t SiblingAt(PPCContext &ctx, uint8_t *base, uint32_t focus, float x, float y, float &across) {
  uint32_t child = 0;
  {
    Guest g(ctx, base);
    if (const uint32_t parent = Data(g, base, Parent(g, base, focus), kElementClass))
      child = Load32(base, parent + kElementChild);
  }
  for (int i = 0; child && i < kMaxSiblings; ++i, child = Load32(base, child + kElementNext)) {
    Guest g(ctx, base);
    const uint32_t handle = XuiDerivedHandle(g.ctx(), base, Load32(base, child + kElementHandle));
    // A slider doesn't answer whether it is enabled.
    const bool usable = Data(g, base, handle, kSliderClass) ||
                        (Data(g, base, handle, kButtonClass) && ControlEnabled(g.ctx(), base, handle));
    if (usable && Over(g, base, handle, x, y, across))
      return handle;
  }
  return 0;
}

// The list the focused element is in (or is), or 0.
uint32_t FocusedList(Guest &g, uint8_t *base, uint32_t focus) {
  uint32_t handle = focus;
  for (int depth = 0; handle && depth < kMaxDepth; ++depth) {
    if (Data(g, base, handle, kListClass))
      return handle;
    handle = Parent(g, base, handle);
  }
  return 0;
}

} // namespace

namespace renut::game {

bool MenuOpen() {
  return NowMs() - g_last_update.load(std::memory_order_relaxed) < kGoneMs;
}

uint32_t MenuCount() { return g_menus.load(std::memory_order_relaxed); }

void MenuMouseEvent(const rex::InputEvent &event) {
  using Type = rex::InputEvent::Type;
  switch (event.type) {
  case Type::kMotion:
    g_moved.store(true, std::memory_order_relaxed);
    break;
  case Type::kButtonDown:
    if (event.button == rex::MouseButton::kLeft)
      g_clicked.store(true, std::memory_order_relaxed);
    else if (event.button == rex::MouseButton::kRight)
      g_pulses.Add(kB);
    break;
  case Type::kWheel: {
    const bool editing = g_editing.load(std::memory_order_relaxed);
    g_wheel += event.scroll_y;
    for (; g_wheel >= 1.0f; g_wheel -= 1.0f)
      g_pulses.Add(editing ? kDpadRight : kDpadUp);
    for (; g_wheel <= -1.0f; g_wheel += 1.0f)
      g_pulses.Add(editing ? kDpadLeft : kDpadDown);
    break;
  }
  default:
    break;
  }
}

uint32_t MenuMouseButtons() { return g_pulses.Now(); }

void PressMenuA() { g_pulses.Add(kA); }

MenuClick UpdateMenuMouse(PPCContext &ctx, uint8_t *base, uint32_t menu, bool editing, uint32_t tabs) {
  if (!MenuOpen()) {
    g_menus.fetch_add(1, std::memory_order_relaxed);
    g_pulses.Clear();
    g_moved.store(false, std::memory_order_relaxed);
    g_clicked.store(false, std::memory_order_relaxed);
  }
  g_last_update.store(NowMs(), std::memory_order_relaxed);
  g_editing.store(editing, std::memory_order_relaxed);
  // A button on its way down or up keeps the selection until it is done.
  if (Load32(base, kButtonPressed))
    return {};
  const bool moved = g_moved.exchange(false, std::memory_order_relaxed);
  const bool clicked = g_clicked.exchange(false, std::memory_order_relaxed);
  if (!moved && !clicked)
    return {};
  if (editing) {  // a click takes the slider's value, as A does
    if (clicked)
      PressMenuA();
    return {};
  }
  float x, y, across = 0.0f;
  if (!Cursor(x, y))
    return {};
  const uint32_t user = base[menu + kSceneUser];

  bool tabs_enabled = false;
  if (clicked && tabs) {
    Guest g(ctx, base);
    tabs_enabled = ControlEnabled(g.ctx(), base, tabs) != 0;
  }
  if (tabs_enabled)
    if (const int32_t tab = RowAt(ctx, base, tabs, x, y, across); tab >= 0)
      return {MenuClick::Kind::kTab, tabs, uint32_t(tab), false};

  uint32_t focus, list;
  {
    Guest g(ctx, base);
    focus = XuiElementGetUserFocus(g.ctx(), base, user);
    list = FocusedList(g, base, focus);
  }
  if (!focus || (list && list == tabs))
    return {};
  if (list) {
    const int32_t row = RowAt(ctx, base, list, x, y, across);
    if (row < 0)
      return {};
    Guest g(ctx, base);
    if (int32_t(XuiContainerGetCurSel(g.ctx(), base, list)) != row) {
      XuiContainerSetCurSel(g.ctx(), base, list, uint32_t(row));
      XuiElementSetFocus(g.ctx(), base, list, user);
    }
    return clicked ? MenuClick{MenuClick::Kind::kRow, list, uint32_t(row), across < 0.5f} : MenuClick{};
  }
  const uint32_t control = SiblingAt(ctx, base, focus, x, y, across);
  if (!control)
    return {};
  if (control != focus) {
    Guest g(ctx, base);
    XuiElementSetFocus(g.ctx(), base, control, user);
  }
  return clicked ? MenuClick{MenuClick::Kind::kControl, 0, 0, across < 0.5f} : MenuClick{};
}

} // namespace renut::game
