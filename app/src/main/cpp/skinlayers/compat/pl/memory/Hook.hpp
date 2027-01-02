#pragma once
// Xelo adapter: the small part of preloader-android's hook API used by Runtime.cpp.
#include <utility>
#include "pl/Gloss.h"

namespace pl::memory {

enum class HookPriority { Highest = 0, Normal = 200 };

class HookHandle {
public:
    HookHandle(void* target, void* detour, void** original, HookPriority priority)
        : mHook(install(target, detour, original, priority)) {}
    HookHandle(HookHandle&& o) noexcept : mHook(std::exchange(o.mHook, nullptr)) {}
    HookHandle& operator=(HookHandle&&) = delete;
    HookHandle(const HookHandle&) = delete;
    ~HookHandle() {
        if (mHook != nullptr) GlossHookDelete(mHook);
    }
    [[nodiscard]] bool installed() const { return mHook != nullptr; }

private:
    static GHook install(void* target, void* detour, void** original, HookPriority priority) {
        if (target == nullptr || detour == nullptr || original == nullptr) return nullptr;
        // These are direct inline hooks; linker hooks are neither needed nor safe
        // to initialize from the skin-layer JNI thread.
        (void)priority;
        GlossInit(false);
        GHook handle = GlossHook(target, detour, original);
        if (handle != nullptr && *original == nullptr) {
            GlossHookDelete(handle);
            return nullptr;
        }
        return handle;
    }

    GHook mHook = nullptr;
};

}  // namespace pl::memory
