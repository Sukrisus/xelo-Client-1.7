package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/**
 * Process-local native runtime state.
 *
 * <p>Modern Minecraft runs in {@code :game}, while the settings activity runs
 * in the default process. A static flag is therefore useful only inside one
 * process; it is not a cross-process readiness signal.</p>
 */
public final class NativeModRuntime {
    private static final String TAG = "XeloNative";
    private static volatile boolean gameProcessReady;

    private NativeModRuntime() {}

    public static boolean isGameProcessReady() {
        return gameProcessReady;
    }

    public static void setGameProcessReady(boolean ready) {
        gameProcessReady = ready;
    }

    /** Loads a library only after this process has loaded libminecraftpe.so. */
    public static synchronized boolean loadLibrary(String name) {
        if (!gameProcessReady) {
            Log.w(TAG, "Deferred native library " + name + " until the game process is ready");
            return false;
        }
        try {
            System.loadLibrary(name);
            return true;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not load native library " + name, error);
            return false;
        }
    }
}
