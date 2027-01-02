#include <jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "common/game_signatures.h"
#include "mod_menu_blur.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloMotionBlur";
constexpr std::size_t kRendererPlayerOffset = 0x440;
constexpr std::size_t kCameraPositionOffset = 0x61C;
constexpr std::size_t kCameraOrientationOffset = 0x30;
// Use the previous maximum only when camera sampling is unavailable.
constexpr float kFallbackMix = 0.55f;

using RenderLevelFn = void (*)(void*, void*, void*);
using UpdateCameraFn = void (*)(void*, void*, void*);
using SwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);

std::atomic_bool enabled{false};
std::atomic_bool menuSuspended{false};
std::atomic<float> amountScale{1.0f};
std::atomic_bool releaseRequested{false};
std::atomic_bool resetRequested{false};
std::atomic_bool resetFrame{false};
std::atomic_bool presentationHookReady{false};
std::mutex hookMutex;
std::mutex frameMutex;
bool hooksReady = false;
GHook renderHook = nullptr;
GHook cameraHook = nullptr;
GHook swapHook = nullptr;
void* eglLibrary = nullptr;
RenderLevelFn renderLevelOriginal = nullptr;
UpdateCameraFn updateCameraOriginal = nullptr;
SwapBuffersFn originalSwapBuffers = nullptr;

void renderLevelDetour(void* renderer, void* context, void* view);
void updateCameraDetour(void* camera, void* component, void* player);
EGLBoolean swapBuffersDetour(EGLDisplay display, EGLSurface surface);
void renderPresentationBlur(EGLDisplay display, EGLSurface surface);
void releaseResourcesIfRequested();

struct CameraSample {
    std::array<float, 3> position{};
    std::array<float, 4> rotation{};
    bool positionValid = false;
    bool rotationValid = false;
};

std::mutex cameraMutex;
CameraSample currentCamera;
CameraSample previousCamera;
bool havePreviousCamera = false;
std::chrono::steady_clock::time_point previousCameraTime;

void updateCameraPosition(void* renderer) {
    if (renderer == nullptr) return;
    auto* bytes = static_cast<std::uint8_t*>(renderer);
    void* player = *reinterpret_cast<void**>(bytes + kRendererPlayerOffset);
    if (player == nullptr) return;
    std::array<float, 3> position{};
    std::memcpy(position.data(), static_cast<std::uint8_t*>(player) + kCameraPositionOffset,
            sizeof(position));
    if (!std::isfinite(position[0]) || !std::isfinite(position[1]) ||
        !std::isfinite(position[2])) return;
    std::lock_guard<std::mutex> guard(cameraMutex);
    currentCamera.position = position;
    currentCamera.positionValid = true;
}

float motionAmount(std::chrono::steady_clock::time_point now, bool useFallback) {
    const float scale = amountScale.load(std::memory_order_acquire);
    std::lock_guard<std::mutex> guard(cameraMutex);
    const bool reset = resetRequested.exchange(false, std::memory_order_acq_rel);
    if (!currentCamera.positionValid) {
        havePreviousCamera = false;
        return useFallback ? kFallbackMix * scale : 0.0f;
    }
    if (reset || !havePreviousCamera || !previousCamera.positionValid) {
        previousCamera = currentCamera;
        previousCameraTime = now;
        havePreviousCamera = true;
        return 0.0f;
    }

    float distance = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float delta = currentCamera.position[i] - previousCamera.position[i];
        distance += delta * delta;
    }
    distance = std::sqrt(distance);

    float angle = 0.0f;
    if (currentCamera.rotationValid && previousCamera.rotationValid) {
        float dot = 0.0f;
        for (int i = 0; i < 4; ++i) dot += currentCamera.rotation[i] * previousCamera.rotation[i];
        dot = std::min(1.0f, std::fabs(dot));
        angle = 2.0f * std::acos(dot);
    }
    const float elapsed = std::chrono::duration<float>(now - previousCameraTime).count();
    const bool discontinuity = elapsed <= 0.0f || elapsed > 0.20f || distance > 8.0f || angle > 1.2f;
    float amount = 0.0f;
    if (!discontinuity && (distance > 0.001f || angle > 0.0005f)) {
        amount = std::min(0.55f, 0.10f + distance * 0.055f + angle * 0.42f);
    }

    previousCamera = currentCamera;
    previousCameraTime = now;
    havePreviousCamera = true;
    return amount * scale;
}

const char* kVertexShader = R"(#version 300 es
out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* kBlendShader = R"(#version 300 es
precision highp float;
in vec2 uv;
out vec4 color;
uniform sampler2D currentFrame;
uniform sampler2D previousFrame;
uniform float mixAmount;
void main() {
    vec4 current = texture(currentFrame, uv);
    vec4 previous = texture(previousFrame, uv);
    color = vec4(mix(current.rgb, previous.rgb, clamp(mixAmount, 0.0, 1.0)), current.a);
}
)";

EGLContext resourceContext = EGL_NO_CONTEXT;
EGLSurface resourceSurface = EGL_NO_SURFACE;
int resourceWidth = 0;
int resourceHeight = 0;
GLuint currentTexture = 0;
GLuint currentFramebuffer = 0;
std::array<GLuint, 2> historyTextures{};
std::array<GLuint, 2> historyFramebuffers{};
GLuint fullscreenVao = 0;
GLuint blendProgram = 0;
GLint currentFrameLocation = -1;
GLint previousFrameLocation = -1;
GLint mixAmountLocation = -1;
int readIndex = 0;
bool haveHistory = false;

GLuint compileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    if (shader == 0) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint status = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status == GL_TRUE) return shader;
    char message[512] = {};
    glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Shader error: %s", message);
    glDeleteShader(shader);
    return 0;
}

GLuint createBlendProgram() {
    GLuint vertex = compileShader(GL_VERTEX_SHADER, kVertexShader);
    GLuint fragment = compileShader(GL_FRAGMENT_SHADER, kBlendShader);
    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) glDeleteShader(vertex);
        if (fragment != 0) glDeleteShader(fragment);
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint status = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    if (status == GL_TRUE) return program;
    char message[512] = {};
    glGetProgramInfoLog(program, sizeof(message), nullptr, message);
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Program error: %s", message);
    glDeleteProgram(program);
    return 0;
}

GLuint makeTexture(int width, int height) {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    return texture;
}

bool makeTarget(GLuint& texture, GLuint& framebuffer, int width, int height) {
    texture = makeTexture(width, height);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    return texture != 0 && framebuffer != 0 &&
            glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void deleteResources() {
    if (currentTexture != 0) glDeleteTextures(1, &currentTexture);
    if (currentFramebuffer != 0) glDeleteFramebuffers(1, &currentFramebuffer);
    for (int i = 0; i < 2; ++i) {
        if (historyTextures[i] != 0) glDeleteTextures(1, &historyTextures[i]);
        if (historyFramebuffers[i] != 0) glDeleteFramebuffers(1, &historyFramebuffers[i]);
    }
    if (fullscreenVao != 0) glDeleteVertexArrays(1, &fullscreenVao);
    if (blendProgram != 0) glDeleteProgram(blendProgram);
    currentTexture = 0;
    currentFramebuffer = 0;
    historyTextures.fill(0);
    historyFramebuffers.fill(0);
    fullscreenVao = 0;
    blendProgram = 0;
    currentFrameLocation = -1;
    previousFrameLocation = -1;
    mixAmountLocation = -1;
    resourceWidth = 0;
    resourceHeight = 0;
    readIndex = 0;
    haveHistory = false;
}

void forgetResources() {
    // Names belonging to a destroyed EGL context must not be deleted in another context.
    currentTexture = 0;
    currentFramebuffer = 0;
    historyTextures.fill(0);
    historyFramebuffers.fill(0);
    fullscreenVao = 0;
    blendProgram = 0;
    resourceContext = EGL_NO_CONTEXT;
    resourceSurface = EGL_NO_SURFACE;
    resourceWidth = 0;
    resourceHeight = 0;
    readIndex = 0;
    haveHistory = false;
}

void resetFrameHistoryIfRequested() {
    if (!resetFrame.exchange(false, std::memory_order_acq_rel)) return;
    readIndex = 0;
    haveHistory = false;
    std::lock_guard<std::mutex> guard(cameraMutex);
    havePreviousCamera = false;
}

void releaseResourcesIfRequested() {
    if (!releaseRequested.exchange(false, std::memory_order_acq_rel)) return;
    std::lock_guard<std::mutex> guard(frameMutex);
    EGLContext context = eglGetCurrentContext();
    if (context != EGL_NO_CONTEXT && resourceContext == context) deleteResources();
    else forgetResources();
}

bool ensureResources(EGLContext context, EGLSurface surface, int width, int height) {
    if (resourceContext != context || resourceSurface != surface) {
        forgetResources();
        resourceContext = context;
        resourceSurface = surface;
    }
    if (resourceWidth == width && resourceHeight == height && blendProgram != 0) return true;
    if (resourceWidth != 0 || resourceHeight != 0) deleteResources();

    resourceWidth = width;
    resourceHeight = height;
    glActiveTexture(GL_TEXTURE0);
    if (!makeTarget(currentTexture, currentFramebuffer, width, height)) {
        deleteResources();
        return false;
    }
    for (int i = 0; i < 2; ++i) {
        if (!makeTarget(historyTextures[i], historyFramebuffers[i], width, height)) {
            deleteResources();
            return false;
        }
    }
    glGenVertexArrays(1, &fullscreenVao);
    blendProgram = createBlendProgram();
    if (fullscreenVao == 0 || blendProgram == 0) {
        deleteResources();
        return false;
    }
    currentFrameLocation = glGetUniformLocation(blendProgram, "currentFrame");
    previousFrameLocation = glGetUniformLocation(blendProgram, "previousFrame");
    mixAmountLocation = glGetUniformLocation(blendProgram, "mixAmount");
    if (currentFrameLocation < 0 || previousFrameLocation < 0 || mixAmountLocation < 0) {
        deleteResources();
        return false;
    }
    return true;
}

struct GlState {
    GLint readFramebuffer = 0;
    GLint drawFramebuffer = 0;
    GLint readBuffer = GL_BACK;
    GLint program = 0;
    GLint vertexArray = 0;
    GLint arrayBuffer = 0;
    GLint unpackBuffer = 0;
    GLint activeTexture = GL_TEXTURE0;
    std::array<GLint, 4> viewport{};
    std::array<GLboolean, 4> colorMask{};
    std::array<GLint, 2> textures{};
    std::array<GLint, 2> samplers{};
    static constexpr std::array<GLenum, 8> capabilities = {
        GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE,
        GL_SCISSOR_TEST, GL_RASTERIZER_DISCARD, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE
    };
    std::array<GLboolean, 8> enabledCapabilities{};

    GlState() {
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
        glGetIntegerv(GL_READ_BUFFER, &readBuffer);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertexArray);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        glGetIntegerv(GL_VIEWPORT, viewport.data());
        glGetBooleanv(GL_COLOR_WRITEMASK, colorMask.data());
        for (std::size_t i = 0; i < capabilities.size(); ++i) {
            enabledCapabilities[i] = glIsEnabled(capabilities[i]);
        }
        for (GLuint i = 0; i < textures.size(); ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &textures[i]);
            glGetIntegerv(GL_SAMPLER_BINDING, &samplers[i]);
        }
        glActiveTexture(activeTexture);
    }

    ~GlState() {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFramebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFramebuffer);
        glReadBuffer(readBuffer);
        glUseProgram(program);
        glBindVertexArray(vertexArray);
        glBindBuffer(GL_ARRAY_BUFFER, arrayBuffer);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpackBuffer);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
        for (std::size_t i = 0; i < capabilities.size(); ++i) {
            if (enabledCapabilities[i]) glEnable(capabilities[i]);
            else glDisable(capabilities[i]);
        }
        for (GLuint i = 0; i < textures.size(); ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, textures[i]);
            glBindSampler(i, samplers[i]);
        }
        glActiveTexture(activeTexture);
    }

    void prepare() {
        for (GLenum capability : capabilities) glDisable(capability);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBindVertexArray(fullscreenVao);
        glBindSampler(0, 0);
        glBindSampler(1, 0);
    }
};

void bindFrameTexture(GLuint unit, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

void drawBlend(GLuint destination, GLuint current, GLuint previous, float amount,
        int width, int height) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination);
    glViewport(0, 0, width, height);
    glUseProgram(blendProgram);
    bindFrameTexture(0, current);
    bindFrameTexture(1, previous);
    glUniform1i(currentFrameLocation, 0);
    glUniform1i(previousFrameLocation, 1);
    glUniform1f(mixAmountLocation, amount);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void renderWorldBlur() {
    if (!enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> frameGuard(frameMutex);
    if (!enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire)) return;
    resetFrameHistoryIfRequested();

    EGLContext context = eglGetCurrentContext();
    EGLSurface surface = eglGetCurrentSurface(EGL_DRAW);
    if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE) return;
    EGLint surfaceWidth = 0;
    EGLint surfaceHeight = 0;
    if (eglQuerySurface(eglGetCurrentDisplay(), surface, EGL_WIDTH, &surfaceWidth) != EGL_TRUE ||
        eglQuerySurface(eglGetCurrentDisplay(), surface, EGL_HEIGHT, &surfaceHeight) != EGL_TRUE ||
        surfaceWidth < 64 || surfaceHeight < 64) return;

    // RenderLevel can use a scaled or offscreen viewport. The fallback pass
    // must not reject an otherwise valid frame just because its viewport does
    // not exactly match the window surface.
    GLint viewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, viewport);
    if (viewport[2] <= 0 || viewport[3] <= 0) return;

    GlState state;
    if (!ensureResources(context, surface, surfaceWidth, surfaceHeight)) return;
    state.prepare();
    const int width = surfaceWidth;
    const int height = surfaceHeight;
    const float amount = motionAmount(std::chrono::steady_clock::now(), true);

    // Resource creation binds its own FBOs; use the game's saved draw target.
    GLint sourceFramebuffer = state.drawFramebuffer;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sourceFramebuffer);
    GLint sourceReadBuffer = GL_COLOR_ATTACHMENT0;
    glGetIntegerv(GL_READ_BUFFER, &sourceReadBuffer);
    glReadBuffer(sourceFramebuffer == 0 ? GL_BACK : GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, currentFramebuffer);
    glViewport(0, 0, width, height);
    while (glGetError() != GL_NO_ERROR) {}
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sourceFramebuffer);
    glReadBuffer(sourceReadBuffer);
    if (glGetError() != GL_NO_ERROR) return;

    const int writeIndex = 1 - readIndex;
    drawBlend(historyFramebuffers[writeIndex], currentTexture,
            haveHistory ? historyTextures[readIndex] : currentTexture,
            haveHistory ? amount : 0.0f, width, height);
    if (glGetError() != GL_NO_ERROR) return;

    // Composite only the world image captured after RenderLevel. Any HUD drawn
    // afterwards is not part of this pass and remains sharp.
    if (haveHistory && amount > 0.0f) {
        drawBlend(sourceFramebuffer, historyTextures[writeIndex], historyTextures[writeIndex],
                0.0f, width, height);
        if (glGetError() != GL_NO_ERROR) return;
    }
    readIndex = writeIndex;
    haveHistory = true;
}

bool checkPresentationGlError(const char* operation) {
    const GLenum error = glGetError();
    if (error == GL_NO_ERROR) return false;
    static int logged = 0;
    if (logged++ < 3) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Presentation pass failed at %s (GL error 0x%x)", operation, error);
    }
    return true;
}

void renderPresentationBlur(EGLDisplay display, EGLSurface surface) {
    if (!enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire) || surface == EGL_NO_SURFACE) return;
    EGLContext context = eglGetCurrentContext();
    if (context == EGL_NO_CONTEXT || eglGetCurrentSurface(EGL_DRAW) != surface) return;

    EGLint width = 0;
    EGLint height = 0;
    if (eglQuerySurface(display, surface, EGL_WIDTH, &width) != EGL_TRUE ||
        eglQuerySurface(display, surface, EGL_HEIGHT, &height) != EGL_TRUE ||
        width < 64 || height < 64) return;

    std::lock_guard<std::mutex> frameGuard(frameMutex);
    if (!enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire)) return;
    resetFrameHistoryIfRequested();

    GlState state;
    if (!ensureResources(context, surface, width, height)) return;
    state.prepare();

    // At swap time the default framebuffer contains the complete frame that
    // the game is about to present. Capture that image instead of an
    // intermediate RenderLevel target which may be overwritten afterwards.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, currentTexture);
    while (glGetError() != GL_NO_ERROR) {}
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    if (glGetError() != GL_NO_ERROR) {
        // Some drivers reject direct copies from a multisampled default
        // framebuffer. A blit can resolve that image into our texture FBO.
        while (glGetError() != GL_NO_ERROR) {}
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, currentFramebuffer);
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
                GL_COLOR_BUFFER_BIT, GL_NEAREST);
        if (checkPresentationGlError("frame capture blit")) return;
    }

    const bool hadHistory = haveHistory;
    const float amount = motionAmount(std::chrono::steady_clock::now(), true);
    const int writeIndex = 1 - readIndex;

    // Keep the unblended current frame for the next swap. Blending an already
    // blended history image would recursively strengthen the trail.
    drawBlend(historyFramebuffers[writeIndex], currentTexture, currentTexture,
            0.0f, width, height);
    if (checkPresentationGlError("history capture")) return;

    // Draw the temporal blend to the surface's back buffer, then let the real
    // eglSwapBuffers call present it. The saved GL state is restored by GlState.
    if (hadHistory) {
        drawBlend(0, currentTexture, historyTextures[readIndex], amount, width, height);
        if (checkPresentationGlError("presentation blend")) return;
    }
    readIndex = writeIndex;
    haveHistory = true;

    static std::uint32_t frames = 0;
    const std::uint32_t frame = frames++;
    if (frame % 300 == 0) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                "Presentation frame %u (%dx%d), mix %.2f, history %d",
                static_cast<unsigned>(frame), width, height, amount, hadHistory ? 1 : 0);
    }
}

void renderLevelDetour(void* renderer, void* context, void* view) {
    if (renderLevelOriginal != nullptr) renderLevelOriginal(renderer, context, view);
    releaseResourcesIfRequested();
    if (!enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire)) return;
    updateCameraPosition(renderer);
    // The presentation hook is preferred because it sees the final image.
    // Keep the old world pass as a fallback if eglSwapBuffers could not hook.
    if (!presentationHookReady.load(std::memory_order_acquire)) renderWorldBlur();
}

EGLBoolean swapBuffersDetour(EGLDisplay display, EGLSurface surface) {
    releaseResourcesIfRequested();
    const bool menuBlur = xelo::renderModMenuBlur(display, surface);
    if (!menuBlur && enabled.load(std::memory_order_acquire)
            && !menuSuspended.load(std::memory_order_acquire)) {
        renderPresentationBlur(display, surface);
    }
    return originalSwapBuffers != nullptr ? originalSwapBuffers(display, surface) : EGL_FALSE;
}

void updateCameraDetour(void* camera, void* component, void* player) {
    if (updateCameraOriginal == nullptr) return;
    updateCameraOriginal(camera, component, player);
    if (!enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire) || camera == nullptr) return;
    std::array<float, 4> rotation{};
    std::memcpy(rotation.data(), static_cast<std::uint8_t*>(camera) + kCameraOrientationOffset,
            sizeof(rotation));
    float length = 0.0f;
    for (float value : rotation) length += value * value;
    length = std::sqrt(length);
    if (!std::isfinite(length) || length < 0.5f || length > 1.5f) return;
    for (float& value : rotation) value /= length;
    std::lock_guard<std::mutex> guard(cameraMutex);
    currentCamera.rotation = rotation;
    currentCamera.rotationValid = true;
}

bool installPresentationHook() {
    if (swapHook != nullptr && originalSwapBuffers != nullptr) {
        presentationHookReady.store(true, std::memory_order_release);
        return true;
    }

    // Resolve EGL through the platform loader. GlossHook's optional linker
    // hooks are not needed for a direct inline hook and can destabilize the
    // game process on some Android builds.
    void* handle = dlopen("libEGL.so", RTLD_NOW);
    if (handle == nullptr) {
        const char* error = dlerror();
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not open libEGL.so for Motion Blur: %s",
                error != nullptr ? error : "unknown error");
        return false;
    }
    void* swap = dlsym(handle, "eglSwapBuffers");
    if (swap == nullptr) {
        const char* error = dlerror();
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not find eglSwapBuffers for Motion Blur: %s",
                error != nullptr ? error : "unknown error");
        dlclose(handle);
        return false;
    }

    GlossInit(false);
    GHook hook = GlossHook(swap, reinterpret_cast<void*>(&swapBuffersDetour),
            reinterpret_cast<void**>(&originalSwapBuffers));
    if (hook == nullptr || originalSwapBuffers == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        originalSwapBuffers = nullptr;
        dlclose(handle);
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not install Motion Blur presentation hook");
        return false;
    }

    // Keep the dlopen reference alive for as long as the hook is installed.
    eglLibrary = handle;
    swapHook = hook;
    presentationHookReady.store(true, std::memory_order_release);
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Motion Blur presentation hook installed");
    return true;
}

bool installHooks() {
    std::lock_guard<std::mutex> guard(hookMutex);
    if (hooksReady) return true;

    // Either hook is sufficient: presentation blur needs no game signature,
    // while the RenderLevel path remains available as a fallback. If the EGL
    // hook works, do not install another game hook that could crash the process.
    const bool presentation = installPresentationHook();
    if (presentation) {
        hooksReady = true;
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                "Motion Blur using presentation-only render path");
        return true;
    }

    bool render = false;
    const std::uintptr_t renderAddress = xelo::resolveGameSignature(xelo::GameSignature::RenderLevel);
    if (renderAddress != 0) {
        GHook hook = GlossHook(reinterpret_cast<void*>(renderAddress),
                reinterpret_cast<void*>(&renderLevelDetour),
                reinterpret_cast<void**>(&renderLevelOriginal));
        if (hook != nullptr && renderLevelOriginal != nullptr) {
            renderHook = hook;
            render = true;
        } else {
            if (hook != nullptr) GlossHookDelete(hook);
            renderLevelOriginal = nullptr;
            __android_log_print(ANDROID_LOG_WARN, kLogTag,
                    "Could not install Motion Blur RenderLevel hook");
        }
    } else {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                "RenderLevel signature unavailable; RenderLevel fallback cannot be installed");
    }

    if (render) {
        // Camera rotation improves fallback strength, but is optional. The
        // minimum temporal blend still works without this hook.
        const std::uintptr_t cameraAddress =
                xelo::resolveGameSignature(xelo::GameSignature::UpdatePlayerFromCamera);
        if (cameraAddress != 0) {
            GHook camera = GlossHook(reinterpret_cast<void*>(cameraAddress),
                    reinterpret_cast<void*>(&updateCameraDetour),
                    reinterpret_cast<void**>(&updateCameraOriginal));
            if (camera != nullptr && updateCameraOriginal != nullptr) {
                cameraHook = camera;
            } else {
                if (camera != nullptr) GlossHookDelete(camera);
                updateCameraOriginal = nullptr;
            }
        }
    }

    hooksReady = render;
    if (!hooksReady) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Motion Blur could not install a render hook");
        return false;
    }
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Motion Blur RenderLevel fallback ready");
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_MotionBlurMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean value) {
    const bool requested = value == JNI_TRUE;
    if (requested && !installHooks()) return JNI_FALSE;
    if (requested) {
        resetFrame.store(true, std::memory_order_release);
        resetRequested.store(true, std::memory_order_release);
        enabled.store(true, std::memory_order_release);
        __android_log_print(ANDROID_LOG_INFO, kLogTag, "Motion Blur enabled");
    } else {
        enabled.store(false, std::memory_order_release);
        releaseRequested.store(true, std::memory_order_release);
        resetFrame.store(true, std::memory_order_release);
        __android_log_print(ANDROID_LOG_INFO, kLogTag, "Motion Blur disabled");
    }
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_MotionBlurMod_nativeSetMenuSuspended(
        JNIEnv*, jclass, jboolean value) {
    menuSuspended.store(value == JNI_TRUE, std::memory_order_release);
    resetFrame.store(true, std::memory_order_release);
    resetRequested.store(true, std::memory_order_release);
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_MotionBlurMod_nativeSetAmount(
        JNIEnv*, jclass, jfloat value) {
    if (!std::isfinite(value)) value = 1.0f;
    amountScale.store(std::max(0.0f, std::min(2.0f, value)),
            std::memory_order_release);
    resetFrame.store(true, std::memory_order_release);
    resetRequested.store(true, std::memory_order_release);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ModMenuBlurMod_nativeSetMenuBlurEnabled(
        JNIEnv*, jclass, jboolean value) {
    const bool requested = value == JNI_TRUE;
    if (requested && !installPresentationHook()) return JNI_FALSE;
    xelo::setModMenuBlurEnabled(requested);
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ModMenuBlurMod_nativeSetMenuBlurAmount(
        JNIEnv*, jclass, jfloat value) {
    xelo::setModMenuBlurAmount(value);
}
