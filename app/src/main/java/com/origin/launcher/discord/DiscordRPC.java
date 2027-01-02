package com.origin.launcher.discord;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

/**
 * Discord Rich Presence over the Social SDK's direct Android RPC transport.
 *
 * <p>This class deliberately does not use OAuth, Discord Gateway, or
 * {@code Client::Connect}. The native client is configured with an application
 * ID and updates presence through the Discord app's local RPC service. The
 * Discord app must therefore already be installed and signed in, but Xelo does
 * not need to show its account-linking screen.</p>
 */
public class DiscordRPC {
    private static final String TAG = "DiscordRPC";
    private static final long APPLICATION_ID = 1403634750559752296L;
    private static final long CALLBACK_INTERVAL_MS = 100L;
    private static final long CONNECT_TIMEOUT_MS = 10000L;
    private static final long RECONNECT_DELAY_MS = 5000L;
    private static final String DEFAULT_ACTIVITY = "Using Xelo Client";
    private static final String DEFAULT_DETAILS = "In launcher";
    private static final String PREFS_NAME = "discord_rpc_prefs";
    private static final String KEY_PRESENCE_ENABLED = "presence_enabled";

    private static final String NATIVE_LOAD_ERROR = loadNativeLibrary();

    private static String loadNativeLibrary() {
        try {
            System.loadLibrary("xelo_discord");
            return null;
        } catch (UnsatisfiedLinkError error) {
            Log.e(TAG, "Unable to load the Discord RPC native library", error);
            return error.getMessage() == null ? "native library unavailable" : error.getMessage();
        }
    }

    public interface DiscordRPCCallback {
        void onConnected();
        void onDisconnected();
        void onError(String error);
        void onPresenceUpdated();
    }

    private final Handler mainHandler;
    private final SharedPreferences preferences;

    private volatile DiscordRPCCallback callback;
    private volatile boolean enabled;
    private volatile boolean connected;
    private volatile boolean connecting;
    private volatile boolean destroyed;
    private volatile boolean shouldReconnect = true;
    private volatile long nativeHandle;
    private volatile String currentActivity = DEFAULT_ACTIVITY;
    private volatile String currentDetails = DEFAULT_DETAILS;

    // These flags are only touched on the main thread.
    private boolean callbackPumpScheduled;
    private boolean connectTimeoutScheduled;
    private boolean reconnectScheduled;

    private final Runnable callbackPump = new Runnable() {
        @Override
        public void run() {
            callbackPumpScheduled = false;
            if (destroyed || !enabled) return;
            long handle = nativeHandle;
            if (handle == 0) return;
            try {
                nativeRunCallbacks(handle);
            } catch (Throwable error) {
                Log.e(TAG, "Discord RPC callback pump failed", error);
                failNative(handle, "Discord RPC callback pump failed");
                return;
            }
            if (!destroyed && nativeHandle == handle) {
                callbackPumpScheduled = true;
                mainHandler.postDelayed(this, CALLBACK_INTERVAL_MS);
            }
        }
    };

    private final Runnable connectTimeout = new Runnable() {
        @Override
        public void run() {
            connectTimeoutScheduled = false;
            if (destroyed || !connecting) return;
            failNative(nativeHandle,
                    "Discord Rich Presence is unavailable. Install Discord and sign in to the Discord app.");
        }
    };

    private final Runnable reconnect = new Runnable() {
        @Override
        public void run() {
            reconnectScheduled = false;
            if (!destroyed && enabled && shouldReconnect) startInternal();
        }
    };

    public DiscordRPC(Context context) {
        if (context == null) {
            throw new IllegalArgumentException("Context is required");
        }
        Context applicationContext = context.getApplicationContext();
        Context preferenceContext = applicationContext == null ? context : applicationContext;
        preferences = preferenceContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        enabled = preferences.getBoolean(KEY_PRESENCE_ENABLED, true);
        mainHandler = new Handler(Looper.getMainLooper());
    }

    public void setCallback(DiscordRPCCallback callback) {
        this.callback = callback;
    }

    public boolean isConnected() {
        return connected && !destroyed;
    }

    public boolean isConnecting() {
        return connecting && !destroyed;
    }

    public boolean isEnabled() {
        return enabled && !destroyed;
    }

    /** Explicitly enables presence, including when the user taps the Settings button. */
    public void connect() {
        if (destroyed) return;
        enabled = true;
        preferences.edit().putBoolean(KEY_PRESENCE_ENABLED, true).commit();
        startInternal();
    }

    /** Starts direct RPC at launch without overriding an explicit user choice to disable it. */
    public void start() {
        startInternal();
    }

    private void startInternal() {
        if (destroyed || !enabled || connected || connecting) return;
        if (NATIVE_LOAD_ERROR != null) {
            notifyError("Discord Rich Presence is unavailable: " + NATIVE_LOAD_ERROR);
            return;
        }
        runOnMain(() -> {
            if (destroyed || !enabled || connected || connecting) return;
            connecting = true;
            shouldReconnect = true;
            cancelReconnect();
            try {
                long handle = nativeCreate(APPLICATION_ID);
                if (handle == 0) {
                    connecting = false;
                    notifyError("Unable to initialize Discord Rich Presence. Install Discord and sign in to the Discord app.");
                    scheduleReconnect();
                    return;
                }
                nativeHandle = handle;
                startCallbackPump();
                connectTimeoutScheduled = true;
                mainHandler.postDelayed(connectTimeout, CONNECT_TIMEOUT_MS);
                publishNativePresence();
            } catch (Throwable error) {
                Log.e(TAG, "Unable to start direct Discord RPC", error);
                connecting = false;
                resetNative();
                notifyError("Unable to start Discord Rich Presence: " + safeMessage(error));
                scheduleReconnect();
            }
        });
    }

    /** Saves and publishes the latest launcher presence without requiring login. */
    public void updatePresence(String activity, String details) {
        currentActivity = activity == null ? "" : activity;
        currentDetails = details == null ? "" : details;
        runOnMain(() -> {
            // Menu/game updates never re-enable presence after the user disabled it.
            if (destroyed || !enabled) return;
            if (nativeHandle != 0) {
                publishNativePresence();
            }
        });
    }

    private void publishNativePresence() {
        long handle = nativeHandle;
        if (handle == 0 || destroyed || !enabled) return;
        try {
            nativeUpdatePresence(handle, currentActivity, currentDetails);
        } catch (Throwable error) {
            Log.e(TAG, "Unable to update direct Discord presence", error);
            failNative(handle, "Unable to update Discord Rich Presence: " + safeMessage(error));
        }
    }

    private void startCallbackPump() {
        if (callbackPumpScheduled || destroyed) return;
        callbackPumpScheduled = true;
        mainHandler.postDelayed(callbackPump, CALLBACK_INTERVAL_MS);
    }

    private void stopCallbackPump() {
        callbackPumpScheduled = false;
        mainHandler.removeCallbacks(callbackPump);
    }

    private void cancelConnectTimeout() {
        connectTimeoutScheduled = false;
        mainHandler.removeCallbacks(connectTimeout);
    }

    private void scheduleReconnect() {
        runOnMain(() -> {
            if (!enabled || !shouldReconnect || destroyed || reconnectScheduled) return;
            reconnectScheduled = true;
            mainHandler.postDelayed(reconnect, RECONNECT_DELAY_MS);
        });
    }

    private void cancelReconnect() {
        reconnectScheduled = false;
        mainHandler.removeCallbacks(reconnect);
    }

    /** Called by JNI on an SDK thread; all UI/state work is marshalled to main. */
    @SuppressWarnings("unused")
    private void onNativePresenceResult(long handle, String error, boolean successful) {
        // Always defer, even when JNI called us on the main thread. The SDK may
        // invoke this from inside RunCallbacks while its client mutex is held;
        // running failure cleanup inline would deadlock that mutex.
        mainHandler.post(() -> {
            if (destroyed || !enabled || handle != nativeHandle) return;
            if (successful) {
                cancelConnectTimeout();
                connecting = false;
                boolean firstConnection = !connected;
                connected = true;
                DiscordRPCCallback currentCallback = callback;
                if (currentCallback != null) {
                    if (firstConnection) currentCallback.onConnected();
                    currentCallback.onPresenceUpdated();
                }
                return;
            }

            String message = error == null || error.isEmpty()
                    ? "Discord Rich Presence update failed. Install Discord and sign in to the Discord app."
                    : "Discord Rich Presence: " + error;
            failNative(handle, message);
        });
    }

    private void failNative(long handle, String error) {
        if (destroyed || !enabled || handle != nativeHandle) return;
        boolean wasConnected = connected;
        connecting = false;
        connected = false;
        cancelConnectTimeout();
        resetNative();
        notifyError(error);
        if (wasConnected) {
            DiscordRPCCallback currentCallback = callback;
            if (currentCallback != null) currentCallback.onDisconnected();
        }
        scheduleReconnect();
    }

    /** Must be called on the main thread. */
    private void resetNative() {
        stopCallbackPump();
        cancelConnectTimeout();
        long handle = nativeHandle;
        nativeHandle = 0;
        if (handle != 0) {
            try {
                nativeDestroy(handle);
            } catch (Throwable error) {
                Log.w(TAG, "Unable to destroy Discord RPC client cleanly", error);
            }
        }
    }

    public void disconnect() {
        enabled = false;
        preferences.edit().putBoolean(KEY_PRESENCE_ENABLED, false).commit();
        shouldReconnect = false;
        runOnMain(() -> {
            boolean wasActive = connected || connecting || nativeHandle != 0;
            connected = false;
            connecting = false;
            cancelReconnect();
            resetNative();
            if (wasActive) {
                DiscordRPCCallback currentCallback = callback;
                if (currentCallback != null) currentCallback.onDisconnected();
            }
        });
    }

    public void destroy() {
        if (destroyed) return;
        destroyed = true;
        shouldReconnect = false;
        runOnMain(() -> {
            connected = false;
            connecting = false;
            cancelReconnect();
            resetNative();
        });
    }

    private void notifyError(String error) {
        Log.w(TAG, error);
        runOnMain(() -> {
            DiscordRPCCallback currentCallback = callback;
            if (currentCallback != null) currentCallback.onError(error);
        });
    }

    private void runOnMain(Runnable runnable) {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            runnable.run();
        } else {
            mainHandler.post(runnable);
        }
    }

    private static String safeMessage(Throwable error) {
        String message = error.getMessage();
        return message == null || message.isEmpty() ? error.getClass().getSimpleName() : message;
    }

    private native long nativeCreate(long applicationId);
    private native void nativeUpdatePresence(long handle, String activity, String details);
    private native void nativeRunCallbacks(long handle);
    private native void nativeDestroy(long handle);
}
