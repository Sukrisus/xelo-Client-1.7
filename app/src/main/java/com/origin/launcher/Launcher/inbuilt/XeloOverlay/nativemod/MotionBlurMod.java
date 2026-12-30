package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

public class MotionBlurMod {

    private static boolean loaded = false;
    private static boolean enabled = false;

    private static synchronized boolean loadLibrary() {
        if (loaded) return true;
        try {
            System.loadLibrary("MotionBlur");
            loaded = true;
            return true;
        } catch (UnsatisfiedLinkError error) {
            return false;
        }
    }

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && (!loaded || !enabled)) {
            enabled = false;
            return true;
        }
        if (!loadLibrary()) return false;
        try {
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (UnsatisfiedLinkError error) {
            return false;
        }
    }

    public static boolean enable() {
        return setEnabled(true);
    }

    public static boolean disable() {
        return setEnabled(false);
    }

    public static boolean isEnabled() {
        return enabled;
    }

    private static native boolean nativeSetEnabled(boolean enabled);
}
