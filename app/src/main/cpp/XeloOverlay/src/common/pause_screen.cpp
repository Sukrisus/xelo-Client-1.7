#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

#include "common/game_signatures.h"
#include "input/native_client.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloPauseScreen";

using ScreenFunction = void (*)(void*);
using ShowingMenuFunction = bool (*)(void*);
using GetTopScreenNameFunction = std::string (*)(void*);

std::atomic_bool pauseMenuOpen{false};
std::atomic_bool hudScreenOpen{false};
std::atomic_bool showingMenu{false};
std::atomic_bool gameHudScreenOpen{false};
std::atomic<void*> clientInstance{nullptr};

std::atomic<GetTopScreenNameFunction> functionGetTopScreenName{nullptr};
std::mutex topScreenMutex;
std::string currentTopScreenName;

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

// ClientInstance::getTopScreenName is the retail screen-name source used by
// the game itself. Keep the result cached because Java only reads this state;
// do not treat an empty/unknown name as a HUD.
bool refreshTopScreenLocked(void* instance) {
    const bool previousHud = gameHudScreenOpen.load(std::memory_order_acquire);
    GetTopScreenNameFunction getTopScreenName =
            functionGetTopScreenName.load(std::memory_order_acquire);
    if (instance == nullptr || getTopScreenName == nullptr) {
        // Unknown is never treated as gameplay. Pause is handled separately by
        // the Java display-visibility rule.
        gameHudScreenOpen.store(false, std::memory_order_release);
        currentTopScreenName.clear();
        return previousHud;
    }

    std::string name = getTopScreenName(instance);
    const bool isHud = name == "hud_screen"
            || name.rfind("hud_screen -", 0) == 0;
    const std::string previous = currentTopScreenName;
    currentTopScreenName = name;
    gameHudScreenOpen.store(isHud, std::memory_order_release);
    if (previous != name) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                "Top screen '%s' (HUD=%d, hudController=%d)", name.c_str(),
                isHud ? 1 : 0, hudScreenOpen.load(std::memory_order_acquire) ? 1 : 0);
    }
    return previous != name || previousHud != isHud;
}

bool refreshTopScreen(void* instance) {
    std::lock_guard<std::mutex> guard(topScreenMutex);
    clientInstance.store(instance, std::memory_order_release);
    return refreshTopScreenLocked(instance);
}

bool refreshClientScreen(void* instance) {
    return refreshTopScreen(instance);
}

bool refreshClientScreen() {
    std::lock_guard<std::mutex> guard(topScreenMutex);
    return refreshTopScreenLocked(clientInstance.load(std::memory_order_acquire));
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

void screenClientUpdated(void* instance) {
    if (refreshClientScreen(instance)) {
        notifyPauseScreenState(isPauseMenuOpen());
    }
}

void hookPauseOpen(void* self) {
    pauseMenuOpen.store(true, std::memory_order_release);
    showingMenu.store(true, std::memory_order_release);
    if (originalPauseOpen != nullptr) originalPauseOpen(self);
    // Re-read after the original call in case it immediately changed screens.
    refreshClientScreen();
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "Pause screen open");
    notifyPauseScreenState(isPauseMenuOpen());
}

void hookPauseDtor(void* self) {
    pauseMenuOpen.store(false, std::memory_order_release);
    if (originalPauseDtor != nullptr) originalPauseDtor(self);
    // The top screen may have changed during teardown. Refresh afterwards so
    // pause -> HUD does not publish a stale non-HUD state.
    refreshClientScreen();
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "Pause screen closed");
    notifyPauseScreenState(false);
}

void hookHudOpen(void* self) {
    hudScreenOpen.store(true, std::memory_order_release);
    pauseMenuOpen.store(false, std::memory_order_release);
    showingMenu.store(false, std::memory_order_release);
    if (originalHudOpen != nullptr) originalHudOpen(self);
    refreshClientScreen();
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "HUD screen open");
    notifyPauseScreenState(false);
}

void hookHudDtor(void* self) {
    hudScreenOpen.store(false, std::memory_order_release);
    pauseMenuOpen.store(false, std::memory_order_release);
    showingMenu.store(false, std::memory_order_release);
    if (originalHudDtor != nullptr) originalHudDtor(self);
    refreshClientScreen();
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "HUD screen closed");
    notifyPauseScreenState(false);
}

bool hookIsShowingMenu(void* self) {
    clientInstance.store(self, std::memory_order_release);
    const bool result = originalIsShowingMenu != nullptr
            ? originalIsShowingMenu(self) : false;
    // Refresh even when the Boolean is unchanged: start -> play and other
    // menu-to-menu transitions must not leave a stale HUD classification.
    const bool screenChanged = refreshTopScreen(self);
    const bool previous = showingMenu.exchange(result, std::memory_order_acq_rel);
    if (previous != result || screenChanged) {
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

    // Resolve the screen-name function before any detour can be invoked.
    functionGetTopScreenName.store(reinterpret_cast<GetTopScreenNameFunction>(
            xelo::resolveGameSignature(xelo::GameSignature::ClientInstanceGetTopScreenName)),
            std::memory_order_release);
    if (functionGetTopScreenName.load(std::memory_order_acquire) == nullptr) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Top-screen signature is unavailable; display modules remain hidden");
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
    // The shared reader already owns the single ClientInstance::update detour.
    // It remains input-inactive unless the keystrokes module enables sampling.
    nativeClientSetUpdateListener(&screenClientUpdated);
    if (installNativeClientReader()) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                "Client update screen reader installed");
    } else {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Client update reader is unavailable; using menu-screen fallback");
    }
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
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_PauseScreenHook_nativeIsGameHudScreen(
        JNIEnv*, jclass) {
    return gameHudScreenOpen.load(std::memory_order_acquire) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_PauseScreenHook_nativeIsShowingMenu(
        JNIEnv*, jclass) {
    return showingMenu.load(std::memory_order_acquire) ? JNI_TRUE : JNI_FALSE;
}
