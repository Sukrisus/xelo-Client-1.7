#include "egl_swap.h"

#include <android/log.h>
#include <dlfcn.h>

#include <array>
#include <atomic>
#include <mutex>

#include "pl/Gloss.h"

namespace xelo {
namespace {

constexpr char kLogTag[] = "XeloEglSwap";
constexpr std::size_t kMaxObservers = 4;

using SwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);

std::mutex hookMutex;
std::mutex observerMutex;
std::array<std::atomic<EglSwapObserver>, kMaxObservers> observers{};
GHook swapHook = nullptr;
SwapBuffersFn originalSwapBuffers = nullptr;
void* eglLibrary = nullptr;

EGLBoolean swapBuffersDetour(EGLDisplay display, EGLSurface surface) {
    SwapBuffersFn original = originalSwapBuffers;
    if (original == nullptr) return EGL_FALSE;

    for (auto& slot : observers) {
        EglSwapObserver observer = slot.load(std::memory_order_acquire);
        if (observer != nullptr) observer(display, surface);
    }
    return original(display, surface);
}

} // namespace

bool registerEglSwapObserver(EglSwapObserver observer) {
    if (observer == nullptr) return false;
    std::lock_guard<std::mutex> lock(observerMutex);
    for (auto& slot : observers) {
        if (slot.load(std::memory_order_relaxed) == observer) return true;
    }
    for (auto& slot : observers) {
        if (slot.load(std::memory_order_relaxed) == nullptr) {
            slot.store(observer, std::memory_order_release);
            return true;
        }
    }
    return false;
}

bool installEglSwapHook() {
    std::lock_guard<std::mutex> lock(hookMutex);
    if (swapHook != nullptr && originalSwapBuffers != nullptr) return true;

    if (eglLibrary == nullptr) {
        eglLibrary = dlopen("libEGL.so", RTLD_NOW);
        if (eglLibrary == nullptr) {
            const char* error = dlerror();
            __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                    "Could not open libEGL.so: %s", error != nullptr ? error : "unknown error");
            return false;
        }
    }

    void* swap = dlsym(eglLibrary, "eglSwapBuffers");
    if (swap == nullptr) {
        const char* error = dlerror();
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not find eglSwapBuffers: %s", error != nullptr ? error : "unknown error");
        return false;
    }

    // A direct inline hook does not need GlossHook's optional linker hooks.
    GlossInit(false);
    GHook hook = GlossHook(swap, reinterpret_cast<void*>(&swapBuffersDetour),
            reinterpret_cast<void**>(&originalSwapBuffers));
    if (hook == nullptr || originalSwapBuffers == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        originalSwapBuffers = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not install eglSwapBuffers hook");
        return false;
    }

    // Keep the dlopen reference alive for as long as the hook is installed.
    swapHook = hook;
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "Shared eglSwapBuffers hook installed");
    return true;
}

} // namespace xelo
