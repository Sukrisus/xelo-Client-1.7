package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;

import java.io.File;

/** Xelo-owned lifecycle for the inbuilt Variable Item Appearances module. */
public class ViaMod {

    private static boolean loaded = false;

    private static File gameFilesDir(Context context) {
        File filesDir = context.getFilesDir();
        if (filesDir == null) return null;
        // MinecraftActivity can already return .../games/com.mojang when
        // version isolation is enabled. The application context returns the
        // launcher's files directory instead, so append the game directory.
        if ("com.mojang".equals(filesDir.getName())) return filesDir;
        return new File(filesDir, "games/com.mojang");
    }

    public static synchronized boolean setEnabled(Context context, boolean enabled) {
        // Do not load a native module or start its worker while it is off.
        if (!enabled && !loaded) return true;
        try {
            if (!loaded) {
                System.loadLibrary("via");
                loaded = true;
            }
            File gameFilesDir = gameFilesDir(context);
            if (gameFilesDir == null) return false;
            String configDir = new File(gameFilesDir, "via").getAbsolutePath();
            return nativeSetEnabled(enabled, configDir);
        } catch (UnsatisfiedLinkError | SecurityException e) {
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled, String configDir);
}
