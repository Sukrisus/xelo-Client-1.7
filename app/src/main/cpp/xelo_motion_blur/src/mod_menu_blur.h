#pragma once

#include <EGL/egl.h>

namespace xelo {

void setModMenuBlurEnabled(bool enabled);
void setModMenuBlurAmount(float amount);

// Returns true while menu blur owns the presentation pass. This lets the
// existing Motion Blur renderer remain a pass-through while the menu is open.
bool renderModMenuBlur(EGLDisplay display, EGLSurface surface);

} // namespace xelo
