package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;

import java.io.File;

/** Xelo-owned lifecycle for the inbuilt Variable Item Appearances module. */
public class ViaMod {

    private static boolean loaded = false;

    public static synchronized boolean setEnabled(Context context, boolean enabled) {
        // Do not load a native module or start its worker while it is off.
        if (!enabled && !loaded) return true;
        try {
            if (!loaded) {
                System.loadLibrary("via");
                loaded = true;
            }
            String configDir = new File(context.getFilesDir(), "via").getAbsolutePath();
            return nativeSetEnabled(enabled, configDir);
        } catch (UnsatisfiedLinkError | SecurityException e) {
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled, String configDir);
}
