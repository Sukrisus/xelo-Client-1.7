package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/** Controls the OpenGL background blur used by the in-game mod menu. */
public final class ModMenuBlurMod {
    private static final String TAG = "XeloModMenuBlur";

    private static boolean loaded;
    private static int amount = 50;

    private ModMenuBlurMod() {}

    private static synchronized boolean loadLibrary() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (loaded) return true;
        if (!NativeModRuntime.loadLibrary("MotionBlur")) return false;
        loaded = true;
        return true;
    }

    public static synchronized boolean setMenuOpen(boolean open) {
        if (!open) {
            if (loaded && NativeModRuntime.isGameProcessReady()) {
                try {
                    nativeSetMenuBlurEnabled(false);
                } catch (LinkageError | RuntimeException error) {
                    Log.w(TAG, "Could not disable menu blur", error);
                }
            }
            return true;
        }
        if (!loadLibrary()) return false;
        try {
            nativeSetMenuBlurAmount(amount / 100.0f);
            return nativeSetMenuBlurEnabled(true);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not enable menu blur", error);
            return false;
        }
    }

    public static synchronized void setAmount(int percent) {
        amount = Math.max(0, Math.min(100, percent));
        if (!loaded || !NativeModRuntime.isGameProcessReady()) return;
        try {
            nativeSetMenuBlurAmount(amount / 100.0f);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not change menu blur amount", error);
        }
    }

    private static native boolean nativeSetMenuBlurEnabled(boolean enabled);
    private static native void nativeSetMenuBlurAmount(float amount);
}
