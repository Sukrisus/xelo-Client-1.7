#include <jni.h>
#include <android/log.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloZoom";
constexpr float kDefaultFov = 70.0f;
constexpr float kMinimumFov = 20.58f;
constexpr float kAnimationStep = 0.2f;

using GetFovFn = float (*)(void*, float, int);
GetFovFn originalGetFov = nullptr;
GHook fovHook = nullptr;

std::atomic_bool initialized{false};
std::atomic_bool zoomActive{false};
std::atomic_bool animated{true};
std::atomic_bool animationFinished{true};
std::atomic<float> targetFov{kMinimumFov};
std::atomic<float> currentFov{kDefaultFov};
std::atomic<float> baseFov{kDefaultFov};
std::atomic<float> lastOriginalFov{kDefaultFov};

float clampFov(float value) {
    return std::max(kMinimumFov, std::min(kDefaultFov, value));
}

float desiredFov() {
    const float base = baseFov.load(std::memory_order_relaxed);
    const float target = targetFov.load(std::memory_order_relaxed);
    if (!std::isfinite(base) || base <= 0.0f) return clampFov(target);
    // Scale with the player's normal FOV so other camera settings keep working.
    return std::max(kMinimumFov, std::min(base, base * target / kDefaultFov));
}

float fovDetour(void* self, float delta, int variableFov) {
    if (originalGetFov == nullptr) return 0.0f;
    const float original = originalGetFov(self, delta, variableFov);
    if (!std::isfinite(original) || original <= 0.0f ||
        !initialized.load(std::memory_order_acquire)) {
        return original;
    }

    if (!animated.load(std::memory_order_relaxed)) {
        if (!zoomActive.load(std::memory_order_relaxed)) {
            lastOriginalFov.store(original, std::memory_order_relaxed);
            currentFov.store(original, std::memory_order_relaxed);
            animationFinished.store(true, std::memory_order_relaxed);
            return original;
        }
        return desiredFov();
    }

    if (zoomActive.load(std::memory_order_relaxed)) {
        animationFinished.store(false, std::memory_order_relaxed);
        const float next = currentFov.load(std::memory_order_relaxed) +
                (desiredFov() - currentFov.load(std::memory_order_relaxed)) * kAnimationStep;
        currentFov.store(next, std::memory_order_relaxed);
        return next;
    }

    if (!animationFinished.load(std::memory_order_relaxed)) {
        const float current = currentFov.load(std::memory_order_relaxed);
        float next = current + (original - current) * kAnimationStep;
        if (std::fabs(next - original) < 0.05f) {
            next = original;
            animationFinished.store(true, std::memory_order_relaxed);
        }
        currentFov.store(next, std::memory_order_relaxed);
        return next;
    }

    lastOriginalFov.store(original, std::memory_order_relaxed);
    currentFov.store(original, std::memory_order_relaxed);
    return original;
}

} // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeInit(
        JNIEnv*, jclass) {
    if (initialized.load(std::memory_order_acquire)) return JNI_TRUE;
    const std::uintptr_t address = xelo::resolveGameSignature(xelo::GameSignature::GetFov);
    if (address == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "Zoom is unavailable for this game build");
        return JNI_FALSE;
    }

    // Direct inline hooks do not require GlossHook's linker hooks.
    GlossInit(false);
    GHook hook = GlossHook(reinterpret_cast<void*>(address),
            reinterpret_cast<void*>(&fovDetour),
            reinterpret_cast<void**>(&originalGetFov));
    if (hook == nullptr || originalGetFov == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        originalGetFov = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Could not install FOV hook");
        return JNI_FALSE;
    }
    fovHook = hook;
    currentFov.store(kDefaultFov, std::memory_order_relaxed);
    baseFov.store(kDefaultFov, std::memory_order_relaxed);
    lastOriginalFov.store(kDefaultFov, std::memory_order_relaxed);
    animationFinished.store(true, std::memory_order_relaxed);
    initialized.store(true, std::memory_order_release);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeOnKeyDown(
        JNIEnv*, jclass) {
    if (!initialized.load(std::memory_order_acquire) || zoomActive.load(std::memory_order_relaxed)) return;
    const float original = lastOriginalFov.load(std::memory_order_relaxed);
    baseFov.store(original > 0.0f ? original : kDefaultFov, std::memory_order_relaxed);
    currentFov.store(original > 0.0f ? original : kDefaultFov, std::memory_order_relaxed);
    animationFinished.store(false, std::memory_order_relaxed);
    zoomActive.store(true, std::memory_order_release);
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeOnKeyUp(
        JNIEnv*, jclass) {
    if (!zoomActive.load(std::memory_order_relaxed)) return;
    zoomActive.store(false, std::memory_order_release);
    animationFinished.store(false, std::memory_order_relaxed);
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeOnScroll(
        JNIEnv*, jclass, jfloat delta) {
    if (delta == 0.0f || !std::isfinite(delta)) return;
    const float step = delta > 0.0f ? -2.5f : 2.5f;
    targetFov.store(clampFov(targetFov.load(std::memory_order_relaxed) + step),
            std::memory_order_relaxed);
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeSetAnimated(
        JNIEnv*, jclass, jboolean value) {
    animated.store(value == JNI_TRUE, std::memory_order_relaxed);
    if (value != JNI_TRUE) animationFinished.store(true, std::memory_order_relaxed);
}

JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeIsZooming(
        JNIEnv*, jclass) {
    return zoomActive.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeSetZoomLevel(
        JNIEnv*, jclass, jfloat level) {
    if (!std::isfinite(level)) return;
    targetFov.store(clampFov(level), std::memory_order_relaxed);
}

JNIEXPORT jfloat JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ZoomMod_nativeGetZoomLevel(
        JNIEnv*, jclass) {
    return targetFov.load(std::memory_order_relaxed);
}

} // extern "C"
