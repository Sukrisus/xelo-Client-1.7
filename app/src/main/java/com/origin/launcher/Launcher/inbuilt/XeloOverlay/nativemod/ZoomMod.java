package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class ZoomMod {
    private static final String TAG = "XeloZoom";

    public static boolean init() {
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            return nativeInit();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not initialize Zoom", error);
            return false;
        }
    }

    public static native boolean nativeInit();
    public static native void nativeOnKeyDown();
    public static native void nativeOnKeyUp();
    public static native void nativeOnScroll(float delta);
    public static native void nativeSetAnimated(boolean animated);
    public static native boolean nativeIsZooming();
    public static native void nativeSetZoomLevel(float level);
    public static native float nativeGetZoomLevel();
}
