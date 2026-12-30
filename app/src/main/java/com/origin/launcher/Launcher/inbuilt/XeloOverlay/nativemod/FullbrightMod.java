package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

public class FullbrightMod {

    private static boolean enabled = false;

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && !enabled) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (UnsatisfiedLinkError error) {
            return false;
        }
    }

    public static boolean isEnabled() {
        return enabled;
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
