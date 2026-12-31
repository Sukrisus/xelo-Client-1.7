package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class FpsMod {
    private static final String TAG = "XeloFps";

    public static boolean init() {
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            return nativeInit();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not initialize FPS native", error);
            return false;
        }
    }

    public static native boolean nativeInit();
    public static native int nativeGetFps();
    public static native boolean nativeIsInitialized();
}