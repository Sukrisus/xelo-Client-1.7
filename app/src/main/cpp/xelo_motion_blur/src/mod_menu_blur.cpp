#include "mod_menu_blur.h"

#include <android/log.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <mutex>

namespace xelo {
namespace {

constexpr char kLogTag[] = "XeloModMenuBlur";
constexpr float kFadeDurationSeconds = 0.25f;
constexpr float kMaximumRadius = 8.0f;

std::atomic_bool enabled{false};
std::atomic_bool releaseRequested{false};
std::atomic_bool resetFade{false};
std::atomic<float> blurAmount{0.5f};
std::chrono::steady_clock::time_point fadeStarted{};
std::mutex frameMutex;

EGLContext resourceContext = EGL_NO_CONTEXT;
EGLSurface resourceSurface = EGL_NO_SURFACE;
int resourceWidth = 0;
int resourceHeight = 0;
int blurWidth = 0;
int blurHeight = 0;

GLuint captureTexture = 0;
GLuint captureFramebuffer = 0;
std::array<GLuint, 2> blurTextures{};
std::array<GLuint, 2> blurFramebuffers{};
GLuint fullscreenVao = 0;
GLuint blurProgram = 0;
GLuint compositeProgram = 0;
GLint blurSourceLocation = -1;
GLint blurDirectionLocation = -1;
GLint blurTexelLocation = -1;
GLint blurRadiusLocation = -1;
GLint originalFrameLocation = -1;
GLint blurredFrameLocation = -1;
GLint blurMixLocation = -1;

const char* kVertexShader = R"(#version 300 es
out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* kBlurShader = R"(#version 300 es
precision highp float;
in vec2 uv;
out vec4 color;
uniform sampler2D sourceFrame;
uniform vec2 direction;
uniform vec2 texelSize;
uniform float radius;
void main() {
    vec2 blurStep = direction * texelSize * radius;
    vec3 sum = texture(sourceFrame, uv).rgb * 0.227027;
    sum += (texture(sourceFrame, uv + blurStep).rgb
            + texture(sourceFrame, uv - blurStep).rgb) * 0.1945946;
    blurStep *= 2.0;
    sum += (texture(sourceFrame, uv + blurStep).rgb
            + texture(sourceFrame, uv - blurStep).rgb) * 0.1216216;
    blurStep *= 2.0;
    sum += (texture(sourceFrame, uv + blurStep).rgb
            + texture(sourceFrame, uv - blurStep).rgb) * 0.0540540;
    blurStep *= 2.0;
    sum += (texture(sourceFrame, uv + blurStep).rgb
            + texture(sourceFrame, uv - blurStep).rgb) * 0.0162162;
    color = vec4(sum, 1.0);
}
)";

const char* kCompositeShader = R"(#version 300 es
precision highp float;
in vec2 uv;
out vec4 color;
uniform sampler2D originalFrame;
uniform sampler2D blurredFrame;
uniform float mixAmount;
void main() {
    vec4 original = texture(originalFrame, uv);
    vec3 blurred = texture(blurredFrame, uv).rgb;
    color = vec4(mix(original.rgb, blurred, clamp(mixAmount, 0.0, 1.0)), original.a);
}
)";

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

GLuint createProgram(const char* fragmentSource) {
    GLuint vertex = compileShader(GL_VERTEX_SHADER, kVertexShader);
    GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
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
    if (texture == 0) return 0;
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
            GL_UNSIGNED_BYTE, nullptr);
    return texture;
}

bool makeTarget(GLuint& texture, GLuint& framebuffer, int width, int height) {
    texture = makeTexture(width, height);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
            texture, 0);
    return texture != 0 && framebuffer != 0
            && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void clearResourceNames() {
    captureTexture = 0;
    captureFramebuffer = 0;
    blurTextures.fill(0);
    blurFramebuffers.fill(0);
    fullscreenVao = 0;
    blurProgram = 0;
    compositeProgram = 0;
    blurSourceLocation = -1;
    blurDirectionLocation = -1;
    blurTexelLocation = -1;
    blurRadiusLocation = -1;
    originalFrameLocation = -1;
    blurredFrameLocation = -1;
    blurMixLocation = -1;
}

void deleteResources() {
    if (captureTexture != 0) glDeleteTextures(1, &captureTexture);
    if (captureFramebuffer != 0) glDeleteFramebuffers(1, &captureFramebuffer);
    for (int i = 0; i < 2; ++i) {
        if (blurTextures[i] != 0) glDeleteTextures(1, &blurTextures[i]);
        if (blurFramebuffers[i] != 0) glDeleteFramebuffers(1, &blurFramebuffers[i]);
    }
    if (fullscreenVao != 0) glDeleteVertexArrays(1, &fullscreenVao);
    if (blurProgram != 0) glDeleteProgram(blurProgram);
    if (compositeProgram != 0) glDeleteProgram(compositeProgram);
    clearResourceNames();
    resourceWidth = 0;
    resourceHeight = 0;
    blurWidth = 0;
    blurHeight = 0;
}

void forgetResources() {
    // Names from a destroyed EGL context must not be deleted in another context.
    clearResourceNames();
    resourceContext = EGL_NO_CONTEXT;
    resourceSurface = EGL_NO_SURFACE;
    resourceWidth = 0;
    resourceHeight = 0;
    blurWidth = 0;
    blurHeight = 0;
}

bool ensureResources(EGLContext context, EGLSurface surface, int width, int height) {
    // A null-sized allocation must not accidentally read a game pixel buffer.
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    if (resourceContext != context || resourceSurface != surface) {
        forgetResources();
        resourceContext = context;
        resourceSurface = surface;
    }
    if (resourceWidth == width && resourceHeight == height
            && blurProgram != 0 && compositeProgram != 0) return true;
    if (resourceWidth != 0 || resourceHeight != 0) deleteResources();

    resourceWidth = width;
    resourceHeight = height;
    blurWidth = std::max(1, width / 2);
    blurHeight = std::max(1, height / 2);
    glActiveTexture(GL_TEXTURE0);
    if (!makeTarget(captureTexture, captureFramebuffer, width, height)) {
        deleteResources();
        return false;
    }
    for (int i = 0; i < 2; ++i) {
        if (!makeTarget(blurTextures[i], blurFramebuffers[i], blurWidth, blurHeight)) {
            deleteResources();
            return false;
        }
    }
    glGenVertexArrays(1, &fullscreenVao);
    blurProgram = createProgram(kBlurShader);
    compositeProgram = createProgram(kCompositeShader);
    if (fullscreenVao == 0 || blurProgram == 0 || compositeProgram == 0) {
        deleteResources();
        return false;
    }

    blurSourceLocation = glGetUniformLocation(blurProgram, "sourceFrame");
    blurDirectionLocation = glGetUniformLocation(blurProgram, "direction");
    blurTexelLocation = glGetUniformLocation(blurProgram, "texelSize");
    blurRadiusLocation = glGetUniformLocation(blurProgram, "radius");
    originalFrameLocation = glGetUniformLocation(compositeProgram, "originalFrame");
    blurredFrameLocation = glGetUniformLocation(compositeProgram, "blurredFrame");
    blurMixLocation = glGetUniformLocation(compositeProgram, "mixAmount");
    if (blurSourceLocation < 0 || blurDirectionLocation < 0 || blurTexelLocation < 0
            || blurRadiusLocation < 0 || originalFrameLocation < 0
            || blurredFrameLocation < 0 || blurMixLocation < 0) {
        deleteResources();
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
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
        GL_SCISSOR_TEST, GL_RASTERIZER_DISCARD, GL_SAMPLE_ALPHA_TO_COVERAGE,
        GL_SAMPLE_COVERAGE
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
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glBindVertexArray(fullscreenVao);
        glBindSampler(0, 0);
        glBindSampler(1, 0);
    }
};

bool captureFrame(int width, int height) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, captureTexture);
    while (glGetError() != GL_NO_ERROR) {}
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    if (glGetError() == GL_NO_ERROR) return true;

    // Resolve a multisampled default framebuffer through our capture FBO when
    // the driver cannot copy it directly into a texture.
    while (glGetError() != GL_NO_ERROR) {}
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, captureFramebuffer);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
            GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (glGetError() != GL_NO_ERROR) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Could not capture the menu frame");
        return false;
    }
    return true;
}

void drawBlur(GLuint destination, GLuint source, float directionX, float directionY,
        int width, int height, float radius) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination);
    glViewport(0, 0, width, height);
    glUseProgram(blurProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source);
    glUniform1i(blurSourceLocation, 0);
    glUniform2f(blurDirectionLocation, directionX, directionY);
    glUniform2f(blurTexelLocation, 1.0f / width, 1.0f / height);
    glUniform1f(blurRadiusLocation, radius);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void drawComposite(int width, int height, float mixAmount) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glUseProgram(compositeProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, captureTexture);
    glUniform1i(originalFrameLocation, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blurTextures[1]);
    glUniform1i(blurredFrameLocation, 1);
    glUniform1f(blurMixLocation, mixAmount);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

float fadeProgress() {
    const auto now = std::chrono::steady_clock::now();
    if (resetFade.exchange(false, std::memory_order_acq_rel)) fadeStarted = now;
    const float elapsed = std::chrono::duration<float>(now - fadeStarted).count();
    const float linear = std::max(0.0f, std::min(1.0f, elapsed / kFadeDurationSeconds));
    return linear * linear * (3.0f - 2.0f * linear);
}

void releaseResourcesIfRequested() {
    if (!releaseRequested.exchange(false, std::memory_order_acq_rel)) return;
    std::lock_guard<std::mutex> guard(frameMutex);
    EGLContext context = eglGetCurrentContext();
    if (context != EGL_NO_CONTEXT && resourceContext == context) deleteResources();
    else forgetResources();
}

} // namespace

void setModMenuBlurEnabled(bool value) {
    const bool changed = enabled.exchange(value, std::memory_order_acq_rel) != value;
    resetFade.store(true, std::memory_order_release);
    if (value) {
        releaseRequested.store(false, std::memory_order_release);
    } else {
        releaseRequested.store(true, std::memory_order_release);
    }
    if (changed) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag, value ? "Menu blur enabled" : "Menu blur disabled");
    }
}

void setModMenuBlurAmount(float value) {
    if (!std::isfinite(value)) value = 0.5f;
    blurAmount.store(std::max(0.0f, std::min(1.0f, value)), std::memory_order_release);
}

bool renderModMenuBlur(EGLDisplay display, EGLSurface surface) {
    releaseResourcesIfRequested();
    if (!enabled.load(std::memory_order_acquire)) return false;
    if (surface == EGL_NO_SURFACE) return true;

    EGLContext context = eglGetCurrentContext();
    if (context == EGL_NO_CONTEXT || eglGetCurrentSurface(EGL_DRAW) != surface) return true;
    EGLint width = 0;
    EGLint height = 0;
    if (eglQuerySurface(display, surface, EGL_WIDTH, &width) != EGL_TRUE
            || eglQuerySurface(display, surface, EGL_HEIGHT, &height) != EGL_TRUE
            || width < 64 || height < 64) return true;

    std::lock_guard<std::mutex> guard(frameMutex);
    if (!enabled.load(std::memory_order_acquire)) return true;
    const float strength = blurAmount.load(std::memory_order_acquire);
    if (strength <= 0.001f) return true;

    GlState state;
    if (!ensureResources(context, surface, width, height)) return true;
    state.prepare();
    if (!captureFrame(width, height)) return true;

    const float radius = strength * kMaximumRadius;
    drawBlur(blurFramebuffers[0], captureTexture, 1.0f, 0.0f,
            blurWidth, blurHeight, radius);
    drawBlur(blurFramebuffers[1], blurTextures[0], 0.0f, 1.0f,
            blurWidth, blurHeight, radius);
    drawComposite(width, height, fadeProgress() * strength);
    return true;
}

} // namespace xelo
