package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class InbuiltModsNative {
    private static final String TAG = "XeloNative";
    private static boolean libraryLoaded = false;

    public static synchronized boolean loadLibrary() {
        if (libraryLoaded) return true;
        try {
            System.loadLibrary("XeloOverlay");
            libraryLoaded = true;
            return true;
        } catch (LinkageError | RuntimeException e) {
            Log.e(TAG, "Could not load XeloOverlay", e);
            return false;
        }
    }

    public static boolean isLoaded() {
        return libraryLoaded;
    }
}