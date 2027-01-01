package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.os.Bundle;

import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ArmorHudMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

import java.util.Locale;

/** Persisted settings shared by the customize editor and the native game renderer. */
public final class ArmorHudSettings {
    public static final int HELMET = 1;
    public static final int CHESTPLATE = 1 << 1;
    public static final int LEGGINGS = 1 << 2;
    public static final int BOOTS = 1 << 3;
    public static final int OFFHAND = 1 << 4;
    public static final int MAINHAND = 1 << 5;
    public static final int ALL_SLOTS = HELMET | CHESTPLATE | LEGGINGS | BOOTS | OFFHAND | MAINHAND;

    public static final int MIN_SIZE_DP = 4;
    public static final int MAX_SIZE_DP = 100;
    public static final int DEFAULT_SIZE_DP = 40;
    /** Shared by the native renderer and the customize preview. */
    public static final float ITEM_SIZE_SCALE = 0.55f;

    /** Android density used by both the preview and the native HUD layout. */
    public static float getLayoutScale(Context context) {
        return context.getResources().getDisplayMetrics().density;
    }

    private static final String PREFS = "armor_hud_settings";
    private static final String VISIBLE_SLOTS = "visible_slots";
    private static final String DURABILITY = "durability";
    private static final String NUMBERS = "durability_numbers";
    private static final String HORIZONTAL = "horizontal";
    private static final String TEXT_COLOR = "text_color";
    private static final String POSITION_X = "position_x";
    private static final String POSITION_Y = "position_y";

    private ArmorHudSettings() {}

    private static SharedPreferences prefs(Context context) {
        return context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private static int clamp(int value, int min, int max) {
        return Math.max(min, Math.min(max, value));
    }

    public static int getVisibleSlots(Context context) {
        Integer configured = ModConfigStore.getIntSetting(ModIds.ARMOR_HUD, "visible_slots", null);
        if (configured != null) return configured & ALL_SLOTS;
        return prefs(context).getInt(VISIBLE_SLOTS, ALL_SLOTS) & ALL_SLOTS;
    }

    public static void setVisibleSlots(Context context, int slots) {
        prefs(context).edit().putInt(VISIBLE_SLOTS, slots & ALL_SLOTS).commit();
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "visible_slots", slots & ALL_SLOTS);
        ArmorHudMod.syncSettings(context);
    }

    public static boolean isSlotVisible(Context context, int slot) {
        return (getVisibleSlots(context) & slot) != 0;
    }

    public static boolean isDurabilityEnabled(Context context) {
        Boolean configured = ModConfigStore.getBooleanSetting(
                ModIds.ARMOR_HUD, "durability", null);
        return configured != null ? configured : prefs(context).getBoolean(DURABILITY, true);
    }

    public static void setDurabilityEnabled(Context context, boolean enabled) {
        prefs(context).edit().putBoolean(DURABILITY, enabled).commit();
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "durability", enabled);
        ArmorHudMod.syncSettings(context);
    }

    public static boolean areDurabilityNumbersEnabled(Context context) {
        Boolean configured = ModConfigStore.getBooleanSetting(
                ModIds.ARMOR_HUD, "durability_numbers", null);
        return configured != null ? configured : prefs(context).getBoolean(NUMBERS, true);
    }

    public static void setDurabilityNumbersEnabled(Context context, boolean enabled) {
        prefs(context).edit().putBoolean(NUMBERS, enabled).commit();
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "durability_numbers", enabled);
        ArmorHudMod.syncSettings(context);
    }

    public static boolean isHorizontal(Context context) {
        Boolean configured = ModConfigStore.getBooleanSetting(
                ModIds.ARMOR_HUD, "horizontal", null);
        return configured != null ? configured : prefs(context).getBoolean(HORIZONTAL, true);
    }

    public static void setHorizontal(Context context, boolean horizontal) {
        prefs(context).edit().putBoolean(HORIZONTAL, horizontal).commit();
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "horizontal", horizontal);
        ArmorHudMod.syncSettings(context);
    }

    public static int clampSizeDp(int sizeDp) {
        return clamp(sizeDp, MIN_SIZE_DP, MAX_SIZE_DP);
    }

    public static int getSizeDp(Context context) {
        return clampSizeDp(InbuiltModManager.getInstance(context)
                .getOverlayButtonSize(ModIds.ARMOR_HUD, DEFAULT_SIZE_DP));
    }

    public static void setSizeDp(Context context, int sizeDp) {
        InbuiltModManager.getInstance(context)
                .setOverlayButtonSize(ModIds.ARMOR_HUD, clampSizeDp(sizeDp), true);
        ArmorHudMod.syncSettings(context);
    }

    public static int getOpacity(Context context) {
        return clamp(InbuiltModManager.getInstance(context)
                .getOverlayButtonOpacity(ModIds.ARMOR_HUD, 100), 20, 100);
    }

    public static void setOpacity(Context context, int opacity) {
        InbuiltModManager.getInstance(context)
                .setOverlayButtonOpacity(ModIds.ARMOR_HUD, clamp(opacity, 20, 100), true);
        ArmorHudMod.syncSettings(context);
    }

    public static int getTextColor(Context context) {
        String configured = ModConfigStore.getStringSetting(
                ModIds.ARMOR_HUD, "text_color", null);
        try {
            return Color.parseColor(configured != null
                    ? configured : prefs(context).getString(TEXT_COLOR, "#FFFFFFFF"));
        } catch (RuntimeException error) {
            return Color.WHITE;
        }
    }

    public static void setTextColor(Context context, int color) {
        String value = String.format(Locale.US, "#%08X", color);
        prefs(context).edit().putString(TEXT_COLOR, value).commit();
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "text_color", value);
        ArmorHudMod.syncSettings(context);
    }

    public static float getPositionX(Context context) {
        Float configured = ModConfigStore.getFloatSetting(
                ModIds.ARMOR_HUD, "position_x", null);
        return configured != null ? configured : prefs(context).getFloat(POSITION_X, -1f);
    }

    public static float getPositionY(Context context) {
        Float configured = ModConfigStore.getFloatSetting(
                ModIds.ARMOR_HUD, "position_y", null);
        return configured != null ? configured : prefs(context).getFloat(POSITION_Y, -1f);
    }

    public static void setPosition(Context context, float x, float y) {
        if (Float.isNaN(x) || Float.isInfinite(x) || Float.isNaN(y) || Float.isInfinite(y)) return;
        prefs(context).edit().putFloat(POSITION_X, x).putFloat(POSITION_Y, y).commit();
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "position_x", x);
        ModConfigStore.putSetting(ModIds.ARMOR_HUD, "position_y", y);
        ArmorHudMod.syncSettings(context);
    }

    public static void reset(Context context) {
        prefs(context).edit().clear().commit();
        ModConfigStore.clearSettings(ModIds.ARMOR_HUD);
        InbuiltModManager manager = InbuiltModManager.getInstance(context);
        manager.setOverlayButtonSize(ModIds.ARMOR_HUD, DEFAULT_SIZE_DP, true);
        manager.setOverlayButtonOpacity(ModIds.ARMOR_HUD, 100, true);
        sync(context);
    }

    /** Primitive values only, so the bundle is safe to send between processes. */
    public static Bundle createSyncBundle(Context context) {
        Bundle values = new Bundle();
        values.putInt("visible_slots", getVisibleSlots(context));
        values.putBoolean("durability", isDurabilityEnabled(context));
        values.putBoolean("durability_numbers", areDurabilityNumbersEnabled(context));
        values.putBoolean("horizontal", isHorizontal(context));
        values.putInt("size_dp", getSizeDp(context));
        values.putInt("opacity", getOpacity(context));
        values.putInt("text_color", getTextColor(context));
        values.putFloat("position_x", getPositionX(context));
        values.putFloat("position_y", getPositionY(context));
        return values;
    }

    /** Applies a snapshot received by the game process without broadcasting it again. */
    public static void applySyncedSettings(Context context, Bundle values) {
        if (context == null || values == null) return;
        try {
            SharedPreferences.Editor editor = prefs(context).edit();
            if (values.containsKey("visible_slots")) {
                editor.putInt(VISIBLE_SLOTS, values.getInt("visible_slots") & ALL_SLOTS);
            }
            if (values.containsKey("durability")) {
                editor.putBoolean(DURABILITY, values.getBoolean("durability"));
            }
            if (values.containsKey("durability_numbers")) {
                editor.putBoolean(NUMBERS, values.getBoolean("durability_numbers"));
            }
            if (values.containsKey("horizontal")) {
                editor.putBoolean(HORIZONTAL, values.getBoolean("horizontal"));
            }
            if (values.containsKey("text_color")) {
                editor.putString(TEXT_COLOR,
                        String.format(Locale.US, "#%08X", values.getInt("text_color")));
            }
            if (values.containsKey("position_x")) {
                editor.putFloat(POSITION_X, values.getFloat("position_x", -1f));
            }
            if (values.containsKey("position_y")) {
                editor.putFloat(POSITION_Y, values.getFloat("position_y", -1f));
            }
            editor.commit();

            // Keep the shared file authoritative when this snapshot arrives from
            // the launcher process, not only in this process's preferences.
            if (values.containsKey("visible_slots")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "visible_slots",
                        values.getInt("visible_slots") & ALL_SLOTS);
            }
            if (values.containsKey("durability")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "durability",
                        values.getBoolean("durability"));
            }
            if (values.containsKey("durability_numbers")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "durability_numbers",
                        values.getBoolean("durability_numbers"));
            }
            if (values.containsKey("horizontal")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "horizontal",
                        values.getBoolean("horizontal"));
            }
            if (values.containsKey("text_color")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "text_color",
                        String.format(Locale.US, "#%08X", values.getInt("text_color")));
            }
            if (values.containsKey("position_x")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "position_x",
                        values.getFloat("position_x", -1f));
            }
            if (values.containsKey("position_y")) {
                ModConfigStore.putSetting(ModIds.ARMOR_HUD, "position_y",
                        values.getFloat("position_y", -1f));
            }

            InbuiltModManager manager = InbuiltModManager.getInstance(context);
            if (values.containsKey("size_dp")) {
                manager.setOverlayButtonSize(ModIds.ARMOR_HUD,
                        clampSizeDp(values.getInt("size_dp")), true);
            }
            if (values.containsKey("opacity")) {
                manager.setOverlayButtonOpacity(ModIds.ARMOR_HUD,
                        clamp(values.getInt("opacity"), 20, 100), true);
            }
            ArmorHudMod.syncSettings(context);
        } catch (RuntimeException error) {
            // Ignore malformed or incompatible broadcast payloads.
        }
    }

    /** Broadcasts a settings change so a separate game process applies the same values. */
    public static void sync(Context context) {
        ArmorHudMod.syncSettings(context);
        ModStateSync.sendSettings(context, createSyncBundle(context));
    }
}
