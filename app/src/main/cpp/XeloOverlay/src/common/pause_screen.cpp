#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <cstdint>
#include <mutex>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloPauseScreen";

using ScreenFunction = void (*)(void*);
using ShowingMenuFunction = bool (*)(void*);

std::atomic_bool pauseMenuOpen{false};
std::atomic_bool hudScreenOpen{false};
std::atomic_bool showingMenu{false};

std::mutex hookMutex;
bool initializationAttempted = false;
bool pauseHooksInstalled = false;

GHook pauseOpenHook = nullptr;
GHook pauseDtorHook = nullptr;
GHook hudOpenHook = nullptr;
GHook hudDtorHook = nullptr;
GHook isShowingMenuHook = nullptr;

ScreenFunction originalPauseOpen = nullptr;
ScreenFunction originalPauseDtor = nullptr;
ScreenFunction originalHudOpen = nullptr;
ScreenFunction originalHudDtor = nullptr;
ShowingMenuFunction originalIsShowingMenu = nullptr;

std::mutex callbackMutex;
JavaVM* callbackVm = nullptr;
jclass callbackClass = nullptr;
jmethodID callbackMethod = nullptr;

bool isPauseMenuOpen() {
    return pauseMenuOpen.load(std::memory_order_acquire);
}

void cacheCallback(JNIEnv* env, jclass clazz) {
    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK || vm == nullptr) return;

    jclass globalClass = static_cast<jclass>(env->NewGlobalRef(clazz));
    if (globalClass == nullptr) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return;
    }
    jmethodID method = env->GetStaticMethodID(
            clazz, "onNativePauseScreenStateChanged", "(Z)V");
    if (method == nullptr) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteGlobalRef(globalClass);
        return;
    }

    std::lock_guard<std::mutex> guard(callbackMutex);
    if (callbackClass != nullptr) {
        env->DeleteGlobalRef(globalClass);
        return;
    }
    callbackVm = vm;
    callbackClass = globalClass;
    callbackMethod = method;
}

// Native screen callbacks can arrive on the game thread. Attach only for the
// duration of the JNI call and let Java marshal the actual UI work to main.
void notifyPauseScreenState(bool open) {
    JavaVM* vm = nullptr;
    jclass clazz = nullptr;
    jmethodID method = nullptr;
    {
        std::lock_guard<std::mutex> guard(callbackMutex);
        vm = callbackVm;
        clazz = callbackClass;
        method = callbackMethod;
    }
    if (vm == nullptr || clazz == nullptr || method == nullptr) return;

    JNIEnv* env = nullptr;
    const jint status = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    bool attached = false;
    if (status == JNI_EDETACHED) {
#if defined(__ANDROID__)
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
#else
        if (vm->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) != JNI_OK) return;
#endif
        attached = true;
    } else if (status != JNI_OK) {
        return;
    }

    env->CallStaticVoidMethod(clazz, method, open ? JNI_TRUE : JNI_FALSE);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Pause-screen Java callback failed");
    }
    if (attached) vm->DetachCurrentThread();
}

void hookPauseOpen(void* self) {
    pauseMenuOpen.store(true, std::memory_order_release);
    showingMenu.store(true, std::memory_order_release);
    if (originalPauseOpen != nullptr) originalPauseOpen(self);
    // Re-read after the original call in case it immediately changed screens.
    notifyPauseScreenState(isPauseMenuOpen());
}

void hookPauseDtor(void* self) {
    pauseMenuOpen.store(false, std::memory_order_release);
    // Close before running teardown so a dialog cannot outlive the controller.
    notifyPauseScreenState(false);
    if (originalPauseDtor != nullptr) originalPauseDtor(self);
}

void hookHudOpen(void* self) {
    hudScreenOpen.store(true, std::memory_order_release);
    pauseMenuOpen.store(false, std::memory_order_release);
    showingMenu.store(false, std::memory_order_release);
    notifyPauseScreenState(false);
    if (originalHudOpen != nullptr) originalHudOpen(self);
}

void hookHudDtor(void* self) {
    hudScreenOpen.store(false, std::memory_order_release);
    pauseMenuOpen.store(false, std::memory_order_release);
    showingMenu.store(false, std::memory_order_release);
    notifyPauseScreenState(false);
    if (originalHudDtor != nullptr) originalHudDtor(self);
}

bool hookIsShowingMenu(void* self) {
    const bool result = originalIsShowingMenu != nullptr
            ? originalIsShowingMenu(self) : false;
    const bool previous = showingMenu.exchange(result, std::memory_order_acq_rel);
    if (previous != result) {
        // The same Java callback refreshes gameplay overlays and native render
        // suspension for every screen, not just PauseScreenController.
        notifyPauseScreenState(isPauseMenuOpen());
    }
    return result;
}

bool installScreenHook(xelo::GameSignature signature, void* detour,
        ScreenFunction& original, GHook& hook, const char* name) {
    const std::uintptr_t address = xelo::resolveGameSignature(signature);
    if (address == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "%s signature is unavailable for this game build", name);
        return false;
    }

    GlossInit(false);
    GHook installed = GlossHookAddr(reinterpret_cast<void*>(address), detour,
            reinterpret_cast<void**>(&original), false, I_ARM64);
    if (installed == nullptr || original == nullptr) {
        if (installed != nullptr) GlossHookDelete(installed);
        original = nullptr;
        return false;
    }
    hook = installed;
    return true;
}

bool installShowingMenuHook() {
    const std::uintptr_t address =
            xelo::resolveGameSignature(xelo::GameSignature::ClientInstanceIsShowingMenu);
    if (address == 0) return false;

    GlossInit(false);
    GHook installed = GlossHookAddr(reinterpret_cast<void*>(address),
            reinterpret_cast<void*>(&hookIsShowingMenu),
            reinterpret_cast<void**>(&originalIsShowingMenu), false, I_ARM64);
    if (installed == nullptr || originalIsShowingMenu == nullptr) {
        if (installed != nullptr) GlossHookDelete(installed);
        originalIsShowingMenu = nullptr;
        return false;
    }
    isShowingMenuHook = installed;
    return true;
}

bool initialize(JNIEnv* env, jclass clazz) {
    std::lock_guard<std::mutex> guard(hookMutex);
    if (pauseHooksInstalled) return true;
    if (initializationAttempted) return false;
    initializationAttempted = true;

    cacheCallback(env, clazz);

    // Resolve both required functions before changing either one. A partial
    // pause hook would be worse than leaving the menu safely hidden.
    const std::uintptr_t openAddress = xelo::resolveGameSignature(
            xelo::GameSignature::PauseScreenControllerOnOpen);
    const std::uintptr_t dtorAddress = xelo::resolveGameSignature(
            xelo::GameSignature::PauseScreenControllerDtor);
    if (openAddress == 0 || dtorAddress == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Pause-screen signatures are unavailable; mod menu remains hidden");
        return false;
    }

    GlossInit(false);
    GHook openInstalled = GlossHookAddr(reinterpret_cast<void*>(openAddress),
            reinterpret_cast<void*>(&hookPauseOpen),
            reinterpret_cast<void**>(&originalPauseOpen), false, I_ARM64);
    if (openInstalled == nullptr || originalPauseOpen == nullptr) {
        if (openInstalled != nullptr) GlossHookDelete(openInstalled);
        originalPauseOpen = nullptr;
        return false;
    }

    GHook dtorInstalled = GlossHookAddr(reinterpret_cast<void*>(dtorAddress),
            reinterpret_cast<void*>(&hookPauseDtor),
            reinterpret_cast<void**>(&originalPauseDtor), false, I_ARM64);
    if (dtorInstalled == nullptr || originalPauseDtor == nullptr) {
        if (dtorInstalled != nullptr) GlossHookDelete(dtorInstalled);
        if (openInstalled != nullptr) GlossHookDelete(openInstalled);
        originalPauseOpen = nullptr;
        originalPauseDtor = nullptr;
        return false;
    }

    pauseOpenHook = openInstalled;
    pauseDtorHook = dtorInstalled;
    pauseHooksInstalled = true;

    // These transitions prevent stale pause state when another screen replaces
    // the pause controller. They are optional so the requested pause hooks can
    // still work on a build where only those two signatures are available.
    installScreenHook(xelo::GameSignature::HudScreenControllerOnOpen,
            reinterpret_cast<void*>(&hookHudOpen), originalHudOpen,
            hudOpenHook, "HudScreenController::onOpen");
    installScreenHook(xelo::GameSignature::HudScreenControllerDtor,
            reinterpret_cast<void*>(&hookHudDtor), originalHudDtor,
            hudDtorHook, "HudScreenController::Dtor");
    installShowingMenuHook();

    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Pause-screen onOpen/Dtor hooks installed");
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_PauseScreenHook_nativeInitialize(
        JNIEnv* env, jclass clazz) {
    return initialize(env, clazz) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_PauseScreenHook_nativeIsPauseMenuOpen(
        JNIEnv*, jclass) {
    return isPauseMenuOpen() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_PauseScreenHook_nativeIsHudScreenOpen(
        JNIEnv*, jclass) {
    return hudScreenOpen.load(std::memory_order_acquire) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_PauseScreenHook_nativeIsShowingMenu(
        JNIEnv*, jclass) {
    return showingMenu.load(std::memory_order_acquire) ? JNI_TRUE : JNI_FALSE;
}
