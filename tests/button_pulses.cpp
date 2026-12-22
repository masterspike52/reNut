#include "renut_engine/game/button_pulses.h"

#include <cstdio>
#include <cstdlib>

using renut::game::ButtonPulses;

#define CHECK(x) \
  do { \
    if (!(x)) { \
      std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); \
      std::exit(1); \
    } \
  } while (0)

int main() {
  using std::chrono::milliseconds;
  ButtonPulses pulses;
  ButtonPulses::Clock::time_point t{std::chrono::hours(1)};
  CHECK(pulses.Now(t) == 0);
  // Two presses of the same button are seen apart, each held then let go.
  pulses.Add(1);
  pulses.Add(1);
  CHECK(pulses.Now(t) == 1);
  CHECK(pulses.Now(t + milliseconds(49)) == 1);
  CHECK(pulses.Now(t + milliseconds(50)) == 0);
  CHECK(pulses.Now(t + milliseconds(69)) == 0);
  CHECK(pulses.Now(t + milliseconds(70)) == 1);
  // A reader slower than a pulse still sees its release.
  CHECK(pulses.Now(t + milliseconds(500)) == 0);
  CHECK(pulses.Now(t + milliseconds(900)) == 0);
  // The queue is bounded, and Clear lets go.
  for (int i = 0; i < 100; ++i)
    pulses.Add(2);
  t += milliseconds(2000);
  int presses = 0;
  for (int i = 0; i < 400; ++i, t += milliseconds(100))
    presses += pulses.Now(t) == 2;
  CHECK(presses == int(ButtonPulses::kMaxQueued));
  pulses.Add(4);
  CHECK(pulses.Now(t) == 4);
  pulses.Clear();
  CHECK(pulses.Now(t + milliseconds(1)) == 0);
  std::puts("button_pulses: ok");
}
