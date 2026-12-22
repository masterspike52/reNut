#pragma once

namespace renut::gpu {

// A point of the window (0..1 across and down) as one of the game's picture, as Present fits it; false
// on the bars beside it.
bool WindowToFrame(float &x, float &y);

} // namespace renut::gpu
