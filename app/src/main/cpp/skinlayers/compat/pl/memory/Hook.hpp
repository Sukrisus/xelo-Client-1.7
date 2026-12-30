#pragma once
// Xelo adapter: the small part of preloader-android's hook API used by Runtime.cpp.
#include <utility>
#include "pl/Hook.h"

namespace pl::memory {

enum class HookPriority { Highest = 0, Normal = 200 };

class HookHandle {
public:
    HookHandle(void* target, void* detour, void** original, HookPriority priority)
        : mTarget(target), mDetour(detour),
          mInstalled(pl::hook::pl_hook(target, detour, original,
                                       static_cast<pl::hook::Priority>(priority)) == 0) {}
    HookHandle(HookHandle&& o) noexcept
        : mTarget(o.mTarget), mDetour(o.mDetour), mInstalled(std::exchange(o.mInstalled, false)) {}
    HookHandle& operator=(HookHandle&&) = delete;
    HookHandle(const HookHandle&) = delete;
    ~HookHandle() {
        if (mInstalled) pl::hook::pl_unhook(mTarget, mDetour);
    }
    [[nodiscard]] bool installed() const { return mInstalled; }

private:
    void* mTarget;
    void* mDetour;
    bool mInstalled;
};

}  // namespace pl::memory
