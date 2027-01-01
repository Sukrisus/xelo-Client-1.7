#pragma once

#include <cstdint>

namespace xelo::fog {

// The renderer hook is shared with No Fog. These functions only change the
// fog-color pass-through gate and its persisted color configuration.
bool setEnabled(bool enabled);
void setConfig(bool rgbEnabled, std::uint32_t color);
void setMenuSuspended(bool suspended);

} // namespace xelo::fog
