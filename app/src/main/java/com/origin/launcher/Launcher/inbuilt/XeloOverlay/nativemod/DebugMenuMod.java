package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/** Reads local-player debug data from the game process. */
public final class DebugMenuMod {
    private static final String TAG = "XeloDebugMenu";
    private static boolean loaded = false;

    private DebugMenuMod() {}

    public static synchronized boolean setEnabled(boolean enabled) {
        if (!enabled && !loaded) return true;
        try {
            // A loaded library can be disabled after process readiness is cleared.
            if (!enabled && loaded) return nativeSetEnabled(false);
            if (!NativeModRuntime.isGameProcessReady()) return false;
            if (!loaded) {
                if (!InbuiltModsNative.loadLibrary()) return false;
                loaded = true;
            }
            return nativeSetEnabled(enabled);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change native Debug Menu state", error);
            return false;
        }
    }

    /** Returns native player lines, or an empty string when no sample is valid. */
    public static String getDebugText() {
        if (!loaded) return "";
        try {
            String text = nativeGetDebugText();
            return text != null ? text : "";
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read native Debug Menu data", error);
            return "";
        }
    }

    public static boolean isLoaded() {
        return loaded;
    }

    private static native boolean nativeSetEnabled(boolean enabled);
    private static native String nativeGetDebugText();
}
