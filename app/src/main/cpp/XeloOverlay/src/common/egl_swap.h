#pragma once

#include <EGL/egl.h>

namespace xelo {

using EglSwapObserver = void (*)(EGLDisplay display, EGLSurface surface);

// Observers stay registered for the lifetime of the process. Their own module
// state controls whether they do anything, so a disabled module is pass-through.
bool registerEglSwapObserver(EglSwapObserver observer);

// Installs the single process-wide eglSwapBuffers hook used by native modules.
bool installEglSwapHook();

} // namespace xelo
