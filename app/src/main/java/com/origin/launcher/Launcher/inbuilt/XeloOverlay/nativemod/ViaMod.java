package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;
import android.util.Log;

import java.io.File;

/** Xelo-owned lifecycle for the inbuilt CIT item-appearance module. */
public class ViaMod {
    private static final String TAG = "XeloVia";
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
        if (!NativeModRuntime.isGameProcessReady()) return false;
        try {
            if (!loaded) {
                if (!NativeModRuntime.loadLibrary("via")) return false;
                loaded = true;
            }
            File gameFilesDir = gameFilesDir(context);
            if (gameFilesDir == null) return false;
            String configDir = new File(gameFilesDir, "via").getAbsolutePath();
            return nativeSetEnabled(enabled, configDir);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change VIA", error);
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled, String configDir);
}
