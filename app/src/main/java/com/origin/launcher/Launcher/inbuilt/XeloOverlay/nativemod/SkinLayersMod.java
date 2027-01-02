package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;
import android.util.Log;

import java.io.File;

public class SkinLayersMod {
    private static final String TAG = "XeloSkinLayers";
    private static boolean loaded = false;

    /** Loads on first enable; once loaded, disabling keeps the hooks dormant for live toggles. */
    public static synchronized boolean setEnabled(Context context, boolean enabled) {
        if (!enabled && !loaded) return true;
        if (!NativeModRuntime.isGameProcessReady()) return false;
        try {
            if (!loaded) {
                if (!NativeModRuntime.loadLibrary("skinlayers3d")) return false;
                loaded = true;
            }
            return nativeSetEnabled(enabled, new File(context.getFilesDir(), "skins.db").getAbsolutePath());
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change 3D Skin Layers", error);
            return false;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled, String databasePath);
}
