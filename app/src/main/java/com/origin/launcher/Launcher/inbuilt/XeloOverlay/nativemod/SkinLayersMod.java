package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;

import java.io.File;

public class SkinLayersMod {

    private static boolean loaded = false;

    /** Installs the hooks on first use (even when off, so the toggle works live). */
    public static synchronized boolean setEnabled(Context context, boolean enabled) {
        try {
            if (!loaded) {
                System.loadLibrary("skinlayers3d");
                loaded = true;
            }
            return nativeSetEnabled(enabled, new File(context.getFilesDir(), "skins.db").getAbsolutePath());
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled, String databasePath);
}
