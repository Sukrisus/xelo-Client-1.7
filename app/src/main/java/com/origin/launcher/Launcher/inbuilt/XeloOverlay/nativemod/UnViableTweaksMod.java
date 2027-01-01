package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;
import android.util.Log;

import com.origin.launcher.Launcher.inbuilt.manager.UnViableTweaksSettings;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

import java.util.HashSet;
import java.util.Set;

/** Process-local bridge for the supplied UnViableTweaks OpenGL module. */
public final class UnViableTweaksMod {
    private static final String TAG = "XeloUnViableTweaks";
    private static final Set<String> enabledMods = new HashSet<>();
    private static boolean menuSuspended;

    private UnViableTweaksMod() {}

    public static synchronized boolean setEnabled(Context context, String modId, boolean value) {
        if (!ModIds.isUnViableTweaks(modId)) return false;
        if (!value && !enabledMods.contains(modId)) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            nativeSetMenuSuspended(menuSuspended);
            // Push colors/RGB flags before installing the first hooks. The
            // native feature flags themselves are changed only by this call.
            syncSettings(context);
            boolean result = nativeSetEnabled(modId, value);
            if (result) {
                if (value) enabledMods.add(modId);
                else enabledMods.remove(modId);
            }
            return result;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change " + modId, error);
            return false;
        }
    }

    public static synchronized boolean isEnabled(String modId) {
        return enabledMods.contains(modId);
    }

    /** Keeps installed GLES hooks as pass-throughs without clearing selections. */
    public static synchronized void setMenuSuspended(boolean value) {
        menuSuspended = value;
        if (!InbuiltModsNative.isLoaded()) return;
        try {
            nativeSetMenuSuspended(value);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not suspend UnViableTweaks", error);
        }
    }

    /** Pushes persisted color/RGB values into the game process when it is ready. */
    public static synchronized void syncSettings(Context context) {
        if (context == null || !NativeModRuntime.isGameProcessReady()
                || !InbuiltModsNative.isLoaded()) return;
        try {
            nativeSetConfig(
                    UnViableTweaksSettings.isOutlineRgbEnabled(context),
                    UnViableTweaksSettings.getOutlineColor(context),
                    UnViableTweaksSettings.isNametagRgbEnabled(context),
                    UnViableTweaksSettings.getNametagColor(context),
                    UnViableTweaksSettings.getShadowColor(context),
                    UnViableTweaksSettings.getHitColor(context),
                    UnViableTweaksSettings.isHitRgbEnabled(context),
                    UnViableTweaksSettings.getHitOpacity(context),
                    UnViableTweaksSettings.isFogRgbEnabled(context),
                    UnViableTweaksSettings.getFogColor(context));
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not synchronize UnViableTweaks settings", error);
        }
    }

    /** Clears every feature flag while leaving installed hooks as pass-throughs. */
    public static synchronized boolean disableAll() {
        if (!InbuiltModsNative.isLoaded() || !NativeModRuntime.isGameProcessReady()) {
            enabledMods.clear();
            return true;
        }
        try {
            nativeDisableAll();
            enabledMods.clear();
            return true;
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not disable UnViableTweaks", error);
            return false;
        }
    }

    private static native boolean nativeSetEnabled(String modId, boolean enabled);
    private static native void nativeSetMenuSuspended(boolean suspended);
    private static native void nativeSetConfig(boolean outlineRgb, int outlineColor,
            boolean nametagRgb, int nametagColor, int shadowColor, int hitColor,
            boolean hitRgb, int hitOpacity, boolean fogRgb, int fogColor);
    private static native void nativeDisableAll();
}
