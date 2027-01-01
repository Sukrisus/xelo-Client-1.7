package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/** Process-local bridge for the supplied InGamePackSwitcher native module. */
public final class InGamePackSwitcherMod {
    private static final String TAG = "XeloInGamePackSwitcher";

    private static boolean enabled = false;

    private InGamePackSwitcherMod() {}

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && !enabled) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change In-Game Pack Switcher", error);
            return false;
        }
    }

    public static boolean isEnabled() {
        return enabled;
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
