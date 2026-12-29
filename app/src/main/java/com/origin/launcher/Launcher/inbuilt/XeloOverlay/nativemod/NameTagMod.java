package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

public class NameTagMod {

    private static boolean loaded = false;
    private static boolean patched = false;

    public static synchronized boolean patch() {
        if (patched) return true;
        try {
            if (!loaded) {
                // The nametag functions live in this prebuilt library, not in XeloOverlay.
                System.loadLibrary("mtbinloader2");
                loaded = true;
            }
            patched = patchNametag();
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
        return patched;
    }

    public static synchronized boolean unpatch() {
        if (!patched) return false;
        boolean done = unpatchNametag();
        if (done) patched = false;
        return done;
    }

    public static native boolean patchNametag();
    public static native boolean unpatchNametag();
}
