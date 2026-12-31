package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

/** Reads the local player's ENTT MoveInputComponent from the game process. */
public final class KeystrokesMod {
    public static final int INPUT_FORWARD = 1 << 0;
    public static final int INPUT_LEFT = 1 << 1;
    public static final int INPUT_BACKWARD = 1 << 2;
    public static final int INPUT_RIGHT = 1 << 3;
    public static final int INPUT_JUMP = 1 << 4;

    private static final String TAG = "XeloKeystrokes";
    private static boolean loaded = false;

    private KeystrokesMod() {}

    public static synchronized boolean setEnabled(boolean enabled) {
        if (!enabled && !loaded) return true;
        try {
            // The library is process-local, so an already-loaded reader can be
            // disabled even after MinecraftActivity clears process readiness.
            if (!enabled && loaded) return nativeSetEnabled(false);
            if (!NativeModRuntime.isGameProcessReady()) return false;
            if (!loaded) {
                if (!InbuiltModsNative.loadLibrary()) return false;
                loaded = true;
            }
            return nativeSetEnabled(enabled);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change native keystroke input reading", error);
            return false;
        }
    }

    /** Returns a bitmask, or -1 when no valid component sample is available. */
    public static int getInputState() {
        if (!loaded) return -1;
        try {
            return nativeGetInputState();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read native keystroke input", error);
            return -1;
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled);
    private static native int nativeGetInputState();
}
