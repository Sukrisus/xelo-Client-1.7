// Disables the EGL vertical-sync interval on the game's render thread.
#include <jni.h>
#include <android/log.h>
#include <EGL/egl.h>

#include <cstdint>
#include <mutex>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloDisableVSync";

using RenderLevelFn = void (*)(void*, void*, void*);

RenderLevelFn originalRenderLevel = nullptr;
GHook renderLevelHook = nullptr;
std::mutex hookMutex;
std::mutex stateMutex;

// These values are protected by stateMutex. The render detour and JNI toggle
// both use it so disabling cannot race with a frame that reapplies interval 0.
bool enabled = false;
bool restoreNeeded = false;
int appliedInterval = -1; // -1 means this module has not changed EGL yet.

bool applyVSyncLocked(bool disable) {
    const int wanted = disable ? 0 : 1;
    if (appliedInterval == wanted) return true;

    // Do not touch EGL when the module was never responsible for the change.
    if (!disable && appliedInterval != 0) {
        appliedInterval = 1;
        return true;
    }

    EGLDisplay display = eglGetCurrentDisplay();
    if (display == EGL_NO_DISPLAY) return false;
    if (eglSwapInterval(display, wanted) != EGL_TRUE) return false;
    appliedInterval = wanted;
    return true;
}

void renderLevelDetour(void* levelRenderer, void* screenContext, void* arg3) {
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (enabled) {
            // The context is current on this render thread. Retry on every
            // frame until the driver accepts the interval change.
            applyVSyncLocked(true);
        } else if (restoreNeeded && applyVSyncLocked(false)) {
            restoreNeeded = false;
        }
    }
    if (originalRenderLevel != nullptr) {
        originalRenderLevel(levelRenderer, screenContext, arg3);
    }
}

bool ensureHookLocked() {
    if (renderLevelHook != nullptr) return originalRenderLevel != nullptr;

    const std::uintptr_t address = xelo::resolveGameSignature(xelo::GameSignature::RenderLevel);
    if (address == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "RenderLevel is unavailable for this game build");
        return false;
    }

    // Direct inline hooks do not require GlossHook's linker hooks.
    GlossInit(false);
    GHook hook = GlossHook(reinterpret_cast<void*>(address),
            reinterpret_cast<void*>(&renderLevelDetour),
            reinterpret_cast<void**>(&originalRenderLevel));
    if (hook == nullptr || originalRenderLevel == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        originalRenderLevel = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Could not install RenderLevel hook");
        return false;
    }
    renderLevelHook = hook;
    return true;
}

bool setEnabled(bool value) {
    if (value) {
        std::lock_guard<std::mutex> hookLock(hookMutex);
        if (!ensureHookLocked()) return false;
        std::lock_guard<std::mutex> stateLock(stateMutex);
        enabled = true;
        restoreNeeded = false;
        // This may be called without a current EGL context. The render detour
        // retries until it can apply the setting.
        applyVSyncLocked(true);
        return true;
    }

    std::lock_guard<std::mutex> stateLock(stateMutex);
    enabled = false;
    if (appliedInterval == 0) {
        restoreNeeded = true;
        if (applyVSyncLocked(false)) restoreNeeded = false;
    }
    // Keep the hook installed as a pass-through; the next render frame finishes
    // restoration if this thread did not have a current EGL display.
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_DisableVSyncMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setEnabled(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
