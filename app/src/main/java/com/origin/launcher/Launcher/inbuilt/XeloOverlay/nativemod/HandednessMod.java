package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/** Process-local bridge for the left-handed first-person render module. */
public final class HandednessMod {
    private static final String TAG = "XeloHandedness";

    private static boolean enabled;

    private HandednessMod() {}

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && !enabled) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change left-handed rendering", error);
            return false;
        }
    }

    public static boolean isEnabled() {
        return enabled;
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
