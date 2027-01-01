package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/** Forces Ore UI registrations to use the classic JSON UI on the next game start. */
public final class ForceCloseOreUiMod {
    private static final String TAG = "XeloForceCloseOreUI";

    private static boolean enabled = false;

    private ForceCloseOreUiMod() {}

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && !enabled) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change Force Close Ore UI", error);
            return false;
        }
    }

    public static boolean isEnabled() {
        return enabled;
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
