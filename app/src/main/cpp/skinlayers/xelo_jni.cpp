// Xelo launcher bridge for 3D Skin Layers (algorithm by tr7zw, see LICENSE).
#include <jni.h>
#include <android/log.h>
#include <mutex>
#include <string>

#include "skinlayers/core/ConfigModel.hpp"
#include "skinlayers/game/Runtime.hpp"

namespace {
std::mutex gMutex;

void apply(bool active) {
    const skinlayers::SkinLayersConfig config;  // the mod's defaults
    auto& rt = skinlayers::game::Runtime::get();
    rt.setCache(config.meshCache, static_cast<std::size_t>(config.cacheLimitMb) << 20);
    rt.setSettings(skinlayers::toGeometrySettings(config, true), skinlayers::toGeometrySettings(config, false),
                   active, config.diagnostics, config.backgroundGeneration);
}
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_SkinLayersMod_nativeSetEnabled(
        JNIEnv* env, jclass, jboolean active, jstring databasePath) {
    std::lock_guard lock(gMutex);
    auto& rt = skinlayers::game::Runtime::get();
    // A disabled module that has never been installed must not probe or hook
    // the game during activity creation. This also covers a prior failed install.
    if (!active && !rt.installed()) return JNI_TRUE;
    if (!rt.installed()) {
        // Settings first, so no skin is converted while the toggle is off.
        apply(active);
        const bool ok = rt.install([](int level, const std::string& message) {
            __android_log_print(level >= 2 ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO, "3D Skin Layers", "%s",
                                message.c_str());
        });
        if (!ok) return JNI_FALSE;
        if (const char* path = env->GetStringUTFChars(databasePath, nullptr)) {
            std::string error;
            if (!rt.openDatabase(path, std::size_t{32} << 20, error))
                __android_log_print(ANDROID_LOG_WARN, "3D Skin Layers", "Skin database: %s", error.c_str());
            env->ReleaseStringUTFChars(databasePath, path);
        }
    }
    apply(active);
    return JNI_TRUE;
}
