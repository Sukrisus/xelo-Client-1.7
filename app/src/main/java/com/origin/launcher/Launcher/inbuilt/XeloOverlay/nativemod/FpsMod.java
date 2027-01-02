package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class FpsMod {
    private static final String TAG = "XeloFps";
    private static boolean menuSuspended;
    private static boolean enabled = true;
    private static boolean debugActive;

    private static void updateNativeState() {
        if (!InbuiltModsNative.isLoaded()) return;
        try {
            // The Debug Menu is another consumer of the same EGL observer. Keep
            // sampling only when either visible consumer needs it.
            nativeSetMenuSuspended(menuSuspended || (!enabled && !debugActive));
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not change native FPS state", error);
        }
    }

    public static synchronized boolean init() {
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            updateNativeState();
            return nativeInit();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not initialize FPS native", error);
            return false;
        }
    }

    /** Initializes the shared FPS sampler for the F3 overlay only. */
    public static synchronized boolean initForDebug() {
        debugActive = true;
        if (!InbuiltModsNative.loadLibrary()) {
            debugActive = false;
            return false;
        }
        try {
            updateNativeState();
            if (nativeIsInitialized()) return true;
            final boolean initialized = nativeInit();
            if (!initialized) {
                debugActive = false;
                updateNativeState();
            }
            return initialized;
        } catch (LinkageError | RuntimeException error) {
            debugActive = false;
            updateNativeState();
            Log.e(TAG, "Could not initialize FPS native for Debug Menu", error);
            return false;
        }
    }

    public static synchronized void setDebugActive(boolean value) {
        debugActive = value;
        updateNativeState();
    }

    public static boolean isLoaded() {
        return InbuiltModsNative.isLoaded();
    }

    /** Changes only the native gate; the Java overlay lifecycle owns visibility. */
    public static synchronized void setEnabled(boolean value) {
        enabled = value;
        updateNativeState();
    }

    public static synchronized void setMenuSuspended(boolean value) {
        menuSuspended = value;
        updateNativeState();
    }

    public static native boolean nativeInit();
    private static native void nativeSetMenuSuspended(boolean suspended);
    public static native int nativeGetFps();
    public static native boolean nativeIsInitialized();
}
