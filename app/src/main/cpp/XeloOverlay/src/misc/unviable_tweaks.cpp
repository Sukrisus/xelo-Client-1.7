// OpenGL visual tweaks ported from the supplied UnViableTweaks source.
// The original module used libGLESv2.so directly; this port also discovers
// GLES3 entry points without making the client depend on a particular GLES
// version being loaded before XeloOverlay.
#include <jni.h>
#include <android/log.h>

#include <GLES2/gl2.h>
#include <GLES3/gl3.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <pthread.h>
#include <time.h>
#include <unordered_map>
#include <unordered_set>
#include <unistd.h>

#include "pl/Gloss.h"
#include "fog_color.h"

namespace {

constexpr char kLogTag[] = "XeloUnViableTweaks";

struct TweakConfig {
    bool noParticles = false;
    bool noFlipbook = false;
    bool noShadow = false;
    bool noWeather = false;
    bool noStars = false;
    bool noSunMoon = false;

    bool outlineEnabled = false;
    bool outlineRgb = false;
    std::uint32_t outlineColor = 0xFF0000FF; // #AARRGGBB

    bool nametagEnabled = false;
    bool nametagRgb = false;
    std::uint32_t nametagColor = 0xFFFFFFFF;

    bool hitColorEnabled = false;
    bool hitRgb = false;
    int hitOpacity = 100;
    std::uint32_t hitColor = 0xFFFF0000; // #AARRGGBB — opaque red

    bool fogColorEnabled = false;
    bool fogRgb = false;
    std::uint32_t fogColor = 0xFFFFFFFF;

    bool shadowOverride = false;
    std::uint32_t shadowColor = 0x4DFF0000;
};

struct ConfigSnapshot {
    bool noParticles;
    bool noFlipbook;
    bool noShadow;
    bool noWeather;
    bool noStars;
    bool noSunMoon;
    bool outlineEnabled;
    bool outlineRgb;
    std::uint32_t outlineColor;
    bool nametagEnabled;
    bool nametagRgb;
    std::uint32_t nametagColor;
    bool hitColorEnabled;
    bool hitRgb;
    int hitOpacity;
    std::uint32_t hitColor;
    bool shadowOverride;
    std::uint32_t shadowColor;
};

std::mutex g_configMutex;
TweakConfig g_config;
std::atomic_bool g_menuSuspended{false};

ConfigSnapshot snapshotConfig() {
    std::lock_guard<std::mutex> lock(g_configMutex);
    return {
        g_config.noParticles, g_config.noFlipbook, g_config.noShadow,
        g_config.noWeather, g_config.noStars, g_config.noSunMoon,
        g_config.outlineEnabled, g_config.outlineRgb, g_config.outlineColor,
        g_config.nametagEnabled, g_config.nametagRgb, g_config.nametagColor,
        g_config.hitColorEnabled, g_config.hitRgb, g_config.hitOpacity, g_config.hitColor,
        g_config.shadowOverride, g_config.shadowColor
    };
}

bool anyFeatureEnabledLocked() {
    return g_config.noParticles || g_config.noFlipbook || g_config.noShadow
            || g_config.noWeather || g_config.noStars || g_config.noSunMoon
            || g_config.outlineEnabled || g_config.nametagEnabled
            || g_config.hitColorEnabled || g_config.shadowOverride;
}

// Resolved GLES entry points. Keeping these as pointers avoids linking the
// game to a specific GLES library version and lets us skip unavailable GLES3
// draw functions on GLES2-only devices.
struct GlApi {
    void (*useProgram)(GLuint) = nullptr;
    void (*drawArrays)(GLenum, GLint, GLsizei) = nullptr;
    void (*drawElements)(GLenum, GLsizei, GLenum, const void*) = nullptr;
    void (*drawElementsInstanced)(GLenum, GLsizei, GLenum, const void*, GLsizei) = nullptr;
    void (*drawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei) = nullptr;
    void (*drawRangeElements)(GLenum, GLuint, GLuint, GLsizei, GLenum, const void*) = nullptr;
    void (*uniform4fv)(GLint, GLsizei, const GLfloat*) = nullptr;
    void (*enable)(GLenum) = nullptr;
    void (*disable)(GLenum) = nullptr;
    void (*getProgramiv)(GLuint, GLenum, GLint*) = nullptr;
    void (*getActiveUniform)(GLuint, GLuint, GLsizei, GLsizei*, GLint*, GLenum*, GLchar*) = nullptr;
    GLint (*getUniformLocation)(GLuint, const GLchar*) = nullptr;
};

GlApi g_api;
bool g_apiResolved = false; // Guarded by g_hookMutex.
GHandle g_gles2 = nullptr;
GHandle g_gles3 = nullptr;

std::mutex g_hookMutex;
std::unordered_set<std::uintptr_t> g_hookedAddresses;
std::atomic_bool g_hooksReady{false};
std::atomic_bool g_hooksRequested{false};
std::atomic_bool g_workerRunning{false};

void startHookWorker();

// Original functions used by the detours.
void (*orig_glUseProgram)(GLuint) = nullptr;
void (*orig_glDrawArrays)(GLenum, GLint, GLsizei) = nullptr;
void (*orig_glDrawElements)(GLenum, GLsizei, GLenum, const void*) = nullptr;
void (*orig_glDrawElementsInstanced)(GLenum, GLsizei, GLenum, const void*, GLsizei) = nullptr;
void (*orig_glDrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei) = nullptr;
void (*orig_glDrawRangeElements)(GLenum, GLuint, GLuint, GLsizei, GLenum, const void*) = nullptr;
void (*orig_glUniform4fv)(GLint, GLsizei, const GLfloat*) = nullptr;
void (*orig_glEnable)(GLenum) = nullptr;
void (*orig_glDisable)(GLenum) = nullptr;

GHook g_useProgramHook = nullptr;
GHook g_drawArraysHook = nullptr;
GHook g_drawElementsHook = nullptr;
GHook g_drawElementsInstancedHook = nullptr;
GHook g_drawArraysInstancedHook = nullptr;
GHook g_drawRangeElementsHook = nullptr;
GHook g_uniform4fvHook = nullptr;
GHook g_enableHook = nullptr;
GHook g_disableHook = nullptr;

std::atomic<GLuint> g_currentProgram{0};
std::atomic_bool g_depthTest{false};

enum SkipKind : std::uint8_t {
    SKIP_NONE = 0,
    SKIP_PARTICLE = 1,
    SKIP_FLIPBOOK = 2,
    SKIP_STARS = 3,
    SKIP_SUNMOON = 4,
    SKIP_WEATHER = 5,
    SKIP_SHADOW = 6,
};

struct ProgState {
    SkipKind skipKind = SKIP_NONE;
    GLint nametagLoc = -1;
    GLint outlineLoc = -1;
    GLint hitColorLoc = -1;
    GLint bsoLoc = -1;
    GLint shadowLoc = -1;
};

std::mutex g_mapMutex;
std::unordered_map<GLuint, ProgState> g_programMap;

std::mutex g_rgbMutex;
float g_rgbR = 1.f;
float g_rgbG = 0.f;
float g_rgbB = 0.f;

struct RGBA {
    float r;
    float g;
    float b;
    float a;
};

RGBA colorFromInt(std::uint32_t color) {
    return {
        ((color >> 16) & 0xFF) / 255.f,
        ((color >> 8) & 0xFF) / 255.f,
        (color & 0xFF) / 255.f,
        ((color >> 24) & 0xFF) / 255.f
    };
}

void updateRgbColor() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    float t = fmodf(((float)ts.tv_sec + (float)ts.tv_nsec * 1e-9f) * 0.5f * 6.0f, 6.0f);
    int i = (int)t;
    float f = t - (float)i;
    float r = 1.f, g = 0.f, b = 0.f;
    switch (i % 6) {
        case 0: r = 1.f; g = f; b = 0.f; break;
        case 1: r = 1.f - f; g = 1.f; b = 0.f; break;
        case 2: r = 0.f; g = 1.f; b = f; break;
        case 3: r = 0.f; g = 1.f - f; b = 1.f; break;
        case 4: r = f; g = 0.f; b = 1.f; break;
        default: r = 1.f; g = 0.f; b = 1.f - f; break;
    }
    std::lock_guard<std::mutex> lock(g_rgbMutex);
    g_rgbR = r;
    g_rgbG = g;
    g_rgbB = b;
}

void currentRgb(float& r, float& g, float& b) {
    std::lock_guard<std::mutex> lock(g_rgbMutex);
    r = g_rgbR;
    g = g_rgbG;
    b = g_rgbB;
}

ProgState classifyProgram(GLuint program, bool& gotUniforms) {
    ProgState state;
    gotUniforms = false;
    if (!program || !g_api.getProgramiv || !g_api.getActiveUniform
            || !g_api.getUniformLocation) return state;

    GLint count = 0;
    g_api.getProgramiv(program, GL_ACTIVE_UNIFORMS, &count);
    if (count <= 0) return state;
    gotUniforms = true;

    bool hasParticle = false, hasVBlend = false, hasBlitTex = false, hasBones = false;
    bool hasStars = false, hasSunMoon = false, hasWeather = false, hasShadowColor = false;
    bool hasCurColor = false, hasOverlay = false, hasSubPixel = false;
    bool hasMatColor = false;
    GLint currentColorLoc = -1, shadowColorLoc = -1, matColorLoc = -1;
    GLint overlayColorLoc = -1;

    for (GLint i = 0; i < count; ++i) {
        char name[256] = {};
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;
        g_api.getActiveUniform(program, (GLuint)i, sizeof(name), &length, &size, &type, name);
        name[sizeof(name) - 1] = '\0';

        if (strcmp(name, "s_ParticleTexture") == 0) hasParticle = true;
        else if (strcmp(name, "VBlendControl") == 0) hasVBlend = true;
        else if (strcmp(name, "BlitTexture") == 0 || strcmp(name, "s_BlitTexture") == 0)
            hasBlitTex = true;
        else if (strncmp(name, "Bones", 5) == 0) hasBones = true;
        else if (strcmp(name, "StarsColor") == 0) hasStars = true;
        else if (strcmp(name, "SunMoonColor") == 0 || strcmp(name, "SunMoonTexture") == 0
                || strcmp(name, "s_SunMoonTexture") == 0) hasSunMoon = true;
        else if (strcmp(name, "s_WeatherTexture") == 0) hasWeather = true;
        else if (strcmp(name, "ShadowColor") == 0) {
            hasShadowColor = true;
            shadowColorLoc = g_api.getUniformLocation(program, "ShadowColor");
        } else if (strcmp(name, "CurrentColor") == 0) {
            hasCurColor = true;
            currentColorLoc = g_api.getUniformLocation(program, "CurrentColor");
        } else if (strcmp(name, "MatColor") == 0) {
            hasMatColor = true;
            matColorLoc = g_api.getUniformLocation(program, "MatColor");
        } else if (strcmp(name, "OverlayColor") == 0) {
            hasOverlay = true;
            overlayColorLoc = g_api.getUniformLocation(program, "OverlayColor");
        } else if (strcmp(name, "SubPixelOffset") == 0) hasSubPixel = true;
    }

    if (hasParticle) state.skipKind = SKIP_PARTICLE;
    else if (hasVBlend && hasBlitTex && !hasBones) state.skipKind = SKIP_FLIPBOOK;
    else if (hasStars) state.skipKind = SKIP_STARS;
    else if (hasSunMoon) state.skipKind = SKIP_SUNMOON;
    else if (hasWeather) state.skipKind = SKIP_WEATHER;
    else if (hasShadowColor) state.skipKind = SKIP_SHADOW;

    // Selection program: CurrentColor + OverlayColor + SubPixelOffset, no Bones.
    if (hasCurColor && hasOverlay && hasSubPixel && !hasBones) {
        state.nametagLoc = currentColorLoc;
        state.outlineLoc = currentColorLoc;
    }
    // Actor programs use OverlayColor for the hurt/damage tint. Keep this
    // separate from the non-boned selection/nametag program above.
    if (hasBones && hasOverlay && hasMatColor) state.hitColorLoc = overlayColorLoc;
    // Block Selection Overlay program.
    if (hasMatColor && !hasBones) state.bsoLoc = matColorLoc;
    if (hasShadowColor) state.shadowLoc = shadowColorLoc;
    return state;
}

ProgState getState(GLuint program) {
    if (!program) return {};
    {
        std::lock_guard<std::mutex> lock(g_mapMutex);
        auto it = g_programMap.find(program);
        if (it != g_programMap.end()) return it->second;
    }
    bool gotUniforms = false;
    ProgState state = classifyProgram(program, gotUniforms);
    if (!gotUniforms) return state; // The program is not ready; retry next draw.
    std::lock_guard<std::mutex> lock(g_mapMutex);
    g_programMap[program] = state;
    return state;
}

bool shouldSkipDraw() {
    if (g_menuSuspended.load(std::memory_order_acquire)) return false;
    ConfigSnapshot config = snapshotConfig();
    switch (getState(g_currentProgram.load()).skipKind) {
        case SKIP_PARTICLE: return config.noParticles;
        case SKIP_FLIPBOOK: return config.noFlipbook;
        case SKIP_STARS: return config.noStars;
        case SKIP_SUNMOON: return config.noSunMoon;
        case SKIP_WEATHER: return config.noWeather;
        case SKIP_SHADOW: return config.noShadow;
        default: return false;
    }
}

void hookGlUseProgram(GLuint program) {
    g_currentProgram.store(program);
    if (orig_glUseProgram) orig_glUseProgram(program);
    if (g_menuSuspended.load(std::memory_order_acquire)) return;
    updateRgbColor();
}

void hookGlDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if (!shouldSkipDraw() && orig_glDrawArrays) orig_glDrawArrays(mode, first, count);
}

void hookGlDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (!shouldSkipDraw() && orig_glDrawElements) orig_glDrawElements(mode, count, type, indices);
}

void hookGlDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type,
        const void* indices, GLsizei instances) {
    if (!shouldSkipDraw() && orig_glDrawElementsInstanced) {
        orig_glDrawElementsInstanced(mode, count, type, indices, instances);
    }
}

void hookGlDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instances) {
    if (!shouldSkipDraw() && orig_glDrawArraysInstanced) {
        orig_glDrawArraysInstanced(mode, first, count, instances);
    }
}

void hookGlDrawRangeElements(GLenum mode, GLuint start, GLuint end, GLsizei count,
        GLenum type, const void* indices) {
    if (!shouldSkipDraw() && orig_glDrawRangeElements) {
        orig_glDrawRangeElements(mode, start, end, count, type, indices);
    }
}

void hookGlEnable(GLenum capability) {
    if (capability == GL_DEPTH_TEST) g_depthTest.store(true);
    if (orig_glEnable) orig_glEnable(capability);
}

void hookGlDisable(GLenum capability) {
    if (capability == GL_DEPTH_TEST) g_depthTest.store(false);
    if (orig_glDisable) orig_glDisable(capability);
}

void hookGlUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    if (!orig_glUniform4fv) return;
    if (g_menuSuspended.load(std::memory_order_acquire)) {
        orig_glUniform4fv(location, count, value);
        return;
    }
    if (location < 0 || !value || count <= 0) {
        orig_glUniform4fv(location, count, value);
        return;
    }

    ConfigSnapshot config = snapshotConfig();
    ProgState state = getState(g_currentProgram.load());

    if (config.outlineEnabled && location == state.outlineLoc && state.outlineLoc >= 0) {
        bool isOutline = value[0] < 0.2f && value[1] < 0.2f && value[2] < 0.2f
                && value[3] > 0.5f && g_depthTest.load();
        if (isOutline) {
            float r, g, b, a;
            if (config.outlineRgb) {
                currentRgb(r, g, b);
                a = 1.f;
            } else {
                RGBA color = colorFromInt(config.outlineColor);
                r = color.r; g = color.g; b = color.b; a = color.a;
            }
            float color[4] = {r, g, b, a};
            orig_glUniform4fv(location, count, color);
            return;
        }
    }

    if (config.hitColorEnabled && location == state.hitColorLoc && state.hitColorLoc >= 0
            && count == 1) {
        // Vanilla's hurt overlay is red. Do not recolor fire or authored overlays.
        bool isHit = value[0] > 0.5f && value[1] < 0.2f && value[2] < 0.2f
                && value[3] > 0.f;
        if (isHit) {
            RGBA color = colorFromInt(config.hitColor);
            float r = color.r, g = color.g, b = color.b;
            float colorAlpha = color.a;
            if (config.hitRgb) {
                currentRgb(r, g, b);
                colorAlpha = 1.f;
            }
            // OverlayColor.a is also the hurt fade/strength. Preserve that fade
            // and apply both the selected color alpha and the separate opacity
            // slider; 100% therefore keeps the original behavior.
            float opacity = static_cast<float>(config.hitOpacity) / 100.f;
            float replacement[4] = {
                r, g, b, value[3] * colorAlpha * opacity
            };
            orig_glUniform4fv(location, count, replacement);
            return;
        }
    }

    if (config.nametagEnabled && location == state.nametagLoc && state.nametagLoc >= 0) {
        bool isNametag = value[0] < 0.01f && value[1] < 0.01f && value[2] < 0.01f
                && value[3] > 0.20f && value[3] < 0.30f;
        if (isNametag) {
            float r, g, b, a;
            if (config.nametagRgb) {
                currentRgb(r, g, b);
                a = 1.f;
            } else {
                RGBA color = colorFromInt(config.nametagColor);
                r = color.r; g = color.g; b = color.b; a = color.a;
            }
            float color[4] = {r, g, b, a};
            orig_glUniform4fv(location, count, color);
            return;
        }
    }

    if (config.outlineEnabled && location == state.bsoLoc && state.bsoLoc >= 0) {
        float r, g, b;
        if (config.outlineRgb) {
            currentRgb(r, g, b);
        } else {
            RGBA color = colorFromInt(config.outlineColor);
            r = color.r; g = color.g; b = color.b;
        }
        float color[4] = {r, g, b, 0.4f}; // Keep BSO semi-transparent.
        orig_glUniform4fv(location, count, color);
        return;
    }

    if (config.shadowOverride && location == state.shadowLoc && state.shadowLoc >= 0) {
        RGBA color = colorFromInt(config.shadowColor);
        float replacement[4] = {color.r, color.g, color.b, color.a};
        orig_glUniform4fv(location, count, replacement);
        return;
    }

    orig_glUniform4fv(location, count, value);
}

void* findSymbol(const char* name) {
    GHandle handles[] = {g_gles2, g_gles3};
    for (GHandle handle : handles) {
        if (!handle) continue;
        std::uintptr_t address = GlossSymbol(handle, name, nullptr);
        if (address != 0) return reinterpret_cast<void*>(address);
    }
    return nullptr;
}

void resolveApi() {
    if (g_apiResolved) return;
    g_api.useProgram = reinterpret_cast<void (*)(GLuint)>(findSymbol("glUseProgram"));
    g_api.drawArrays = reinterpret_cast<void (*)(GLenum, GLint, GLsizei)>(findSymbol("glDrawArrays"));
    g_api.drawElements = reinterpret_cast<void (*)(GLenum, GLsizei, GLenum, const void*)>(
            findSymbol("glDrawElements"));
    g_api.drawElementsInstanced = reinterpret_cast<void (*)(GLenum, GLsizei, GLenum, const void*, GLsizei)>(
            findSymbol("glDrawElementsInstanced"));
    g_api.drawArraysInstanced = reinterpret_cast<void (*)(GLenum, GLint, GLsizei, GLsizei)>(
            findSymbol("glDrawArraysInstanced"));
    g_api.drawRangeElements = reinterpret_cast<void (*)(GLenum, GLuint, GLuint, GLsizei, GLenum, const void*)>(
            findSymbol("glDrawRangeElements"));
    g_api.uniform4fv = reinterpret_cast<void (*)(GLint, GLsizei, const GLfloat*)>(
            findSymbol("glUniform4fv"));
    g_api.enable = reinterpret_cast<void (*)(GLenum)>(findSymbol("glEnable"));
    g_api.disable = reinterpret_cast<void (*)(GLenum)>(findSymbol("glDisable"));
    g_api.getProgramiv = reinterpret_cast<void (*)(GLuint, GLenum, GLint*)>(
            findSymbol("glGetProgramiv"));
    g_api.getActiveUniform = reinterpret_cast<void (*)(GLuint, GLuint, GLsizei, GLsizei*, GLint*, GLenum*, GLchar*)>(
            findSymbol("glGetActiveUniform"));
    g_api.getUniformLocation = reinterpret_cast<GLint (*)(GLuint, const GLchar*)>(
            findSymbol("glGetUniformLocation"));
    g_apiResolved = g_api.useProgram && g_api.uniform4fv && g_api.getProgramiv
            && g_api.getActiveUniform && g_api.getUniformLocation
            && (g_api.drawArrays || g_api.drawElements);
}

template <typename Address, typename Fn>
bool installHook(Address address, void* detour, Fn& original, GHook& hook) {
    if (!address) return true;
    if (hook != nullptr) return original != nullptr;
    void* target = reinterpret_cast<void*>(address);
    std::uintptr_t key = reinterpret_cast<std::uintptr_t>(target);
    if (g_hookedAddresses.find(key) != g_hookedAddresses.end()) {
        // Some GLES libraries expose aliases. The first detour already calls
        // the original entry point for that address.
        return true;
    }
    GHook installed = GlossHookAddr(target, detour, reinterpret_cast<void**>(&original),
            false, I_ARM64);
    if (installed == nullptr || original == nullptr) {
        if (installed != nullptr) GlossHookDelete(installed);
        original = nullptr;
        return false;
    }
    hook = installed;
    g_hookedAddresses.insert(key);
    return true;
}

bool ensureHooks() {
    std::lock_guard<std::mutex> lock(g_hookMutex);
    if (g_hooksReady.load()) return true;

    GlossInit(false);
    if (!g_gles2) g_gles2 = GlossOpen("libGLESv2.so");
    if (!g_gles3) g_gles3 = GlossOpen("libGLESv3.so");
    if (!g_gles2 && !g_gles3) return false;

    resolveApi();
    if (!g_api.useProgram || !g_api.uniform4fv || !g_api.getProgramiv
            || !g_api.getActiveUniform || !g_api.getUniformLocation
            || (!g_api.drawArrays && !g_api.drawElements)) return false;

    bool ok = true;
    if (g_api.useProgram) {
        ok = installHook(g_api.useProgram, reinterpret_cast<void*>(&hookGlUseProgram),
                orig_glUseProgram, g_useProgramHook) && ok;
    }
    if (g_api.drawArrays) {
        ok = installHook(g_api.drawArrays, reinterpret_cast<void*>(&hookGlDrawArrays),
                orig_glDrawArrays, g_drawArraysHook) && ok;
    }
    if (g_api.drawElements) {
        ok = installHook(g_api.drawElements, reinterpret_cast<void*>(&hookGlDrawElements),
                orig_glDrawElements, g_drawElementsHook) && ok;
    }
    if (g_api.drawElementsInstanced) {
        ok = installHook(g_api.drawElementsInstanced,
                reinterpret_cast<void*>(&hookGlDrawElementsInstanced),
                orig_glDrawElementsInstanced, g_drawElementsInstancedHook) && ok;
    }
    if (g_api.drawArraysInstanced) {
        ok = installHook(g_api.drawArraysInstanced,
                reinterpret_cast<void*>(&hookGlDrawArraysInstanced),
                orig_glDrawArraysInstanced, g_drawArraysInstancedHook) && ok;
    }
    if (g_api.drawRangeElements) {
        ok = installHook(g_api.drawRangeElements,
                reinterpret_cast<void*>(&hookGlDrawRangeElements),
                orig_glDrawRangeElements, g_drawRangeElementsHook) && ok;
    }
    if (g_api.uniform4fv) {
        ok = installHook(g_api.uniform4fv, reinterpret_cast<void*>(&hookGlUniform4fv),
                orig_glUniform4fv, g_uniform4fvHook) && ok;
    }
    if (g_api.enable) {
        ok = installHook(g_api.enable, reinterpret_cast<void*>(&hookGlEnable),
                orig_glEnable, g_enableHook) && ok;
    }
    if (g_api.disable) {
        ok = installHook(g_api.disable, reinterpret_cast<void*>(&hookGlDisable),
                orig_glDisable, g_disableHook) && ok;
    }

    if (!ok) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "Could not install every GLES hook");
        return false;
    }
    g_hooksReady.store(true);
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "GLES visual hooks installed");
    return true;
}

void* hookThread(void*) {
    while (g_hooksRequested.load(std::memory_order_acquire)) {
        if (ensureHooks()) break;
        usleep(500000);
    }
    g_workerRunning.store(false, std::memory_order_release);
    // Do not lose an enable request that arrived while the worker was exiting.
    if (g_hooksRequested.load(std::memory_order_acquire)) {
        startHookWorker();
    }
    return nullptr;
}

void startHookWorker() {
    bool expected = false;
    if (!g_workerRunning.compare_exchange_strong(expected, true,
            std::memory_order_acq_rel)) return;
    pthread_t thread;
    if (pthread_create(&thread, nullptr, hookThread, nullptr) != 0) {
        g_workerRunning.store(false, std::memory_order_release);
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Could not start GLES hook worker");
        return;
    }
    pthread_detach(thread);
}

void updateHookRequest() {
    bool any = false;
    {
        std::lock_guard<std::mutex> lock(g_configMutex);
        any = anyFeatureEnabledLocked();
    }
    g_hooksRequested.store(any, std::memory_order_release);
    if (any) startHookWorker();
}

bool setFeature(const char* id, bool enabled) {
    if (!id) return false;
    // Fog uses the renderer's CPU-side fog setup hook, not a GLES uniform.
    // Keep it independent so enabling Fog Color does not require GLES hooks.
    if (strcmp(id, "fog_color") == 0) {
        if (!xelo::fog::setEnabled(enabled)) return false;
        std::lock_guard<std::mutex> lock(g_configMutex);
        g_config.fogColorEnabled = enabled;
        return true;
    }
    {
        std::lock_guard<std::mutex> lock(g_configMutex);
        if (strcmp(id, "particles_disabler") == 0) g_config.noParticles = enabled;
        else if (strcmp(id, "no_flipbook_animations") == 0) g_config.noFlipbook = enabled;
        else if (strcmp(id, "no_shadows") == 0) g_config.noShadow = enabled;
        else if (strcmp(id, "no_weather") == 0) g_config.noWeather = enabled;
        else if (strcmp(id, "no_stars") == 0) g_config.noStars = enabled;
        else if (strcmp(id, "no_sunmoon") == 0) g_config.noSunMoon = enabled;
        else if (strcmp(id, "white_block_outline") == 0) g_config.outlineEnabled = enabled;
        else if (strcmp(id, "nametag_color_enabled") == 0) g_config.nametagEnabled = enabled;
        else if (strcmp(id, "hit_color") == 0) g_config.hitColorEnabled = enabled;
        else if (strcmp(id, "shadow_override_color") == 0) g_config.shadowOverride = enabled;
        else return false;
    }
    updateHookRequest();
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_UnViableTweaksMod_nativeSetEnabled(
        JNIEnv* env, jclass, jstring modId, jboolean enabled) {
    if (modId == nullptr) return JNI_FALSE;
    const char* id = env->GetStringUTFChars(modId, nullptr);
    if (id == nullptr) return JNI_FALSE;
    bool result = setFeature(id, enabled == JNI_TRUE);
    env->ReleaseStringUTFChars(modId, id);
    return result ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_UnViableTweaksMod_nativeSetConfig(
        JNIEnv*, jclass, jboolean outlineRgb, jint outlineColor, jboolean nametagRgb,
        jint nametagColor, jint shadowColor, jint hitColor, jboolean hitRgb,
        jint hitOpacity, jboolean fogRgb, jint fogColor) {
    {
        std::lock_guard<std::mutex> lock(g_configMutex);
        g_config.outlineRgb = outlineRgb == JNI_TRUE;
        g_config.outlineColor = static_cast<std::uint32_t>(outlineColor);
        g_config.nametagRgb = nametagRgb == JNI_TRUE;
        g_config.nametagColor = static_cast<std::uint32_t>(nametagColor);
        g_config.shadowColor = static_cast<std::uint32_t>(shadowColor);
        g_config.hitColor = static_cast<std::uint32_t>(hitColor);
        g_config.hitRgb = hitRgb == JNI_TRUE;
        g_config.hitOpacity = hitOpacity < 0 ? 0 : (hitOpacity > 100 ? 100 : hitOpacity);
        g_config.fogRgb = fogRgb == JNI_TRUE;
        g_config.fogColor = static_cast<std::uint32_t>(fogColor);
    }
    xelo::fog::setConfig(fogRgb == JNI_TRUE, static_cast<std::uint32_t>(fogColor));
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_UnViableTweaksMod_nativeSetMenuSuspended(
        JNIEnv*, jclass, jboolean value) {
    g_menuSuspended.store(value == JNI_TRUE, std::memory_order_release);
    xelo::fog::setMenuSuspended(value == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_UnViableTweaksMod_nativeDisableAll(
        JNIEnv*, jclass) {
    {
        std::lock_guard<std::mutex> lock(g_configMutex);
        g_config.noParticles = false;
        g_config.noFlipbook = false;
        g_config.noShadow = false;
        g_config.noWeather = false;
        g_config.noStars = false;
        g_config.noSunMoon = false;
        g_config.outlineEnabled = false;
        g_config.nametagEnabled = false;
        g_config.hitColorEnabled = false;
        g_config.fogColorEnabled = false;
        g_config.shadowOverride = false;
    }
    xelo::fog::setEnabled(false);
    g_hooksRequested.store(false, std::memory_order_release);
}
