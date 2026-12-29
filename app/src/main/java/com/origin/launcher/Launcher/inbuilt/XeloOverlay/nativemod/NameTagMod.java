package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

public class NameTagMod {

    public static boolean patch() {
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            return patchNametag();
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    public static boolean unpatch() {
        if (!InbuiltModsNative.isLoaded()) return false;
        try {
            return unpatchNametag();
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    public static native boolean patchNametag();
    public static native boolean unpatchNametag();
}