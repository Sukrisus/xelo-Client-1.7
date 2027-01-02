// Debug data layout adapted from BedrockTools' Debug Menu. The screen itself
// uses the launcher's Java-style F3 presentation rather than BedrockTools' UI.
//
// MIT License
// Copyright (c) 2026 RadiantByte
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <random>
#include <string>

#include <bedrocktools/sdk/offsets/World.hpp>

#include "../input/native_client.h"

namespace {

constexpr char kLogTag[] = "XeloDebugMenu";

struct PlayerSnapshot {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
    float yaw = 0.f;
    float pitch = 0.f;
    float velocityX = 0.f;
    float velocityY = 0.f;
    float velocityZ = 0.f;
    float speed = 0.f;
    std::chrono::steady_clock::time_point updatedAt{};
    bool valid = false;
};

std::atomic_bool enabled{false};
std::mutex snapshotMutex;
PlayerSnapshot snapshot;

template <class T>
T readValue(const void* object, std::size_t offset) {
    T value{};
    std::memcpy(&value, static_cast<const std::uint8_t*>(object) + offset, sizeof(T));
    return value;
}

int coordinateToInt(double value) {
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

int positiveModulo(int value, int modulus) {
    int result = value % modulus;
    return result < 0 ? result + modulus : result;
}

void playerUpdated(void* player) {
    if (!enabled.load(std::memory_order_acquire)) return;

    PlayerSnapshot next;
    if (player != nullptr) {
        void* state = readValue<void*>(player,
                bedrocktools::sdk::offsets::Actor::mStateVectorComponent);
        void* rotation = readValue<void*>(player,
                bedrocktools::sdk::offsets::Actor::mActorRotationComponent);
        if (state != nullptr && rotation != nullptr) {
            next.x = readValue<float>(state, 0);
            next.y = readValue<float>(state, 4);
            next.z = readValue<float>(state, 8);
            // Bedrock stores pitch in X and yaw in Y for this component.
            next.pitch = readValue<float>(rotation, 0);
            next.yaw = readValue<float>(rotation, 4);
            next.valid = std::isfinite(next.x) && std::isfinite(next.y)
                    && std::isfinite(next.z) && std::isfinite(next.yaw)
                    && std::isfinite(next.pitch);
        }
    }

    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(snapshotMutex);
    if (next.valid) next.updatedAt = now;
    if (next.valid && snapshot.valid) {
        const float dx = next.x - snapshot.x;
        const float dy = next.y - snapshot.y;
        const float dz = next.z - snapshot.z;
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        const double elapsed = std::chrono::duration<double>(now - snapshot.updatedAt).count();
        if (distanceSquared <= 100.f && elapsed > 0.0 && elapsed <= 1.0) {
            // ClientInstance::update is not guaranteed to run at 20 Hz. Use the
            // actual sample interval rather than inflating velocity per frame.
            const double safeElapsed = elapsed < 0.001 ? 0.001 : elapsed;
            next.velocityX = static_cast<float>(dx / safeElapsed);
            next.velocityY = static_cast<float>(dy / safeElapsed);
            next.velocityZ = static_cast<float>(dz / safeElapsed);
            const float instantaneousSpeed = static_cast<float>(
                    std::sqrt(static_cast<double>(distanceSquared)) / safeElapsed);
            next.speed = snapshot.speed * 0.8f + instantaneousSpeed * 0.2f;
        }
        // A large jump or a long pause is not movement velocity.
    }
    snapshot = next;
}

void clearSnapshot() {
    std::lock_guard<std::mutex> lock(snapshotMutex);
    snapshot = {};
}

bool setEnabled(bool value) {
    if (!value) {
        enabled.store(false, std::memory_order_release);
        nativeClientSetPlayerListener(nullptr);
        clearSnapshot();
        return true;
    }

    if (!installNativeClientReader()) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Debug Menu player reader is unavailable for this game build");
        return false;
    }
    clearSnapshot();
    nativeClientSetPlayerListener(&playerUpdated);
    enabled.store(true, std::memory_order_release);
    return true;
}

std::string debugText() {
    PlayerSnapshot current;
    {
        std::lock_guard<std::mutex> lock(snapshotMutex);
        current = snapshot;
    }
    if (!enabled.load(std::memory_order_acquire) || !current.valid) return {};

    const int blockX = coordinateToInt(std::floor(static_cast<double>(current.x)));
    const int blockY = coordinateToInt(std::floor(static_cast<double>(current.y)));
    const int blockZ = coordinateToInt(std::floor(static_cast<double>(current.z)));
    const int chunkX = coordinateToInt(std::floor(static_cast<double>(current.x) / 16.0));
    const int chunkZ = coordinateToInt(std::floor(static_cast<double>(current.z) / 16.0));

    float facingYaw = std::fmod(current.yaw + 180.f, 360.f);
    if (facingYaw < 0.f) facingYaw += 360.f;
    const char* facing = "North";
    if (facingYaw >= 45.f && facingYaw < 135.f) facing = "East";
    else if (facingYaw >= 135.f && facingYaw < 225.f) facing = "South";
    else if (facingYaw >= 225.f && facingYaw < 315.f) facing = "West";

    const std::uint32_t seed = static_cast<std::uint32_t>(chunkX) * 0x1f1f1f1fu
            ^ static_cast<std::uint32_t>(chunkZ);
    std::mt19937 random(seed);
    const bool slimeChunk = random() % 10 == 0;

    char lines[768];
    std::snprintf(lines, sizeof(lines),
            "XYZ: %.2f / %.2f / %.2f\n"
            "Block: %d %d %d\n"
            "Chunk Relative: %d %d %d\n"
            "Chunk: %d %d\n"
            "Facing: %s (%.1f / %.1f)\n"
            "Slime Chunk: %s\n"
            "Speed: %.2f blocks/s\n"
            "Velocity: %.2f / %.2f / %.2f blocks/s\n",
            current.x, current.y, current.z, blockX, blockY, blockZ,
            positiveModulo(blockX, 16), positiveModulo(blockY, 16),
            positiveModulo(blockZ, 16), chunkX, chunkZ, facing, current.yaw,
            current.pitch, slimeChunk ? "YES" : "NO", current.speed,
            current.velocityX, current.velocityY, current.velocityZ);
    return lines;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_DebugMenuMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean value) {
    return setEnabled(value == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_DebugMenuMod_nativeGetDebugText(
        JNIEnv* env, jclass) {
    const std::string text = debugText();
    return env->NewStringUTF(text.c_str());
}
