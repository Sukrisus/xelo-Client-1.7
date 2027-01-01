#include <jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <chrono>
#include <atomic>

#include "common/egl_swap.h"

#define LOG_TAG "Xelocounter"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static bool g_initialized = false;
static std::atomic_bool g_menuSuspended{false};
static std::atomic<int> g_frameCount{0};
static std::atomic<int> g_currentFps{0};
static std::chrono::steady_clock::time_point g_lastFpsTime;
static EGLContext g_targetContext = EGL_NO_CONTEXT;
static EGLSurface g_targetSurface = EGL_NO_SURFACE;

static void fpsSwapObserver(EGLDisplay dpy, EGLSurface surf) {
    if (g_menuSuspended.load(std::memory_order_acquire)) return;

    EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) return;

    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);

    if (w < 500 || h < 500) return;

    if (g_targetContext == EGL_NO_CONTEXT) {
        EGLint buf = 0;
        eglQuerySurface(dpy, surf, EGL_RENDER_BUFFER, &buf);
        if (buf == EGL_BACK_BUFFER) {
            g_targetContext = ctx;
            g_targetSurface = surf;
        }
    }

    if (ctx == g_targetContext && surf == g_targetSurface) {
        g_frameCount++;

        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - g_lastFpsTime).count();

        if (elapsed >= 1000) {
            g_currentFps = static_cast<int>(g_frameCount * 1000 / elapsed);
            g_frameCount = 0;
            g_lastFpsTime = now;
        }
    }
}

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FpsMod_nativeInit(JNIEnv*, jclass) {
    if (g_initialized) return JNI_TRUE;

    LOGI("Initializing FPS mod...");
    g_lastFpsTime = std::chrono::steady_clock::now();

    // Use the same swap hook as Disable V-Sync. Installing a second inline
    // hook on eglSwapBuffers can replace or conflict with the first one.
    if (!xelo::registerEglSwapObserver(fpsSwapObserver) ||
            !xelo::installEglSwapHook()) {
        LOGE("Failed to initialize shared eglSwapBuffers hook");
        return JNI_FALSE;
    }

    g_initialized = true;
    LOGI("FPS mod initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FpsMod_nativeSetMenuSuspended(
        JNIEnv*, jclass, jboolean value) {
    g_menuSuspended.store(value == JNI_TRUE, std::memory_order_release);
}

JNIEXPORT jint JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FpsMod_nativeGetFps(JNIEnv*, jclass) {
    return g_currentFps.load();
}

JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FpsMod_nativeIsInitialized(JNIEnv*, jclass) {
    return g_initialized ? JNI_TRUE : JNI_FALSE;
}

}
