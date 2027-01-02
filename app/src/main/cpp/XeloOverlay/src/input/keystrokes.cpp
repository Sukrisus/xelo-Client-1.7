#include <jni.h>
#include <android/log.h>
#include <elf.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string_view>

#include <bedrocktools/sdk/input/MoveInput.hpp>

#include "native_client.h"

namespace {

constexpr char kLogTag[] = "XeloKeystrokes";

// These addresses were resolved from the supplied BedrockTools signatures
// against the exact ARM64 library identified by the build ID below. The
// ClientInstance vtable contains update at slot 11 (byte offset 0x58), matching
// the reference UpdateSlot. Keystrokes deliberately does not hook NormalTick:
// FreeLook and WorldEdit already own that path.
constexpr std::uintptr_t kClientUpdateRva = 0x90D3AEC;
constexpr std::uintptr_t kGetLocalPlayerRva = 0x90D801C;
constexpr std::uintptr_t kClientInstanceVtableRva = 0x13AA5838;
constexpr std::size_t kClientUpdateVtableSlot = 11;
static_assert(kClientUpdateVtableSlot * sizeof(void*) == 0x58);
constexpr std::uint64_t kSampleTimeoutMs = 250;

constexpr unsigned char kGameBuildId[] = {
    0xfe, 0x42, 0xaf, 0x05, 0x77, 0x97, 0x17, 0x40, 0xc9, 0x2f,
    0xf1, 0x8c, 0xd3, 0x29, 0x78, 0xef, 0x42, 0x87, 0xd8, 0x24
};

constexpr std::uint32_t kForward = 1u << 0;
constexpr std::uint32_t kLeft = 1u << 1;
constexpr std::uint32_t kBackward = 1u << 2;
constexpr std::uint32_t kRight = 1u << 3;
constexpr std::uint32_t kJump = 1u << 4;

using ClientUpdateFn = bool (*)(void*, bool, bool);
using GetLocalPlayerFn = void* (*)(void*);

std::uintptr_t gameBase = 0;
ClientUpdateFn clientUpdateOriginal = nullptr;
GetLocalPlayerFn getLocalOriginal = nullptr;
std::mutex installMutex;
std::atomic_bool initialized{false};
std::atomic_bool active{false};
std::atomic_bool stateValid{false};
std::atomic<void*> activeClient{nullptr};
std::atomic<std::uint32_t> inputState{0};
std::atomic<std::uint64_t> lastSampleMs{0};
std::atomic<std::uint64_t> inputEpoch{0};
std::mutex stateMutex;

int findGame(dl_phdr_info* info, std::size_t, void*) {
    if (info->dlpi_name == nullptr) return 0;
    std::string_view name(info->dlpi_name);
    const std::size_t slash = name.find_last_of('/');
    if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
    if (name != "libminecraftpe.so") return 0;

    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& header = info->dlpi_phdr[i];
        if (header.p_type != PT_NOTE) continue;
        auto* cursor = reinterpret_cast<const unsigned char*>(
                info->dlpi_addr + header.p_vaddr);
        const auto* end = cursor + header.p_filesz;
        while (end - cursor >= static_cast<std::ptrdiff_t>(sizeof(Elf64_Nhdr))) {
            const auto* note = reinterpret_cast<const Elf64_Nhdr*>(cursor);
            cursor += sizeof(Elf64_Nhdr);
            const std::size_t namesSize = (note->n_namesz + 3u) & ~std::size_t(3u);
            const std::size_t descSize = (note->n_descsz + 3u) & ~std::size_t(3u);
            if (namesSize + descSize > static_cast<std::size_t>(end - cursor)) break;
            if (note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4
                    && std::memcmp(cursor, "GNU", 4) == 0
                    && note->n_descsz == sizeof(kGameBuildId)
                    && std::memcmp(cursor + namesSize, kGameBuildId, sizeof(kGameBuildId)) == 0) {
                gameBase = info->dlpi_addr;
                return 1;
            }
            cursor += namesSize + descSize;
        }
    }
    return 0;
}

std::uint64_t nowMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<
            std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool stateHas(const MoveInputState& state, MoveInputState::Flag flag) {
    return state.test(flag);
}

void addAnalogDirections(const MoveInputState& state, bool& forward, bool& backward,
                         bool& left, bool& right) {
    const float x = state.mAnalogMoveVector.x;
    const float y = state.mAnalogMoveVector.y;
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    constexpr float threshold = 0.05f;
    if (y > threshold) forward = true;
    if (y < -threshold) backward = true;
    // Bedrock's raw move vector is left-positive on X, as in the reference
    // Keystrokes module in the verified BedrockTools ZIP.
    if (x > threshold) left = true;
    if (x < -threshold) right = true;
}

std::uint32_t readInputState(const MoveInputComponent& input) {
    const MoveInputState& raw = input.mRawInputState;
    bool forward = stateHas(raw, MoveInputState::Flag::Up)
            || stateHas(raw, MoveInputState::Flag::UpLeft)
            || stateHas(raw, MoveInputState::Flag::UpRight);
    bool backward = stateHas(raw, MoveInputState::Flag::Down)
            || stateHas(raw, MoveInputState::Flag::DownLeft)
            || stateHas(raw, MoveInputState::Flag::DownRight);
    bool left = stateHas(raw, MoveInputState::Flag::Left)
            || stateHas(raw, MoveInputState::Flag::UpLeft)
            || stateHas(raw, MoveInputState::Flag::DownLeft);
    bool right = stateHas(raw, MoveInputState::Flag::Right)
            || stateHas(raw, MoveInputState::Flag::UpRight)
            || stateHas(raw, MoveInputState::Flag::DownRight);
    addAnalogDirections(raw, forward, backward, left, right);

    std::uint32_t result = 0;
    if (forward) result |= kForward;
    if (left) result |= kLeft;
    if (backward) result |= kBackward;
    if (right) result |= kRight;
    if (stateHas(raw, MoveInputState::Flag::JumpDown)) result |= kJump;
    return result;
}

void clearInputLocked() {
    // Increment while holding stateMutex. A detour carrying the previous epoch
    // can then never publish over this invalidation.
    inputEpoch.fetch_add(1, std::memory_order_acq_rel);
    stateValid.store(false, std::memory_order_release);
    inputState.store(0, std::memory_order_relaxed);
    lastSampleMs.store(0, std::memory_order_relaxed);
}

void invalidateInput() {
    std::lock_guard<std::mutex> lock(stateMutex);
    clearInputLocked();
}

void updateInput(void* player, std::uint64_t epoch) {
    if (!active.load(std::memory_order_acquire)
            || epoch != inputEpoch.load(std::memory_order_acquire)) return;

    MoveInputComponent* input = nullptr;
    if (player != nullptr) {
        // Actor::mEntityContext points to EntityContext; its ENTT registry is at
        // context+0x8 and the entity id is at context+0x10 in this build.
        void* context = reinterpret_cast<char*>(player)
                + bedrocktools::sdk::offsets::Actor::mEntityContext;
        input = bedrocktools::sdk::nativeMoveInputComponent(context);
    }

    const std::uint32_t state = input != nullptr ? readInputState(*input) : 0;
    const std::uint64_t sample = input != nullptr ? nowMs() : 0;
    std::lock_guard<std::mutex> lock(stateMutex);
    if (!active.load(std::memory_order_acquire)
            || epoch != inputEpoch.load(std::memory_order_acquire)) return;
    if (input == nullptr) {
        clearInputLocked();
        return;
    }
    inputState.store(state, std::memory_order_relaxed);
    lastSampleMs.store(sample, std::memory_order_relaxed);
    stateValid.store(true, std::memory_order_release);
}

bool clientUpdateDetour(void* client, bool first, bool second) {
    if (clientUpdateOriginal == nullptr) return false;
    activeClient.store(client, std::memory_order_release);
    const std::uint64_t epoch = inputEpoch.load(std::memory_order_acquire);
    const bool result = clientUpdateOriginal(client, first, second);
    const bool sampleInput = active.load(std::memory_order_acquire)
            && epoch == inputEpoch.load(std::memory_order_acquire);
    const bool samplePlayer = sampleInput || nativeClientHasPlayerListener();
    // Call the original update first so FreeLook's existing inline hook and
    // the game update both run. Resolve the player on this game thread only
    // when an input or debug listener needs it.
    void* player = samplePlayer && client != nullptr && getLocalOriginal != nullptr
            ? getLocalOriginal(client) : nullptr;
    if (sampleInput) updateInput(player, epoch);
    if (nativeClientHasPlayerListener()) nativeClientPlayerUpdated(player);
    return result;
}

struct RelroQuery {
    std::uintptr_t base;
    std::uintptr_t slot;
};

int findRelro(dl_phdr_info* info, std::size_t, void* data) {
    auto& query = *static_cast<RelroQuery*>(data);
    if (info->dlpi_addr != query.base) return 0;
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& header = info->dlpi_phdr[i];
        if (header.p_type != PT_GNU_RELRO) continue;
        const std::uintptr_t begin = info->dlpi_addr + header.p_vaddr;
        const std::uintptr_t end = begin + header.p_memsz;
        if (query.slot >= begin && query.slot <= end
                && end - query.slot >= sizeof(void*)) return 1;
    }
    return 0;
}

bool slotInRelro(std::uintptr_t slot) {
    RelroQuery query{gameBase, slot};
    return dl_iterate_phdr(findRelro, &query) != 0;
}

bool replaceClientUpdateSlot(void** slot, void* expected, void* replacement) {
    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(slot);
    if (slot == nullptr || address % alignof(void*) != 0 || !slotInRelro(address)) return false;
    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    if (pageSizeValue <= 0) return false;
    const std::size_t pageSize = static_cast<std::size_t>(pageSizeValue);
    void* page = reinterpret_cast<void*>(address - address % pageSize);
    if (mprotect(page, pageSize, PROT_READ | PROT_WRITE) != 0) return false;

    const bool changed = __atomic_compare_exchange_n(slot, &expected, replacement, false,
            __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    const bool restored = mprotect(page, pageSize, PROT_READ) == 0;
    if (!restored) {
        if (changed) {
            void* current = replacement;
            __atomic_compare_exchange_n(slot, &current, expected, false,
                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
        }
        mprotect(page, pageSize, PROT_READ);
        return false;
    }
    return changed;
}

bool install() {
    if (initialized.load(std::memory_order_acquire)) return true;
    std::lock_guard<std::mutex> guard(installMutex);
    if (initialized.load(std::memory_order_relaxed)) return true;

    gameBase = 0;
    dl_iterate_phdr(findGame, nullptr);
    if (gameBase == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Keystrokes native input requires Minecraft 1.26.71 ARM64");
        return false;
    }

    auto** vtable = reinterpret_cast<void**>(gameBase + kClientInstanceVtableRva);
    void** slot = vtable + kClientUpdateVtableSlot;
    void* expected = reinterpret_cast<void*>(gameBase + kClientUpdateRva);
    void* current = *slot;
    if (current != expected) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "ClientInstance update vtable entry does not match this build");
        return false;
    }

    clientUpdateOriginal = reinterpret_cast<ClientUpdateFn>(current);
    getLocalOriginal = reinterpret_cast<GetLocalPlayerFn>(gameBase + kGetLocalPlayerRva);
    if (!replaceClientUpdateSlot(slot, current, reinterpret_cast<void*>(&clientUpdateDetour))) {
        clientUpdateOriginal = nullptr;
        getLocalOriginal = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not install the ClientInstance input reader");
        return false;
    }
    initialized.store(true, std::memory_order_release);
    return true;
}

} // namespace

bool keystrokesInstallReader() {
    return install();
}

std::uintptr_t keystrokesReaderGameBase() {
    return gameBase;
}

void* keystrokesReaderActiveClient() {
    return activeClient.load(std::memory_order_acquire);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_KeystrokesMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean value) {
    const bool requested = value == JNI_TRUE;
    // Keep sampling disabled while installing or changing sessions. The epoch
    // and mutex make an already-running detour unable to publish an old sample.
    active.store(false, std::memory_order_release);
    if (requested && !install()) {
        invalidateInput();
        return JNI_FALSE;
    }
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        clearInputLocked();
        if (requested) active.store(true, std::memory_order_release);
    }
    return JNI_TRUE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_KeystrokesMod_nativeGetInputState(
        JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(stateMutex);
    if (!active.load(std::memory_order_acquire)
            || !stateValid.load(std::memory_order_acquire)) return -1;
    const std::uint64_t sample = lastSampleMs.load(std::memory_order_acquire);
    const std::uint64_t now = nowMs();
    if (sample == 0 || now < sample || now - sample > kSampleTimeoutMs) {
        clearInputLocked();
        return -1;
    }
    return static_cast<jint>(inputState.load(std::memory_order_relaxed));
}
