#define DISCORDPP_IMPLEMENTATION
#include "discordpp.h"

#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <cstdint>
#include <ctime>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

constexpr char kLogTag[] = "XeloDiscordRPC";

struct NativeRpc {
    std::mutex clientMutex;
    std::mutex callbackMutex;
    std::unique_ptr<discordpp::Client> client;
    JavaVM* vm = nullptr;
    jobject javaObject = nullptr;
    jmethodID resultMethod = nullptr;
    std::atomic<jlong> handle{0};
    std::atomic<bool> destroyed{false};
    std::uint64_t startTime = static_cast<std::uint64_t>(std::time(nullptr));
};

using NativeRpcPtr = std::shared_ptr<NativeRpc>;
using NativeRpcHolder = NativeRpcPtr;

void logError(const char* message)
{
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s", message == nullptr ? "unknown error" : message);
}

NativeRpcPtr stateFromHandle(jlong handle)
{
    if (handle == 0) {
        return nullptr;
    }
    auto* holder = reinterpret_cast<NativeRpcHolder*>(handle);
    return *holder;
}

std::string stringFromJava(JNIEnv* env, jstring value)
{
    if (value == nullptr) {
        return {};
    }
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (chars == nullptr) {
        return {};
    }
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

std::string presenceText(std::string value, const char* fallback)
{
    // Discord requires presence state/details to contain 2..128 characters.
    if (value.size() < 2 || value.size() > 128) {
        value = fallback;
    }
    return value;
}

JNIEnv* attachThread(NativeRpcPtr const& state, bool& detachThread)
{
    detachThread = false;
    if (state->vm == nullptr) {
        return nullptr;
    }

    JNIEnv* env = nullptr;
    jint result = state->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (result == JNI_EDETACHED) {
        if (state->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
            return nullptr;
        }
        detachThread = true;
    } else if (result != JNI_OK) {
        return nullptr;
    }
    return env;
}

void dispatchResult(NativeRpcPtr const& state, bool successful, std::string const& error)
{
    if (state == nullptr || state->destroyed.load(std::memory_order_acquire)) {
        return;
    }

    // The callback can arrive on an SDK worker thread. Serialize it with
    // nativeDestroy so the Java global reference cannot be released mid-call.
    std::lock_guard<std::mutex> callbackLock(state->callbackMutex);
    if (state->destroyed.load(std::memory_order_acquire) || state->javaObject == nullptr) {
        return;
    }

    bool detachThread = false;
    JNIEnv* env = attachThread(state, detachThread);
    if (env == nullptr) {
        logError("Unable to attach Discord RPC callback thread to JVM");
        return;
    }

    jstring message = env->NewStringUTF(error.empty() ? "Discord RPC update failed" : error.c_str());
    env->CallVoidMethod(state->javaObject,
                        state->resultMethod,
                        state->handle.load(std::memory_order_acquire),
                        message,
                        successful ? JNI_TRUE : JNI_FALSE);
    if (message != nullptr) {
        env->DeleteLocalRef(message);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    if (detachThread) {
        state->vm->DetachCurrentThread();
    }
}

void deleteJavaGlobalRef(JNIEnv* env, NativeRpcPtr const& state)
{
    std::lock_guard<std::mutex> callbackLock(state->callbackMutex);
    if (state->javaObject != nullptr && env != nullptr) {
        env->DeleteGlobalRef(state->javaObject);
        state->javaObject = nullptr;
    }
    state->resultMethod = nullptr;
}

} // namespace

extern "C" JNIEXPORT jlong JNICALL
Java_com_origin_launcher_discord_DiscordRPC_nativeCreate(
  JNIEnv* env,
  jobject javaObject,
  jlong applicationId)
{
    NativeRpcPtr state;
    NativeRpcHolder* holder = nullptr;
    try {
        state = std::make_shared<NativeRpc>();
        holder = new NativeRpcHolder(state);
        state->handle = reinterpret_cast<jlong>(holder);

        if (env->GetJavaVM(&state->vm) != JNI_OK || state->vm == nullptr) {
            throw std::runtime_error("Unable to obtain JavaVM");
        }
        state->javaObject = env->NewGlobalRef(javaObject);
        if (state->javaObject == nullptr) {
            throw std::runtime_error("Unable to retain Discord RPC callback");
        }

        jclass javaClass = env->GetObjectClass(javaObject);
        if (javaClass == nullptr) {
            throw std::runtime_error("Unable to inspect Discord RPC callback class");
        }
        state->resultMethod = env->GetMethodID(
          javaClass, "onNativePresenceResult", "(JLjava/lang/String;Z)V");
        env->DeleteLocalRef(javaClass);
        if (state->resultMethod == nullptr) {
            throw std::runtime_error("Discord RPC callback method is missing");
        }

        // Direct RPC intentionally does not call Client::Connect(). Set the
        // application ID and let UpdateRichPresence use Discord's local RPC
        // service, without starting Xelo's OAuth flow.
        state->client = std::make_unique<discordpp::Client>();
        state->client->SetApplicationId(static_cast<uint64_t>(applicationId));
        return state->handle.load(std::memory_order_acquire);
    } catch (std::exception const& error) {
        logError(error.what());
    } catch (...) {
        logError("Unknown error while creating Discord RPC client");
    }

    if (state != nullptr) {
        state->destroyed.store(true);
        state->client.reset();
        deleteJavaGlobalRef(env, state);
    }
    delete holder;
    return 0;
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_discord_DiscordRPC_nativeUpdatePresence(
  JNIEnv* env,
  jobject,
  jlong handle,
  jstring activityText,
  jstring detailsText)
{
    NativeRpcPtr state = stateFromHandle(handle);
    if (state == nullptr) {
        return;
    }

    std::string error;
    try {
        std::lock_guard<std::mutex> clientLock(state->clientMutex);
        if (state->destroyed.load(std::memory_order_acquire) || state->client == nullptr) {
            return;
        }

        discordpp::Activity activity;
        activity.SetType(discordpp::ActivityTypes::Playing);
        activity.SetName("Xelo Client");
        activity.SetState(presenceText(stringFromJava(env, activityText), "Using Xelo Client"));
        activity.SetDetails(presenceText(stringFromJava(env, detailsText), "In launcher"));

        discordpp::ActivityTimestamps timestamps;
        // Keep the elapsed timer stable across presence text updates.
        timestamps.SetStart(state->startTime);
        activity.SetTimestamps(timestamps);

        std::weak_ptr<NativeRpc> weakState(state);
        state->client->UpdateRichPresence(
          std::move(activity), [weakState](discordpp::ClientResult result) {
              auto callbackState = weakState.lock();
              if (callbackState == nullptr) {
                  return;
              }
              bool successful = result.Successful();
              std::string message;
              if (!successful) {
                  message = result.ToString();
                  if (message.empty()) {
                      message = result.Error();
                  }
              }
              dispatchResult(callbackState, successful, message);
          });
    } catch (std::exception const& exception) {
        error = exception.what();
    } catch (...) {
        error = "Unknown error while updating Discord Rich Presence";
    }

    if (!error.empty()) {
        logError(error.c_str());
        dispatchResult(state, false, error);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_discord_DiscordRPC_nativeRunCallbacks(
  JNIEnv*,
  jobject,
  jlong handle)
{
    NativeRpcPtr state = stateFromHandle(handle);
    if (state == nullptr) {
        return;
    }
    try {
        std::lock_guard<std::mutex> clientLock(state->clientMutex);
        if (!state->destroyed.load(std::memory_order_acquire) && state->client != nullptr) {
            discordpp::RunCallbacks();
        }
    } catch (std::exception const& error) {
        logError(error.what());
        dispatchResult(state, false, error.what());
    } catch (...) {
        logError("Unknown error while running Discord RPC callbacks");
        dispatchResult(state, false, "Unknown error while running Discord RPC callbacks");
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_origin_launcher_discord_DiscordRPC_nativeDestroy(
  JNIEnv* env,
  jobject,
  jlong handle)
{
    if (handle == 0) {
        return;
    }
    auto* holder = reinterpret_cast<NativeRpcHolder*>(handle);
    NativeRpcPtr state = *holder;
    if (state == nullptr) {
        delete holder;
        return;
    }

    try {
        std::lock_guard<std::mutex> clientLock(state->clientMutex);
        state->destroyed.store(true, std::memory_order_release);
        if (state->client != nullptr) {
            state->client->ClearRichPresence();
            state->client.reset();
        }
    } catch (std::exception const& error) {
        logError(error.what());
        state->destroyed.store(true, std::memory_order_release);
        state->client.reset();
    } catch (...) {
        logError("Unknown error while destroying Discord RPC client");
        state->destroyed.store(true, std::memory_order_release);
        state->client.reset();
    }

    state->handle = 0;
    deleteJavaGlobalRef(env, state);
    delete holder;
}
