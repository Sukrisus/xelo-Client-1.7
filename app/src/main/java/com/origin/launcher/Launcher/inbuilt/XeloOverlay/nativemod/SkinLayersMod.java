package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;

import java.io.File;

public class SkinLayersMod {

    private static boolean loaded = false;

    /** Loads on first enable; once loaded, disabling keeps the hooks dormant for live toggles. */
    public static synchronized boolean setEnabled(Context context, boolean enabled) {
        if (!enabled && !loaded) return true;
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
