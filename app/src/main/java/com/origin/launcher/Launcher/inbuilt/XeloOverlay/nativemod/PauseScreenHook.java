package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;
import com.origin.launcher.Launcher.inbuilt.overlay.ModMenuOverlay;

/** Native PauseScreenController lifecycle bridge used by the mod menu. */
public final class PauseScreenHook {
    private static final String TAG = "PauseScreenHook";

    // Keep Android classes out of PauseScreenHook's static initializer. Local
    // unit tests and pre-ready state queries must not initialize a Handler.
    private static final class MainThreadHandler {
        private static final Handler INSTANCE = new Handler(Looper.getMainLooper());
    }

    private static volatile boolean initialized;
    private static boolean initializationAttempted;

    private PauseScreenHook() {}

    private static synchronized boolean ensureInitialized() {
        if (initialized) return true;
        if (!NativeModRuntime.isGameProcessReady()) return false;
        if (initializationAttempted) return false;
        initializationAttempted = true;

        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            initialized = nativeInitialize();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not initialize pause-screen hooks", error);
            initialized = false;
        }
        if (initialized) {
            try {
                // Cover a transition that raced with hook installation.
                onNativePauseScreenStateChanged(nativeIsPauseMenuOpen());
            } catch (LinkageError | RuntimeException error) {
                Log.e(TAG, "Could not read initial pause-screen state", error);
            }
        }
        return initialized;
    }

    /** Installs the hooks once the game library is ready. */
    public static boolean initialize() {
        return ensureInitialized();
    }

    /** Safe entry point for overlays; an unavailable build fails closed. */
    public static boolean isPauseMenuOpenSafe() {
        if (!ensureInitialized()) return false;
        try {
            return nativeIsPauseMenuOpen();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read pause-screen state", error);
            return false;
        }
    }

    /** Returns whether the game currently reports its actual HUD screen. */
    public static boolean isGameHudScreenSafe() {
        if (!ensureInitialized()) return false;
        try {
            return nativeIsGameHudScreen();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read the game HUD screen", error);
            return false;
        }
    }

    /**
     * Returns the cached generic ClientInstance::isShowingMenu state. Display
     * visibility uses the actual HUD screen instead; fail closed when the
     * predicate is unavailable so a non-HUD menu cannot show the displays.
     */
    public static boolean isShowingMenuSafe() {
        if (!ensureInitialized()) return true;
        try {
            return nativeIsShowingMenu();
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not read ClientInstance::isShowingMenu", error);
            return true;
        }
    }

    /**
     * Called from native code on an attached game thread. The actual overlay
     * operation is always posted to Android's main thread.
     */
    public static void onNativePauseScreenStateChanged(boolean open) {
        MainThreadHandler.INSTANCE.post(() -> {
            InbuiltOverlayManager manager = InbuiltOverlayManager.getInstance();
            if (manager == null) return;
            // This callback also covers non-pause screens through the native
            // update/menu detours. Coalesce it with ticks before reading state.
            manager.requestScreenStateChanged();
            ModMenuOverlay overlay = manager.getModMenuOverlay();
            if (overlay != null) overlay.onPauseScreenChanged(open);
        });
    }

    private static native boolean nativeInitialize();
    private static native boolean nativeIsPauseMenuOpen();
    private static native boolean nativeIsGameHudScreen();
    private static native boolean nativeIsShowingMenu();
}
