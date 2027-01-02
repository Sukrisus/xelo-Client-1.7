package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class FreeLookMod {
    private static final String TAG = "XeloFreeLook";
    private static boolean loaded = false;

    public static synchronized boolean setEnabled(boolean enabled) {
        if (!loaded && !enabled) return true;
        if (!NativeModRuntime.isGameProcessReady()) return false;
        try {
            if (!loaded) {
                if (!NativeModRuntime.loadLibrary("xelo_worldedit")) return false;
                loaded = true;
            }
            return nativeSetEnabled(enabled);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change FreeLook", error);
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
