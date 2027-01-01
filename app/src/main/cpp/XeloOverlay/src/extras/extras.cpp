#include <jni.h>
#include <android/log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <bedrocktools/sdk/offsets/UI.hpp>
#include <bedrocktools/sdk/offsets/World.hpp>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

using xelo::GameSignature;

constexpr char kLogTag[] = "XeloEffects";
std::mutex patchMutex;

struct SavedPatch {
    std::uintptr_t address = 0;
    std::array<std::uint8_t, 12> original{};
    bool applied = false;
};

bool restorePatch(SavedPatch& patch, std::size_t size) {
    if (!patch.applied) return true;
    if (!xelo::writeGameBytes(patch.address, patch.original.data(), size)) return false;
    patch.applied = false;
    return true;
}

bool applyPatch(SavedPatch& patch, GameSignature signature,
                const std::uint8_t* replacement, std::size_t size) {
    if (patch.applied) return true;
    if (patch.address == 0) patch.address = xelo::resolveGameSignature(signature);
    if (patch.address == 0) return false;
    if (!xelo::readGameBytes(patch.address, patch.original.data(), size)) return false;
    if (!xelo::writeGameBytes(patch.address, replacement, size)) return false;
    patch.applied = true;
    return true;
}

SavedPatch fullbrightPatch;
SavedPatch nameTagPatch;

// The vanilla third-person name tag is drawn through Minecraft's UI text
// renderer. Hook that renderer only while this mod is enabled, draw the Xelo
// mark at the start of the local player's tag, and move the text to make room.
struct RectangleArea {
    float x0;
    float x1;
    float y0;
    float y1;
};

class Font;
struct TextMeasureData;
struct CaretMeasureData;
enum class TextAlignment : std::uint8_t;

namespace mce {
struct Color {
    float r;
    float g;
    float b;
    float a;
};
} // namespace mce

using DrawTextFn = void (*)(void*, Font&, const RectangleArea&, std::string&&,
        const mce::Color&, float, TextAlignment, const TextMeasureData&,
        const CaretMeasureData&);
using DrawDebugTextFn = void (*)(void*, const RectangleArea&, std::string&&,
        const mce::Color&, float, TextAlignment, const TextMeasureData&,
        const CaretMeasureData&);
using FillRectangleFn = void (*)(void*, const RectangleArea&, const mce::Color&, float);
using GetLocalPlayerFn = void* (*)(void*);

DrawTextFn nameTagDrawTextOriginal = nullptr;
DrawDebugTextFn nameTagDrawDebugTextOriginal = nullptr;
FillRectangleFn nameTagFillRectangle = nullptr;
GetLocalPlayerFn nameTagGetLocalPlayer = nullptr;
GHook nameTagDrawTextHook = nullptr;
GHook nameTagDrawDebugTextHook = nullptr;

std::atomic_bool nameTagIconEnabled{false};
std::mutex nameTagIconMutex;
std::vector<std::uint8_t> nameTagIconPixels;
int nameTagIconWidth = 0;
int nameTagIconHeight = 0;

std::mutex nameTagCacheMutex;
void* nameTagCachedPlayer = nullptr;
std::string nameTagCachedName;
std::string nameTagCachedFilteredName;
std::chrono::steady_clock::time_point nameTagCacheTime{};

std::string cleanNameTagText(const std::string& input) {
    std::string output;
    output.reserve(input.size());
    for (std::size_t index = 0; index < input.size();) {
        const auto value = static_cast<unsigned char>(input[index]);
        // Minecraft color/formatting codes are UTF-8 section signs followed by
        // one format character (for example, §r or §l).
        if (value == 0xC2 && index + 2 < input.size()
                && static_cast<unsigned char>(input[index + 1]) == 0xA7) {
            index += 3;
            continue;
        }
        if (value >= 0x20 && value != 0x7F) output.push_back(input[index]);
        ++index;
    }
    const auto first = output.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    const auto last = output.find_last_not_of(' ');
    return output.substr(first, last - first + 1);
}

void* localPlayerForContext(void* context) {
    if (context == nullptr || nameTagGetLocalPlayer == nullptr) return nullptr;
    auto* client = *reinterpret_cast<void**>(
            static_cast<std::uint8_t*>(context)
            + bedrocktools::sdk::offsets::MinecraftUIRenderContext::mClient);
    return client != nullptr ? nameTagGetLocalPlayer(client) : nullptr;
}

bool isLocalNameTag(void* context, const std::string& text) {
    if (!nameTagIconEnabled.load(std::memory_order_acquire)
            || text.empty() || text.size() > 256) return false;
    void* player = localPlayerForContext(context);
    if (player == nullptr) return false;
    const std::string cleaned = cleanNameTagText(text);
    if (cleaned.empty()) return false;

    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> guard(nameTagCacheMutex);
    if (nameTagCachedPlayer != player
            || now - nameTagCacheTime > std::chrono::milliseconds(500)) {
        const auto* name = reinterpret_cast<const std::string*>(
                static_cast<std::uint8_t*>(player)
                + bedrocktools::sdk::offsets::Player::mName);
        const auto* filtered = reinterpret_cast<const std::string*>(
                static_cast<std::uint8_t*>(player)
                + bedrocktools::sdk::offsets::Actor::mFilteredNameTag);
        nameTagCachedName = name != nullptr && name->size() <= 256
                ? *name : std::string{};
        nameTagCachedFilteredName = filtered != nullptr && filtered->size() <= 256
                ? *filtered : std::string{};
        nameTagCachedPlayer = player;
        nameTagCacheTime = now;
    }
    return cleaned == cleanNameTagText(nameTagCachedName)
            || cleaned == cleanNameTagText(nameTagCachedFilteredName);
}

float drawNameTagIcon(void* context, const RectangleArea& rectangle,
                      float alpha, float& offset) {
    offset = 0.0f;
    if (context == nullptr || nameTagFillRectangle == nullptr
            || !std::isfinite(alpha) || alpha <= 0.01f) return 0.0f;

    std::vector<std::uint8_t> pixels;
    int width = 0;
    int height = 0;
    {
        std::lock_guard<std::mutex> guard(nameTagIconMutex);
        if (nameTagIconPixels.empty() || nameTagIconWidth <= 0 || nameTagIconHeight <= 0) {
            return 0.0f;
        }
        pixels = nameTagIconPixels;
        width = nameTagIconWidth;
        height = nameTagIconHeight;
    }
    const std::size_t expected = static_cast<std::size_t>(width)
            * static_cast<std::size_t>(height) * 4;
    if (pixels.size() != expected) return 0.0f;

    const float textHeight = rectangle.y1 - rectangle.y0;
    const float size = std::isfinite(textHeight) && textHeight > 0.0f
            ? std::clamp(textHeight, 8.0f, 14.0f) : 10.0f;
    if (!std::isfinite(rectangle.x0) || !std::isfinite(rectangle.y0)
            || !std::isfinite(size) || size <= 0.0f) return 0.0f;

    constexpr float padding = 2.0f;
    const float cellWidth = size / static_cast<float>(width);
    const float cellHeight = size / static_cast<float>(height);
    bool drewPixel = false;
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const auto* pixel = pixels.data()
                    + (static_cast<std::size_t>(row) * static_cast<std::size_t>(width)
                    + static_cast<std::size_t>(column)) * 4;
            const float pixelAlpha = static_cast<float>(pixel[3]) / 255.0f;
            if (pixelAlpha <= 0.0f) continue;
            const RectangleArea cell{
                rectangle.x0 + static_cast<float>(column) * cellWidth,
                rectangle.x0 + static_cast<float>(column + 1) * cellWidth,
                rectangle.y0 + static_cast<float>(row) * cellHeight,
                rectangle.y0 + static_cast<float>(row + 1) * cellHeight,
            };
            const mce::Color color{
                static_cast<float>(pixel[0]) / 255.0f,
                static_cast<float>(pixel[1]) / 255.0f,
                static_cast<float>(pixel[2]) / 255.0f,
                1.0f,
            };
            nameTagFillRectangle(context, cell, color,
                    std::clamp(alpha, 0.0f, 1.0f) * pixelAlpha);
            drewPixel = true;
        }
    }
    if (drewPixel) offset = size + padding;
    return offset;
}

void nameTagDrawTextDetour(void* context, Font& font, const RectangleArea& rectangle,
                           std::string&& text, const mce::Color& color, float alpha,
                           TextAlignment alignment, const TextMeasureData& measure,
                           const CaretMeasureData& caret) {
    if (nameTagDrawTextOriginal == nullptr) return;
    float offset = 0.0f;
    if (isLocalNameTag(context, text)) {
        drawNameTagIcon(context, rectangle, alpha, offset);
    }
    if (offset > 0.0f) {
        RectangleArea shifted = rectangle;
        shifted.x0 += offset;
        shifted.x1 += offset;
        nameTagDrawTextOriginal(context, font, shifted, std::move(text), color, alpha,
                alignment, measure, caret);
        return;
    }
    nameTagDrawTextOriginal(context, font, rectangle, std::move(text), color, alpha,
            alignment, measure, caret);
}

void nameTagDrawDebugTextDetour(void* context, const RectangleArea& rectangle,
                                std::string&& text, const mce::Color& color, float alpha,
                                TextAlignment alignment, const TextMeasureData& measure,
                                const CaretMeasureData& caret) {
    if (nameTagDrawDebugTextOriginal == nullptr) return;
    float offset = 0.0f;
    if (isLocalNameTag(context, text)) {
        drawNameTagIcon(context, rectangle, alpha, offset);
    }
    if (offset > 0.0f) {
        RectangleArea shifted = rectangle;
        shifted.x0 += offset;
        shifted.x1 += offset;
        nameTagDrawDebugTextOriginal(context, shifted, std::move(text), color, alpha,
                alignment, measure, caret);
        return;
    }
    nameTagDrawDebugTextOriginal(context, rectangle, std::move(text), color, alpha,
            alignment, measure, caret);
}

bool installNameTagIconHooks() {
    const bool textReady = nameTagDrawTextHook != nullptr
            && nameTagDrawTextOriginal != nullptr;
    const bool debugReady = nameTagDrawDebugTextHook != nullptr
            && nameTagDrawDebugTextOriginal != nullptr;
    if ((textReady || debugReady) && nameTagGetLocalPlayer != nullptr
            && nameTagFillRectangle != nullptr) return true;

    GlossInit(false);
    const std::uintptr_t localPlayer = xelo::resolveGameSignature(
            GameSignature::ClientInstanceGetLocalPlayer);
    if (localPlayer != 0) {
        nameTagGetLocalPlayer = reinterpret_cast<GetLocalPlayerFn>(localPlayer);
    }
    const std::uintptr_t fillRectangle = xelo::resolveGameSignature(
            GameSignature::MinecraftUIRenderContextFillRectangle);
    if (fillRectangle != 0) {
        nameTagFillRectangle = reinterpret_cast<FillRectangleFn>(fillRectangle);
    }

    const std::uintptr_t drawText = xelo::resolveGameSignature(
            GameSignature::MinecraftUIRenderContextDrawText);
    if (drawText != 0 && nameTagDrawTextHook == nullptr) {
        GHook hook = GlossHook(reinterpret_cast<void*>(drawText),
                reinterpret_cast<void*>(&nameTagDrawTextDetour),
                reinterpret_cast<void**>(&nameTagDrawTextOriginal));
        if (hook != nullptr && nameTagDrawTextOriginal != nullptr) {
            nameTagDrawTextHook = hook;
        } else {
            if (hook != nullptr) GlossHookDelete(hook);
            nameTagDrawTextOriginal = nullptr;
        }
    }

    const std::uintptr_t drawDebugText = xelo::resolveGameSignature(
            GameSignature::MinecraftUIRenderContextDrawDebugText);
    if (drawDebugText != 0 && nameTagDrawDebugTextHook == nullptr) {
        GHook hook = GlossHook(reinterpret_cast<void*>(drawDebugText),
                reinterpret_cast<void*>(&nameTagDrawDebugTextDetour),
                reinterpret_cast<void**>(&nameTagDrawDebugTextOriginal));
        if (hook != nullptr && nameTagDrawDebugTextOriginal != nullptr) {
            nameTagDrawDebugTextHook = hook;
        } else {
            if (hook != nullptr) GlossHookDelete(hook);
            nameTagDrawDebugTextOriginal = nullptr;
        }
    }

    const bool installedText = nameTagDrawTextHook != nullptr
            && nameTagDrawTextOriginal != nullptr;
    const bool installedDebugText = nameTagDrawDebugTextHook != nullptr
            && nameTagDrawDebugTextOriginal != nullptr;
    return nameTagGetLocalPlayer != nullptr && nameTagFillRectangle != nullptr
            && (installedText || installedDebugText);
}

void setNameTagIconEnabled(bool enabled) {
    if (!enabled) {
        nameTagIconEnabled.store(false, std::memory_order_release);
        return;
    }
    if (!installNameTagIconHooks()) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Name tag icon hooks are unavailable; keeping the vanilla name tag");
    }
    nameTagIconEnabled.store(true, std::memory_order_release);
}

bool setFullbright(bool enabled) {
    std::lock_guard<std::mutex> guard(patchMutex);
    if (!enabled) return restorePatch(fullbrightPatch, fullbrightPatch.original.size());

    // Return the maximum light value from the small brightness helper. These are
    // ARM64 instructions, not host-side addresses or a game-version-independent patch.
    constexpr std::array<std::uint32_t, 3> instructions = {
        0x52A88F40, 0x1E270000, 0xD65F03C0
    };
    std::array<std::uint8_t, 12> replacement{};
    std::memcpy(replacement.data(), instructions.data(), replacement.size());
    return applyPatch(fullbrightPatch, GameSignature::Fullbright,
            replacement.data(), replacement.size());
}

bool setNameTag(bool enabled) {
    std::lock_guard<std::mutex> guard(patchMutex);
    if (!enabled) {
        nameTagIconEnabled.store(false, std::memory_order_release);
        return restorePatch(nameTagPatch, sizeof(std::uint32_t));
    }

    // Skip the branch that suppresses the local player's third-person name tag.
    constexpr std::uint32_t nop = 0xD503201F;
    if (!applyPatch(nameTagPatch, GameSignature::NameTagThirdPerson,
            reinterpret_cast<const std::uint8_t*>(&nop), sizeof(nop))) return false;
    setNameTagIconEnabled(true);
    return true;
}

using SetupFogFn = void (*)(void*, void*, float);
SetupFogFn setupFogOriginal = nullptr;
GHook setupFogHook = nullptr;
std::atomic_bool noFogEnabled{false};

// Offsets for the ARM64 LevelRendererPlayer layout used by this client.
constexpr std::size_t kFogStartOffset = 0x434;
constexpr std::size_t kFogEndOffset = 0x438;
constexpr std::size_t kFogDensityOffset = 0x45C;

void setupFogDetour(void* renderer, void* screenContext, float value) {
    if (setupFogOriginal == nullptr) return;
    setupFogOriginal(renderer, screenContext, value);
    if (!noFogEnabled.load(std::memory_order_acquire) || renderer == nullptr) return;

    auto* base = reinterpret_cast<std::uint8_t*>(renderer);
    *reinterpret_cast<float*>(base + kFogStartOffset) = 999999.0f;
    *reinterpret_cast<float*>(base + kFogEndOffset) = 1000000.0f;
    *reinterpret_cast<float*>(base + kFogDensityOffset) = 0.0f;
}

bool setNoFog(bool enabled) {
    if (!enabled) {
        // The original function runs on every call, so the next fog update restores
        // the game's values. Keeping the hook installed also avoids unhook races.
        noFogEnabled.store(false, std::memory_order_release);
        return true;
    }
    if (setupFogHook != nullptr) {
        noFogEnabled.store(true, std::memory_order_release);
        return true;
    }

    std::lock_guard<std::mutex> guard(patchMutex);
    if (setupFogHook != nullptr) {
        noFogEnabled.store(true, std::memory_order_release);
        return true;
    }
    const std::uintptr_t address = xelo::resolveGameSignature(GameSignature::SetupFogPlayer);
    if (address == 0) return false;
    // Direct inline hooks do not require GlossHook's linker hooks.
    GlossInit(false);
    GHook hook = GlossHook(reinterpret_cast<void*>(address),
            reinterpret_cast<void*>(&setupFogDetour),
            reinterpret_cast<void**>(&setupFogOriginal));
    if (hook == nullptr || setupFogOriginal == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        setupFogOriginal = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Could not install fog hook");
        return false;
    }
    setupFogHook = hook;
    noFogEnabled.store(true, std::memory_order_release);
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FullbrightMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setFullbright(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NoFogMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setNoFog(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NameTagMod_patchNametag(
        JNIEnv*, jclass) {
    return setNameTag(true) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NameTagMod_unpatchNametag(
        JNIEnv*, jclass) {
    return setNameTag(false) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NameTagMod_setNametagIcon(
        JNIEnv* env, jclass, jbyteArray pixels, jint width, jint height) {
    if (pixels == nullptr || width <= 0 || height <= 0 || width > 64 || height > 64) {
        return JNI_FALSE;
    }
    const std::size_t expected = static_cast<std::size_t>(width)
            * static_cast<std::size_t>(height) * 4;
    const jsize length = env->GetArrayLength(pixels);
    if (length < 0 || static_cast<std::size_t>(length) != expected) return JNI_FALSE;

    std::vector<std::uint8_t> copy(expected);
    env->GetByteArrayRegion(pixels, 0, length, reinterpret_cast<jbyte*>(copy.data()));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return JNI_FALSE;
    }
    {
        std::lock_guard<std::mutex> guard(nameTagIconMutex);
        nameTagIconPixels = std::move(copy);
        nameTagIconWidth = width;
        nameTagIconHeight = height;
    }
    return JNI_TRUE;
}
