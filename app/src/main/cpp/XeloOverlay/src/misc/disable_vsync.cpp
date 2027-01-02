// Disables EGL vertical synchronization immediately before each buffer swap.
#include <jni.h>
#include <EGL/egl.h>

#include <mutex>

#include "common/egl_swap.h"

namespace {

std::mutex stateMutex;
bool enabled = false;
bool restoreNeeded = false;
int appliedInterval = -1; // -1 means this module has not changed EGL yet.

bool applyVSync(EGLDisplay display, bool disable) {
    if (display == EGL_NO_DISPLAY) return false;
    const EGLint wanted = disable ? 0 : 1;
    if (eglSwapInterval(display, wanted) != EGL_TRUE) return false;
    appliedInterval = wanted;
    return true;
}

void swapObserver(EGLDisplay display, EGLSurface) {
    std::lock_guard<std::mutex> lock(stateMutex);
    if (enabled) {
        // Reapply on every swap. The game or another EGL client may restore
        // interval 1 after the render callback, which would cap FPS again.
        applyVSync(display, true);
    } else if (restoreNeeded && applyVSync(display, false)) {
        restoreNeeded = false;
    }
}

bool setEnabled(bool value) {
    if (value) {
        if (!xelo::registerEglSwapObserver(swapObserver) ||
                !xelo::installEglSwapHook()) {
            return false;
        }
        std::lock_guard<std::mutex> lock(stateMutex);
        enabled = true;
        restoreNeeded = false;
        // This may be called without a current EGL context. The swap observer
        // retries with the real display on the render thread.
        applyVSync(eglGetCurrentDisplay(), true);
        return true;
    }

    std::lock_guard<std::mutex> lock(stateMutex);
    enabled = false;
    if (appliedInterval == 0) {
        restoreNeeded = true;
        if (applyVSync(eglGetCurrentDisplay(), false)) restoreNeeded = false;
    }
    // The shared hook remains installed as a pass-through. If no EGL context
    // is current here, the next swap finishes restoring the original interval.
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_DisableVSyncMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setEnabled(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
