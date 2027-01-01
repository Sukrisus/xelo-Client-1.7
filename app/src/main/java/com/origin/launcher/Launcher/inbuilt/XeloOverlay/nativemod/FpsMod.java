package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class FpsMod {
    private static final String TAG = "XeloFps";
    private static boolean menuSuspended;
    private static boolean enabled = true;

    public static synchronized boolean init() {
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            nativeSetMenuSuspended(menuSuspended || !enabled);
            return nativeInit();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not initialize FPS native", error);
            return false;
        }
    }

    /** Changes only the native gate; the Java overlay lifecycle owns visibility. */
    public static synchronized void setEnabled(boolean value) {
        enabled = value;
        if (!InbuiltModsNative.isLoaded()) return;
        try {
            nativeSetMenuSuspended(menuSuspended || !enabled);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not change native FPS state", error);
        }
    }

    public static synchronized void setMenuSuspended(boolean value) {
        menuSuspended = value;
        if (!InbuiltModsNative.isLoaded()) return;
        try {
            nativeSetMenuSuspended(menuSuspended || !enabled);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not suspend native FPS", error);
        }
    }

    public static native boolean nativeInit();
    private static native void nativeSetMenuSuspended(boolean suspended);
    public static native int nativeGetFps();
    public static native boolean nativeIsInitialized();
}
