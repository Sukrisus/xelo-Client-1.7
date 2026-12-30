#include <jni.h>
#include <android/log.h>

#include <exception>
#include <mutex>
#include <string>

#include "ViaBridge.hpp"

namespace {
std::mutex gViaMutex;
bool gViaLoaded = false;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ViaMod_nativeSetEnabled(
        JNIEnv* env, jclass, jboolean enabled, jstring configDir) {
    std::lock_guard lock(gViaMutex);
    try {
        if (enabled == JNI_FALSE) {
            if (!gViaLoaded) return JNI_TRUE;
            return via::bridge::disable() ? JNI_TRUE : JNI_FALSE;
        }
        if (configDir == nullptr) return JNI_FALSE;

        const char* path = env->GetStringUTFChars(configDir, nullptr);
        if (path == nullptr) return JNI_FALSE;
        std::string directory(path);
        env->ReleaseStringUTFChars(configDir, path);
        if (directory.empty()) return JNI_FALSE;

        if (!gViaLoaded) {
            if (!via::bridge::load(directory)) return JNI_FALSE;
            gViaLoaded = true;
        }
        return via::bridge::enable() ? JNI_TRUE : JNI_FALSE;
    } catch (const std::exception& error) {
        __android_log_print(ANDROID_LOG_ERROR, "VIA", "JNI bridge exception: %s", error.what());
        return JNI_FALSE;
    } catch (...) {
        __android_log_print(ANDROID_LOG_ERROR, "VIA", "Unknown JNI bridge exception");
        return JNI_FALSE;
    }
}
