package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.util.Log;

public class XeloCore {
    private static final String TAG = "XeloCore";
    private static boolean loaded = false;

    private static synchronized boolean ensureLoaded() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (loaded) return true;
        if (!NativeModRuntime.loadLibrary("xelocore")) return false;
        loaded = true;
        return true;
    }

    /** Safe entry points used by overlays; native symbols retain their original names. */
    public static boolean isHudClearSafe() {
        if (!ensureLoaded()) return false;
        try {
            return isHudClear();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read HUD state", error);
            return false;
        }
    }

    /** The retail HUD screen, or false while its state is unknown. */
    public static boolean isHudScreenSafe() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        return PauseScreenHook.isGameHudScreenSafe();
    }

    public static boolean isPauseVisibleSafe() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        // Pause visibility now comes from the verified PauseScreenController
        // hooks in XeloOverlay, not the legacy prebuilt state byte.
        return PauseScreenHook.isPauseMenuOpenSafe();
    }

    /**
     * Whether display modules may be shown on the current screen. The normal
     * HUD/game state and the pause screen are allowed; start, play, and other
     * non-HUD menu screens are not.
     */
    public static boolean shouldShowDisplayModulesSafe() {
        if (!NativeModRuntime.isGameProcessReady()) return false;
        return shouldShowDisplayModules(isHudScreenSafe(), isPauseVisibleSafe());
    }

    /** Pure display-visibility rule, kept separate for transition tests. */
    public static boolean shouldShowDisplayModules(boolean hudScreenOpen, boolean pauseOpen) {
        return hudScreenOpen || pauseOpen;
    }

    /** The generic native ClientInstance::isShowingMenu predicate. */
    public static boolean isShowingMenuSafe() {
        if (!NativeModRuntime.isGameProcessReady()) return true;
        return PauseScreenHook.isShowingMenuSafe();
    }

    public static boolean isInWorldSafe() {
        if (!ensureLoaded()) return false;
        try {
            return isInWorld();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read world state", error);
            return false;
        }
    }

    private static native boolean isInWorld();
    private static native boolean isHudClear();
}
