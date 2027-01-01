package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class XeloCore {
    private static final String TAG = "XeloCore";
    private static boolean loaded = false;

    private static synchronized boolean ensureLoaded() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (loaded) return true;
        if (!NativeModRuntime.loadLibrary("xelocore")) return false;
        loaded = true;
        return true;
    }

    /** Safe entry points used by overlays; native symbols retain their original names. */
    public static boolean isHudClearSafe() {
        if (!ensureLoaded()) return false;
        try {
            return isHudClear();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read HUD state", error);
            return false;
        }
    }

    public static boolean isPauseVisibleSafe() {
        if (!ensureLoaded()) return false;
        try {
            return isPauseVisible();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read pause state", error);
            return false;
        }
    }

    public static boolean isInWorldSafe() {
        if (!ensureLoaded()) return false;
        try {
            return isInWorld();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read world state", error);
            return false;
        }
    }

    private static native boolean isPauseVisible();
    private static native boolean isInWorld();
    private static native boolean isHudClear();
}
