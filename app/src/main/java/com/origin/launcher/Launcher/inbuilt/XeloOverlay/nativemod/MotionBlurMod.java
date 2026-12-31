package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class MotionBlurMod {
    private static final String TAG = "XeloMotionBlur";

    private static boolean loaded = false;
    private static boolean enabled = false;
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

    /** Sets the blend strength as a percentage, preserving 100 as the original strength. */
    public static synchronized void setAmount(int percent) {
        amount = Math.max(0, Math.min(100, percent)) / 100.0f;
        if (!loaded || !NativeModRuntime.isGameProcessReady()) return;
        try {
            nativeSetAmount(amount);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not set Motion Blur amount", error);
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled);
    private static native void nativeSetAmount(float amount);
}
