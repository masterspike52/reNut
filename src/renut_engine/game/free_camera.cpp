// The camera turns only when the player turns it: no swinging back behind Banjo or the vehicle.

#include <rex/ppc/hook.h>
#include <rex/setting.h>
#include <rex/types.h>
#include <rex/utility.h>

#include <cstdint>
#include <cstring>

#include "renut_engine/app/renut_settings.h"

REX_EXTERN(__imp__sub_822C57D8);  // the gameplay camera's yaw
REX_EXTERN(__imp__sub_822C6138);  // the gameplay camera's pitch

namespace {

struct FreeCameraSettings final : rex::SettingOwner {
  FreeCameraSettings() : rex::SettingOwner(renut::settings::kScope) { renut::settings::Add(*this); }
  REX_SETTING(bool, renut_free_camera, false,
              "The camera never centers itself behind Banjo or a vehicle: it turns only when you "
              "turn it. Walls and cutscenes still move it.");
};
FreeCameraSettings &g_free = *new FreeCameraSettings();  // never freed, registered by RenutApp::OnConfigure

// Guest data: the camera's pointer table (argument 1 of both hooks).
constexpr uint32_t kTableParams = 32;  // the camera mode's parameters
constexpr uint32_t kTableState = 64;   // its running state
// Parameters.
constexpr uint32_t kFreeLookPitch = 12;     // u8 at + 14: free look pulls the pitch back
constexpr uint32_t kFreeLookPitchMask = 0x0000FF00;
constexpr uint32_t kAlignYawRate = 60;      // f32: turning to the player's facing
constexpr uint32_t kLookAheadRate = 64;     // f32: looking where the player moves
constexpr uint32_t kFollowYawLimit = 76;    // f32: turning behind the player's movement, at most
constexpr uint32_t kPitchRate = 160;        // f32: going back to the mode's own pitch
constexpr uint32_t kStickPitch = 176;       // u32: the stick changes the pitch
// State.
constexpr uint32_t kRecenterTime = 76;      // f32: what is left of the turn some modes start with

uint32_t Load32(const uint8_t *base, uint32_t va) {
  uint32_t v;
  std::memcpy(&v, base + va, 4);
  return rex::byte_swap(v);
}

void Store32(uint8_t *base, uint32_t va, uint32_t v) {
  v = rex::byte_swap(v);
  std::memcpy(base + va, &v, 4);
}

// Clears bits of a guest word until the end of the scope.
class Cleared {
public:
  Cleared(uint8_t *base, uint32_t va, uint32_t mask = 0xFFFFFFFF) : base_(base), va_(va), old_(Load32(base, va)) {
    Store32(base, va, old_ & ~mask);
  }
  ~Cleared() { Store32(base_, va_, old_); }
  Cleared(const Cleared &) = delete;
  Cleared &operator=(const Cleared &) = delete;

private:
  uint8_t *base_;
  uint32_t va_, old_;
};

} // namespace

// void sub_822C57D8(table, double stick, double dt)
REX_HOOK_RAW(sub_822C57D8) {
  if (!g_free.renut_free_camera.Get()) {
    __imp__sub_822C57D8(ctx, base);
    return;
  }
  const uint32_t params = Load32(base, ctx.r3.u32 + kTableParams);
  Store32(base, Load32(base, ctx.r3.u32 + kTableState) + kRecenterTime, 0);
  const Cleared align(base, params + kAlignYawRate);
  const Cleared look_ahead(base, params + kLookAheadRate);
  const Cleared follow(base, params + kFollowYawLimit);
  __imp__sub_822C57D8(ctx, base);
}

// void sub_822C6138(table, double stick, double dt)
REX_HOOK_RAW(sub_822C6138) {
  const uint32_t params = Load32(base, ctx.r3.u32 + kTableParams);
  // A mode without stick pitch keeps its own, or nothing could move it.
  if (!g_free.renut_free_camera.Get() || !Load32(base, params + kStickPitch)) {
    __imp__sub_822C6138(ctx, base);
    return;
  }
  const Cleared free_look(base, params + kFreeLookPitch, kFreeLookPitchMask);
  const Cleared rate(base, params + kPitchRate);
  __imp__sub_822C6138(ctx, base);
}
