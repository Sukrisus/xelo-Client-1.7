#include <jni.h>
#include <android/log.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <vector>

#include "common/game_signatures.h"
#include "pl/Gloss.h"
#include "handedness_matrix.h"

namespace {

constexpr char kLogTag[] = "XeloHandedness";

// Matrix offsets and the hook shapes come from the supplied BedrockTools View
// Model reference. The default-transform helper uses the newer eight-argument
// shape; its parameter roles are checked at the call sites below rather than
// copied from the older declaration with separate scale/JSON arguments. Keep
// the render flags unchanged: the two RenderHand calls select different items
// and different original screen sides.
constexpr std::size_t kRenderContextMatrixStackWrapper = 0x28;
constexpr std::size_t kMatrixStackWrapperMatrixStack = 0x18;
constexpr std::size_t kMatrixStackBlocks = 0x50;
constexpr std::size_t kMatrixStackStart = 0x68;
constexpr std::size_t kMatrixStackSize = 0x70;
constexpr std::size_t kMatrixElementsPerBlock = 64; // 4096 / sizeof(Mat4)
constexpr int kFirstPersonPass = 1 << 0;
constexpr int kItem2D = 1 << 3;
constexpr int kItem3D = 1 << 4;

using RenderFirstPersonFn = void (*)(void*, void*, void*, int);
using RenderHandFn = void (*)(void*, void*, void*, int, float);
using ActorRenderDispatcherFn = void (*)(void*, void*, void*, void*, void*, int);
using RenderItemFn = void (*)(void*, void*, void*, void*, int, int, int, int);
using TransformWorldMatrixFromJsonFn = void (*)(void*, void*, int, int, float);
using ApplyDefaultItemTransformsFn = std::uint8_t (*)(
        void*, void*, void*, void*, void*, void*, std::uint32_t, const void*);
using RenderObjectFn = void (*)(void*, void*, void*, void*, int);

std::mutex hookMutex;
std::atomic_bool handednessEnabled{false};

GHook renderFirstPersonHook = nullptr;
GHook renderHandHook = nullptr;
GHook actorRenderDispatcherHook = nullptr;
GHook renderItemHook = nullptr;
GHook transformWorldMatrixHook = nullptr;
GHook applyDefaultTransformsHook = nullptr;
GHook renderObjectHook = nullptr;

RenderFirstPersonFn originalRenderFirstPerson = nullptr;
RenderHandFn originalRenderHand = nullptr;
ActorRenderDispatcherFn originalActorRenderDispatcher = nullptr;
RenderItemFn originalRenderItem = nullptr;
TransformWorldMatrixFromJsonFn originalTransformWorldMatrix = nullptr;
ApplyDefaultItemTransformsFn originalApplyDefaultTransforms = nullptr;
RenderObjectFn originalRenderObject = nullptr;

using xelo::handedness::Mat4;
using xelo::handedness::MatrixBase;

struct FirstPersonFrame {
    void* renderContext;
    MatrixBase base;
    MatrixBase mainBase;
};

struct HandFrame {
    void* renderContext;
    bool mainHand;
    MatrixBase base;
};

struct RenderState {
    void* renderContext;
    bool mainHand;
    bool firstPerson;
    bool blockItem;
    MatrixBase base;
    MatrixBase itemBase;
    bool jsonTransform = false;
};

thread_local FirstPersonFrame* currentFirstPerson = nullptr;
thread_local HandFrame* currentHand = nullptr;
thread_local RenderState* currentRenderState = nullptr;

std::uintptr_t normalizeAddress(std::uintptr_t address) {
    if constexpr (sizeof(std::uintptr_t) == 8) {
        // AArch64 pointer-authentication tags occupy the top byte.
        return address & 0x00ffffffffffffffULL;
    }
    return address;
}

bool readable(std::uintptr_t address, std::size_t size) {
    address = normalizeAddress(address);
    if (address == 0 || size == 0
            || address > std::numeric_limits<std::uintptr_t>::max() - (size - 1)) {
        return false;
    }
    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    const std::size_t pageSize = pageSizeValue > 0
            ? static_cast<std::size_t>(pageSizeValue) : 4096;
    if (pageSize == 0 || (pageSize & (pageSize - 1)) != 0) return false;
    const std::uintptr_t firstPage = address & ~(pageSize - 1);
    const std::uintptr_t lastPage = (address + size - 1) & ~(pageSize - 1);
    if (lastPage < firstPage
            || lastPage - firstPage > std::numeric_limits<std::uintptr_t>::max() - pageSize) {
        return false;
    }
    const std::size_t length = lastPage - firstPage + pageSize;
    const std::size_t pageCount = length / pageSize;
    thread_local std::vector<unsigned char> residency;
    residency.resize(pageCount);
    // mincore checks mapped pages without opening /proc/self/maps on the
    // render thread. All reads in this module are small pointer/matrix reads.
    return mincore(reinterpret_cast<void*>(firstPage), length, residency.data()) == 0;
}

bool readBytes(std::uintptr_t address, void* destination, std::size_t size) {
    if (destination == nullptr || !readable(address, size)) return false;
    std::memcpy(destination, reinterpret_cast<const void*>(normalizeAddress(address)), size);
    return true;
}

bool readAt(std::uintptr_t base, std::size_t offset, void* destination,
        std::size_t size) {
    base = normalizeAddress(base);
    if (base > std::numeric_limits<std::uintptr_t>::max() - offset) return false;
    return readBytes(base + offset, destination, size);
}

Mat4* getCurrentMatrix(void* renderContext) {
    if (renderContext == nullptr) return nullptr;
    const std::uintptr_t context =
            normalizeAddress(reinterpret_cast<std::uintptr_t>(renderContext));
    std::uintptr_t wrapper = 0;
    std::uintptr_t matrixStack = 0;
    std::uintptr_t blocks = 0;
    std::size_t start = 0;
    std::size_t size = 0;
    if (!readAt(context, kRenderContextMatrixStackWrapper, &wrapper, sizeof(wrapper))) {
        return nullptr;
    }
    wrapper = normalizeAddress(wrapper);
    if (wrapper == 0 || !readAt(wrapper, kMatrixStackWrapperMatrixStack,
            &matrixStack, sizeof(matrixStack))) {
        return nullptr;
    }
    matrixStack = normalizeAddress(matrixStack);
    if (matrixStack == 0
            || !readAt(matrixStack, kMatrixStackBlocks, &blocks, sizeof(blocks))
            || !readAt(matrixStack, kMatrixStackStart, &start, sizeof(start))
            || !readAt(matrixStack, kMatrixStackSize, &size, sizeof(size))) {
        return nullptr;
    }
    blocks = normalizeAddress(blocks);
    if (blocks == 0 || size == 0
            || start > std::numeric_limits<std::size_t>::max() - (size - 1)) {
        return nullptr;
    }

    const std::size_t last = start + size - 1;
    const std::size_t blockIndex = last / kMatrixElementsPerBlock;
    const std::size_t elementIndex = last % kMatrixElementsPerBlock;
    if (blockIndex > (std::numeric_limits<std::uintptr_t>::max() - blocks)
            / sizeof(std::uintptr_t)) {
        return nullptr;
    }
    std::uintptr_t block = 0;
    if (!readBytes(blocks + blockIndex * sizeof(std::uintptr_t),
            &block, sizeof(block))) {
        return nullptr;
    }
    block = normalizeAddress(block);
    if (block == 0 || elementIndex > (std::numeric_limits<std::uintptr_t>::max() - block)
            / kMatrixElementsPerBlock) {
        return nullptr;
    }
    const std::uintptr_t matrixAddress = block + elementIndex * kMatrixElementsPerBlock;
    if (!readable(matrixAddress, sizeof(Mat4))) return nullptr;
    return reinterpret_cast<Mat4*>(matrixAddress);
}

void captureBaseMatrix(MatrixBase& base, void* renderContext) {
    base.valid = false;
    base.matrix = xelo::handedness::identityMatrix();
    base.inverse = xelo::handedness::identityMatrix();
    Mat4* current = getCurrentMatrix(renderContext);
    if (current == nullptr) return;
    const Mat4 copy = *current;
    if (!xelo::handedness::finiteMatrix(copy)) return;
    Mat4 inverse{};
    if (!xelo::handedness::inverseMatrix(copy, inverse)) return;
    base.matrix = copy;
    base.inverse = inverse;
    base.valid = true;
}

void prepareRenderState(RenderState& state, void* renderContext) {
    state.renderContext = renderContext;

    HandFrame* hand = currentHand;
    if (state.firstPerson && hand && hand->renderContext == renderContext
            && hand->base.valid) {
        state.base = hand->base;
        return;
    }

    FirstPersonFrame* frame = currentFirstPerson;
    if (state.firstPerson && frame && frame->renderContext == renderContext) {
        if (state.mainHand && frame->mainBase.valid) {
            state.base = frame->mainBase;
            return;
        }
        if (frame->base.valid) {
            state.base = frame->base;
            return;
        }
    }
    captureBaseMatrix(state.base, renderContext);
}

void captureItemBase() {
    RenderState* state = currentRenderState;
    if (state == nullptr || state->renderContext == nullptr || state->itemBase.valid) return;
    if (!state->firstPerson) return;
    captureBaseMatrix(state->itemBase, state->renderContext);
}

void renderFirstPersonDetour(void* self, void* renderContext,
        void* previousProjection, int itemFlags) {
    if (originalRenderFirstPerson == nullptr) return;
    if (!handednessEnabled.load(std::memory_order_acquire)) {
        originalRenderFirstPerson(self, renderContext, previousProjection, itemFlags);
        return;
    }

    FirstPersonFrame frame{renderContext, MatrixBase{}, MatrixBase{}};
    captureBaseMatrix(frame.base, renderContext);
    FirstPersonFrame* previous = currentFirstPerson;
    currentFirstPerson = &frame;
    originalRenderFirstPerson(self, renderContext, previousProjection, itemFlags);
    currentFirstPerson = previous;
}

void renderHandDetour(void* self, void* renderContext, void* player,
        int renderingMainHand, float frameAlpha) {
    if (originalRenderHand == nullptr) return;
    if (!handednessEnabled.load(std::memory_order_acquire)) {
        originalRenderHand(self, renderContext, player, renderingMainHand, frameAlpha);
        return;
    }

    HandFrame frame{renderContext, renderingMainHand != 0, MatrixBase{}};
    captureBaseMatrix(frame.base, renderContext);
    if (frame.mainHand && currentFirstPerson != nullptr
            && currentFirstPerson->renderContext == renderContext) {
        captureBaseMatrix(currentFirstPerson->mainBase, renderContext);
    }
    HandFrame* previous = currentHand;
    currentHand = &frame;
    // Do not invert renderingMainHand. It selects both the item and the
    // original hand pose; the matrix hooks below exchange the screen sides.
    originalRenderHand(self, renderContext, player, renderingMainHand, frameAlpha);
    currentHand = previous;
}

void renderItemDetour(void* self, void* renderContext, void* entity, void* item,
        int posAndRotSet, int itemFlags, int useMatrixAsIs, int renderingMainHand) {
    if (originalRenderItem == nullptr) return;
    if (!handednessEnabled.load(std::memory_order_acquire)) {
        originalRenderItem(self, renderContext, entity, item, posAndRotSet, itemFlags,
                useMatrixAsIs, renderingMainHand);
        return;
    }

    const bool inFirstPerson = currentFirstPerson != nullptr
            && currentFirstPerson->renderContext == renderContext;
    RenderState state{renderContext, renderingMainHand != 0,
            inFirstPerson || (itemFlags & kFirstPersonPass) != 0, false,
            MatrixBase{}, MatrixBase{}, false};
    prepareRenderState(state, renderContext);
    RenderState* previous = currentRenderState;
    currentRenderState = &state;
    originalRenderItem(self, renderContext, entity, item, posAndRotSet, itemFlags,
            useMatrixAsIs, renderingMainHand);
    currentRenderState = previous;
}

void transformWorldMatrixDetour(void* matrixContext, void* item,
        int renderingMainHand, int itemFlags, float textureScale) {
    if (originalTransformWorldMatrix == nullptr) return;
    if (handednessEnabled.load(std::memory_order_acquire)) {
        // This hook represents the game's JSON item transform. Remember it for
        // the later renderObject call so we do not add a second pose flip.
        if (RenderState* state = currentRenderState) state->jsonTransform = true;
        captureItemBase();
    }
    originalTransformWorldMatrix(matrixContext, item, renderingMainHand, itemFlags,
            textureScale);
}

std::uint8_t applyDefaultTransformsDetour(void* self, void* renderContext,
        void* worldMatrix, void* item, void* entity, void* blockType,
        std::uint32_t blockShape, const void* renderObjectCall) {
    if (originalApplyDefaultTransforms == nullptr) return 0;
    if (handednessEnabled.load(std::memory_order_acquire)) {
        RenderState* state = currentRenderState;
        // The RenderItem prologue and 0xa08c528's two return values establish
        // this order at both ELF call sites: renderContext, worldMatrix, item,
        // entity, blockType, blockShape, renderCall. Forward it unchanged.
        if (state != nullptr && blockType != nullptr) state->blockItem = true;
        captureItemBase();
    }
    return originalApplyDefaultTransforms(self, renderContext, worldMatrix, item, entity,
            blockType, blockShape, renderObjectCall);
}

void renderObjectDetour(void* self, void* renderContext, void* renderObject,
        void* renderMetadata, int itemFlags) {
    if (originalRenderObject == nullptr) return;
    if (!handednessEnabled.load(std::memory_order_acquire)) {
        originalRenderObject(self, renderContext, renderObject, renderMetadata, itemFlags);
        return;
    }

    RenderState* state = currentRenderState;
    RenderState offhandState{renderContext, false, true, false,
            MatrixBase{}, MatrixBase{}, false};
    if (state == nullptr && currentFirstPerson != nullptr
            && currentFirstPerson->renderContext == renderContext) {
        prepareRenderState(offhandState, renderContext);
        state = &offhandState;
    }
    const bool firstPerson = state != nullptr
            && (state->firstPerson || (itemFlags & kFirstPersonPass) != 0);
    Mat4* matrix = state != nullptr && firstPerson
            ? getCurrentMatrix(renderContext) : nullptr;
    Mat4 original{};
    const bool restore = matrix != nullptr && xelo::handedness::finiteMatrix(*matrix);
    if (restore) {
        original = *matrix;
        // ItemContextFlags distinguishes flat sprites from 3D/custom models.
        // Only a definite Item2D gets the legacy Z rotation; unknown or mixed
        // kinds and Item3D/custom models preserve the transform they provided.
        const bool item3D = (itemFlags & kItem3D) != 0;
        const bool item2D = (itemFlags & kItem2D) != 0;
        const bool flatItem = item2D && !item3D;
        const bool mirrorItemLocal = state->mainHand && !state->blockItem && !item3D;
        if (!xelo::handedness::swapItemHandTransform(
                *matrix, state->base, state->itemBase, mirrorItemLocal)) {
            if (state->mainHand) {
                xelo::handedness::swapItemPoseFallback(*matrix, state->base);
            } else {
                xelo::handedness::swapItemPositionFallback(*matrix, state->base);
            }
        }
        // The local X/Y flip is for flat sprites only. In particular, do not
        // rotate a trident or another Item3D model away from its JSON pose.
        if (state->mainHand && !state->blockItem && flatItem && !state->jsonTransform) {
            xelo::handedness::rotateZ180(*matrix);
            if (!xelo::handedness::finiteMatrix(*matrix)) *matrix = original;
        }
    }

    originalRenderObject(self, renderContext, renderObject, renderMetadata, itemFlags);
    if (restore) *matrix = original;
}

void actorRenderDispatcherDetour(void* self, void* renderContext, void* actor,
        void* position, void* rotation, int ignoreLighting) {
    if (originalActorRenderDispatcher == nullptr) return;
    if (!handednessEnabled.load(std::memory_order_acquire)) {
        originalActorRenderDispatcher(self, renderContext, actor, position, rotation,
                ignoreLighting);
        return;
    }

    HandFrame* hand = currentHand;
    FirstPersonFrame* firstPerson = currentFirstPerson;
    const bool handScoped = hand != nullptr && hand->renderContext == renderContext;
    const bool firstPersonScoped = !handScoped && firstPerson != nullptr
            && firstPerson->renderContext == renderContext;
    const bool shouldApply = currentRenderState == nullptr
            && (handScoped || firstPersonScoped);
    Mat4* matrix = shouldApply ? getCurrentMatrix(renderContext) : nullptr;
    Mat4 original{};
    const bool restore = matrix != nullptr && xelo::handedness::finiteMatrix(*matrix);
    if (restore) {
        original = *matrix;
        if (handScoped) {
            xelo::handedness::mirrorItemTransform(*matrix, hand->base);
        } else if (firstPersonScoped) {
            xelo::handedness::mirrorFirstPersonArm(*matrix, firstPerson->base);
        }
    }

    originalActorRenderDispatcher(self, renderContext, actor, position, rotation,
            ignoreLighting);
    if (restore) *matrix = original;
}

bool installOne(xelo::GameSignature signature, void* detour, GHook& hook,
        void** original) {
    if (hook != nullptr && *original != nullptr) return true;
    const std::uintptr_t address = xelo::resolveGameSignature(signature);
    if (address == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "A handedness signature is unavailable for this game build");
        return false;
    }

    GHook installed = GlossHook(reinterpret_cast<void*>(address), detour, original);
    if (installed == nullptr || *original == nullptr) {
        if (installed != nullptr) GlossHookDelete(installed);
        hook = nullptr;
        *original = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not install a handedness hook at %p",
                reinterpret_cast<void*>(address));
        return false;
    }
    hook = installed;
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Handedness hook installed at %p", reinterpret_cast<void*>(address));
    return true;
}

bool installHooks() {
    const bool complete = renderFirstPersonHook != nullptr
            && originalRenderFirstPerson != nullptr
            && renderHandHook != nullptr && originalRenderHand != nullptr
            && actorRenderDispatcherHook != nullptr
            && originalActorRenderDispatcher != nullptr
            && renderItemHook != nullptr && originalRenderItem != nullptr
            && transformWorldMatrixHook != nullptr
            && originalTransformWorldMatrix != nullptr
            && applyDefaultTransformsHook != nullptr
            && originalApplyDefaultTransforms != nullptr
            && renderObjectHook != nullptr && originalRenderObject != nullptr;
    if (complete) return true;

    // Direct inline hooks do not need GlossHook's optional linker hooks.
    GlossInit(false);
    bool ok = true;
    ok = installOne(xelo::GameSignature::ItemInHandRendererRenderFirstPerson,
            reinterpret_cast<void*>(&renderFirstPersonDetour), renderFirstPersonHook,
            reinterpret_cast<void**>(&originalRenderFirstPerson)) && ok;
    ok = installOne(xelo::GameSignature::ItemInHandRendererRenderHand,
            reinterpret_cast<void*>(&renderHandDetour), renderHandHook,
            reinterpret_cast<void**>(&originalRenderHand)) && ok;
    ok = installOne(xelo::GameSignature::ActorRenderDispatcherRender,
            reinterpret_cast<void*>(&actorRenderDispatcherDetour),
            actorRenderDispatcherHook,
            reinterpret_cast<void**>(&originalActorRenderDispatcher)) && ok;
    ok = installOne(xelo::GameSignature::RenderItem,
            reinterpret_cast<void*>(&renderItemDetour), renderItemHook,
            reinterpret_cast<void**>(&originalRenderItem)) && ok;
    ok = installOne(xelo::GameSignature::ItemInHandRendererTransformWorldMatrixFromJson,
            reinterpret_cast<void*>(&transformWorldMatrixDetour),
            transformWorldMatrixHook,
            reinterpret_cast<void**>(&originalTransformWorldMatrix)) && ok;
    ok = installOne(xelo::GameSignature::ItemInHandRendererApplyDefaultItemTransforms,
            reinterpret_cast<void*>(&applyDefaultTransformsDetour),
            applyDefaultTransformsHook,
            reinterpret_cast<void**>(&originalApplyDefaultTransforms)) && ok;
    ok = installOne(xelo::GameSignature::ItemInHandRenderObject,
            reinterpret_cast<void*>(&renderObjectDetour), renderObjectHook,
            reinterpret_cast<void**>(&originalRenderObject)) && ok;
    return ok;
}

bool setEnabled(bool enabled) {
    if (!enabled) {
        // Keep installed hooks as pass-throughs. Unhooking a function that the
        // render thread may be executing can race with another hook chain.
        handednessEnabled.store(false, std::memory_order_release);
        return true;
    }

    std::lock_guard<std::mutex> guard(hookMutex);
    if (handednessEnabled.load(std::memory_order_acquire)) return true;
    if (!installHooks()) return false;
    handednessEnabled.store(true, std::memory_order_release);
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_HandednessMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setEnabled(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
