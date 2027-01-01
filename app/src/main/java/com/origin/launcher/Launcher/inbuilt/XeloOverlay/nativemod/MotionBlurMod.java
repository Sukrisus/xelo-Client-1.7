package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class MotionBlurMod {
    private static final String TAG = "XeloMotionBlur";

    private static boolean loaded = false;
    private static boolean enabled = false;
    private static boolean menuSuspended = false;
    private static float amount = 1.0f;

    private static synchronized boolean loadLibrary() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (loaded) return true;
        if (!NativeModRuntime.loadLibrary("MotionBlur")) return false;
        loaded = true;
        return true;
    }

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && (!loaded || !enabled)) {
            enabled = false;
            return true;
        }
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (!loadLibrary()) return false;
        try {
            nativeSetMenuSuspended(menuSuspended);
            nativeSetAmount(amount);
        } catch (LinkageError | RuntimeException error) {
            // The amount is optional; do not block the existing enable/disable path.
            Log.e(TAG, "Could not set Motion Blur amount", error);
        }
        try {
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change Motion Blur", error);
            return false;
        }
    }

    public static boolean enable() {
        return setEnabled(true);
    }

    public static boolean disable() {
        return setEnabled(false);
    }

    public static boolean isEnabled() {
        return enabled;
    }

    /** Keeps GL resources alive while making every render detour a pass-through. */
    public static synchronized void setMenuSuspended(boolean value) {
        menuSuspended = value;
        if (!loaded || !NativeModRuntime.isGameProcessReady()) return;
        try {
            nativeSetMenuSuspended(value);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not suspend Motion Blur", error);
        }
    }

    /** 50% preserves the original strength; 100% doubles it. */
    public static synchronized void setAmount(int percent) {
        amount = Math.max(0, Math.min(100, percent)) / 50.0f;
        if (!loaded || !NativeModRuntime.isGameProcessReady()) return;
        try {
            nativeSetAmount(amount);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not set Motion Blur amount", error);
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled);
    private static native void nativeSetMenuSuspended(boolean suspended);
    private static native void nativeSetAmount(float amount);
}
