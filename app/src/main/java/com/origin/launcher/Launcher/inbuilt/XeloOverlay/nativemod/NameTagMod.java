package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;
import android.util.Log;

public class NameTagMod {
    private static final String TAG = "XeloNameTag";

    private static boolean patched = false;
    private static boolean nativeReady = false;
    private static boolean iconLoaded = false;

    public static synchronized boolean patch() {
        return patchInternal(null);
    }

    public static synchronized boolean patch(Context context) {
        return patchInternal(context);
    }

    private static boolean patchInternal(Context context) {
        if (!InbuiltModsNative.loadLibrary()) return false;
        if (!nativeReady && context != null) {
            iconLoaded = loadIcon(context);
            if (!iconLoaded) {
                Log.w(TAG, "Could not load the Xelo name tag icon; keeping the vanilla name tag");
            }
            nativeReady = true;
        }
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
    private static native boolean setNametagIcon(byte[] rgba, int width, int height);
}
