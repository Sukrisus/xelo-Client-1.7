package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class NameTagMod {
    private static final String TAG = "XeloNameTag";

    private static boolean patched = false;

    public static synchronized boolean patch() {
        if (patched) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            patched = patchNametag();
            return patched;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not patch Name Tag", error);
            return false;
        }
    }

    public static synchronized boolean unpatch() {
        if (!patched) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            boolean restored = unpatchNametag();
            if (restored) patched = false;
            return restored;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not restore Name Tag", error);
            return false;
        }
    }

    public static synchronized boolean isPatched() {
        return patched;
    }

    public static native boolean patchNametag();
    public static native boolean unpatchNametag();
}
