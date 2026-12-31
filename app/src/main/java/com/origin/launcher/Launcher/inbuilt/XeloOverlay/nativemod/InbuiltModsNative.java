package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

public class InbuiltModsNative {
    private static boolean libraryLoaded = false;

    public static synchronized boolean loadLibrary() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (libraryLoaded) return true;
        if (!NativeModRuntime.loadLibrary("XeloOverlay")) return false;
        libraryLoaded = true;
        return true;
    }

    public static boolean isLoaded() {
        return libraryLoaded;
    }
}
