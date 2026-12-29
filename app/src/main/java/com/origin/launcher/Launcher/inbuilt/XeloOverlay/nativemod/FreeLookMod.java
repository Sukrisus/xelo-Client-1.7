package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

public class FreeLookMod {

    private static boolean loaded = false;

    public static synchronized boolean setEnabled(boolean enabled) {
        if (!loaded && !enabled) return true;
        try {
            if (!loaded) {
                System.loadLibrary("xelo_worldedit");
                loaded = true;
            }
            return nativeSetEnabled(enabled);
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
