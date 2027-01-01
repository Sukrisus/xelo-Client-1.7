package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;
import android.util.Log;

import com.origin.launcher.Launcher.inbuilt.manager.ArmorHudSettings;

/** Process-local bridge for the original native Armor HUD renderer. */
public final class ArmorHudMod {
    private static final String TAG = "XeloArmorHud";
    private static boolean enabled;
    private static boolean menuSuspended;

    private ArmorHudMod() {}

    public static synchronized boolean setEnabled(boolean value) {
        if (!value && !enabled) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            nativeSetMenuSuspended(menuSuspended);
            boolean result = nativeSetEnabled(value);
            if (result) enabled = value;
            return result;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not change Armor HUD", error);
            return false;
        }
    }

    public static boolean isEnabled() {
        return enabled;
    }

    public static synchronized void setMenuSuspended(boolean value) {
        menuSuspended = value;
        if (!InbuiltModsNative.isLoaded()) return;
        try {
            nativeSetMenuSuspended(value);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not suspend Armor HUD", error);
        }
    }

    /** Pushes the persisted editor values into the game process when it is ready. */
    public static void syncSettings(Context context) {
        if (context == null || !NativeModRuntime.isGameProcessReady()
                || !InbuiltModsNative.isLoaded()) return;
        try {
            float x = ArmorHudSettings.getPositionX(context);
            float y = ArmorHudSettings.getPositionY(context);
            nativeSetConfig(
                    ArmorHudSettings.getVisibleSlots(context),
                    ArmorHudSettings.isDurabilityEnabled(context),
                    ArmorHudSettings.areDurabilityNumbersEnabled(context),
                    ArmorHudSettings.isHorizontal(context),
                    ArmorHudSettings.getSizeDp(context),
                    ArmorHudSettings.getLayoutScale(context),
                    ArmorHudSettings.getOpacity(context),
                    ArmorHudSettings.getTextColor(context),
                    x < 0f ? 24f : x,
                    y < 0f ? 80f : y);
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "Could not synchronize Armor HUD settings", error);
        }
    }

    private static native boolean nativeSetEnabled(boolean enabled);
    private static native void nativeSetMenuSuspended(boolean suspended);
    private static native void nativeSetConfig(int visibleSlots, boolean showDurability,
            boolean showNumbers, boolean horizontal, int sizeDp, float layoutScale,
            int opacity, int textColor, float x, float y);
}
