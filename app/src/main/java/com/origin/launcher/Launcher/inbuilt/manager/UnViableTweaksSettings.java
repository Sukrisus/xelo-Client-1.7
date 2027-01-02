package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.os.Bundle;

import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.UnViableTweaksMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

import org.json.JSONObject;

import java.util.Set;

/** Persisted OpenGL visual settings shared by the launcher and game process. */
public final class UnViableTweaksSettings {
    private static final String PREFS = "unviable_tweaks_settings";
    private static final String OUTLINE_RGB = "outline_rgb";
    private static final String OUTLINE_COLOR = "outline_color";
    private static final String NAMETAG_RGB = "nametag_rgb";
    private static final String NAMETAG_COLOR = "nametag_color";
    private static final String HIT_COLOR = "hit_color";
    private static final String HIT_RGB = "hit_rgb";
    private static final String HIT_OPACITY = "hit_opacity";
    private static final String FOG_COLOR = "fog_color";
    private static final String FOG_RGB = "fog_rgb";
    private static final String SHADOW_COLOR = "shadow_color";
    private static final String LEGACY_MIGRATED = "legacy_config_migrated";
    private static final String LEGACY_CONFIG_GROUP = "unviable_tweaks";

    private UnViableTweaksSettings() {}

    private static SharedPreferences prefs(Context context) {
        return context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private static int defaultOutlineColor() {
        return Color.parseColor("#FF0000FF");
    }

    private static int defaultNametagColor() {
        return Color.parseColor("#FFFFFFFF");
    }

    private static int defaultHitColor() {
        return Color.parseColor("#FFFF0000");
    }

    private static int defaultFogColor() {
        return Color.WHITE;
    }

    private static int defaultShadowColor() {
        return Color.parseColor("#4DFF0000");
    }

    private static Boolean booleanValue(Object value) {
        if (value instanceof Boolean) return (Boolean) value;
        if (value != null) {
            String text = value.toString();
            if ("true".equalsIgnoreCase(text)) return true;
            if ("false".equalsIgnoreCase(text)) return false;
        }
        return null;
    }

    private static Integer intValue(Object value) {
        if (value instanceof Number) return ((Number) value).intValue();
        if (value != null) {
            try {
                return Integer.parseInt(value.toString());
            } catch (NumberFormatException ignored) {}
        }
        return null;
    }

    private static Integer colorValue(Object value) {
        Integer color = intValue(value);
        if (color != null) return color;
        if (value != null) {
            try {
                return Color.parseColor(value.toString());
            } catch (RuntimeException ignored) {}
        }
        return null;
    }

    /** Reads the new per-module value, then the old shared group as a fallback. */
    private static Object configuredValue(String modId, String key) {
        Object value = ModConfigStore.getSetting(modId, key, null);
        if (value == null) value = ModConfigStore.getSetting(LEGACY_CONFIG_GROUP, key, null);
        return value;
    }

    private static boolean getBoolean(Context context, String modId, String key,
                                      String preferenceKey, boolean fallback) {
        Boolean configured = booleanValue(configuredValue(modId, key));
        if (configured != null) return configured;
        try {
            return prefs(context).getBoolean(preferenceKey, fallback);
        } catch (ClassCastException error) {
            return fallback;
        }
    }

    private static int getInt(Context context, String modId, String key,
                              String preferenceKey, int fallback) {
        Integer configured = intValue(configuredValue(modId, key));
        if (configured != null) return configured;
        try {
            return prefs(context).getInt(preferenceKey, fallback);
        } catch (ClassCastException error) {
            return fallback;
        }
    }

    private static int getColor(Context context, String modId, String key,
                                String preferenceKey, int fallback) {
        Integer configured = colorValue(configuredValue(modId, key));
        if (configured != null) return configured;
        try {
            return prefs(context).getInt(preferenceKey, fallback);
        } catch (ClassCastException error) {
            return fallback;
        }
    }

    private static void putBoolean(Context context, String modId, String key,
                                   String preferenceKey, boolean value) {
        prefs(context).edit().putBoolean(preferenceKey, value).commit();
        ModConfigStore.putSetting(modId, key, value);
    }

    private static void putColor(Context context, String modId, String key,
                                 String preferenceKey, int value) {
        prefs(context).edit().putInt(preferenceKey, value).commit();
        ModConfigStore.putSetting(modId, key, value);
    }

    public static boolean isOutlineRgbEnabled(Context context) {
        return getBoolean(context, ModIds.BLOCK_OUTLINE, OUTLINE_RGB, OUTLINE_RGB, false);
    }

    public static void setOutlineRgbEnabled(Context context, boolean enabled) {
        putBoolean(context, ModIds.BLOCK_OUTLINE, OUTLINE_RGB, OUTLINE_RGB, enabled);
        sync(context);
    }

    public static int getOutlineColor(Context context) {
        return getColor(context, ModIds.BLOCK_OUTLINE, OUTLINE_COLOR, OUTLINE_COLOR,
                defaultOutlineColor());
    }

    public static void setOutlineColor(Context context, int color) {
        putColor(context, ModIds.BLOCK_OUTLINE, OUTLINE_COLOR, OUTLINE_COLOR, color);
        sync(context);
    }

    public static boolean isNametagRgbEnabled(Context context) {
        return getBoolean(context, ModIds.NAMETAG_COLOR, NAMETAG_RGB, NAMETAG_RGB, false);
    }

    public static void setNametagRgbEnabled(Context context, boolean enabled) {
        putBoolean(context, ModIds.NAMETAG_COLOR, NAMETAG_RGB, NAMETAG_RGB, enabled);
        sync(context);
    }

    public static int getNametagColor(Context context) {
        return getColor(context, ModIds.NAMETAG_COLOR, NAMETAG_COLOR, NAMETAG_COLOR,
                defaultNametagColor());
    }

    public static void setNametagColor(Context context, int color) {
        putColor(context, ModIds.NAMETAG_COLOR, NAMETAG_COLOR, NAMETAG_COLOR, color);
        sync(context);
    }

    public static int getHitColor(Context context) {
        return getColor(context, ModIds.HIT_COLOR, HIT_COLOR, HIT_COLOR, defaultHitColor());
    }

    public static void setHitColor(Context context, int color) {
        putColor(context, ModIds.HIT_COLOR, HIT_COLOR, HIT_COLOR, color);
        sync(context);
    }

    public static boolean isHitRgbEnabled(Context context) {
        return getBoolean(context, ModIds.HIT_COLOR, HIT_RGB, HIT_RGB, false);
    }

    public static void setHitRgbEnabled(Context context, boolean enabled) {
        putBoolean(context, ModIds.HIT_COLOR, HIT_RGB, HIT_RGB, enabled);
        sync(context);
    }

    public static int getHitOpacity(Context context) {
        return Math.max(0, Math.min(100, getInt(context, ModIds.HIT_COLOR,
                HIT_OPACITY, HIT_OPACITY, 100)));
    }

    public static void setHitOpacity(Context context, int opacity) {
        int clamped = Math.max(0, Math.min(100, opacity));
        prefs(context).edit().putInt(HIT_OPACITY, clamped).commit();
        ModConfigStore.putSetting(ModIds.HIT_COLOR, HIT_OPACITY, clamped);
        sync(context);
    }

    public static int getFogColor(Context context) {
        return getColor(context, ModIds.FOG_COLOR, FOG_COLOR, FOG_COLOR, defaultFogColor());
    }

    public static void setFogColor(Context context, int color) {
        putColor(context, ModIds.FOG_COLOR, FOG_COLOR, FOG_COLOR, color);
        sync(context);
    }

    public static boolean isFogRgbEnabled(Context context) {
        return getBoolean(context, ModIds.FOG_COLOR, FOG_RGB, FOG_RGB, false);
    }

    public static void setFogRgbEnabled(Context context, boolean enabled) {
        putBoolean(context, ModIds.FOG_COLOR, FOG_RGB, FOG_RGB, enabled);
        sync(context);
    }

    public static int getShadowColor(Context context) {
        return getColor(context, ModIds.SHADOW_COLOR_OVERRIDE, SHADOW_COLOR, SHADOW_COLOR,
                defaultShadowColor());
    }

    public static void setShadowColor(Context context, int color) {
        putColor(context, ModIds.SHADOW_COLOR_OVERRIDE, SHADOW_COLOR, SHADOW_COLOR, color);
        sync(context);
    }

    public static void reset(Context context) {
        prefs(context).edit().clear().commit();
        resetModule(ModIds.BLOCK_OUTLINE, OUTLINE_RGB, OUTLINE_COLOR);
        resetModule(ModIds.NAMETAG_COLOR, NAMETAG_RGB, NAMETAG_COLOR);
        resetModule(ModIds.HIT_COLOR, HIT_COLOR, HIT_RGB, HIT_OPACITY);
        resetModule(ModIds.FOG_COLOR, FOG_COLOR, FOG_RGB);
        resetModule(ModIds.SHADOW_COLOR_OVERRIDE, SHADOW_COLOR);
        sync(context);
    }

    private static void resetModule(String modId, String... keys) {
        for (String key : keys) {
            ModConfigStore.removeSetting(modId, key);
            // Also remove the old fallback so reset cannot resurrect a value.
            ModConfigStore.removeSetting(LEGACY_CONFIG_GROUP, key);
        }
    }

    /** Primitive values only, so this bundle is safe to send between processes. */
    public static Bundle createSyncBundle(Context context) {
        Bundle values = new Bundle();
        values.putBoolean("outline_rgb", isOutlineRgbEnabled(context));
        values.putInt("outline_color", getOutlineColor(context));
        values.putBoolean("nametag_rgb", isNametagRgbEnabled(context));
        values.putInt("nametag_color", getNametagColor(context));
        values.putInt("hit_color", getHitColor(context));
        values.putBoolean("hit_rgb", isHitRgbEnabled(context));
        values.putInt("hit_opacity", getHitOpacity(context));
        values.putInt("fog_color", getFogColor(context));
        values.putBoolean("fog_rgb", isFogRgbEnabled(context));
        values.putInt("shadow_color", getShadowColor(context));
        return values;
    }

    /** Applies a snapshot received by the game process without broadcasting it again. */
    public static void applySyncedSettings(Context context, Bundle values) {
        if (context == null || values == null) return;
        try {
            SharedPreferences.Editor editor = prefs(context).edit();
            if (values.containsKey("outline_rgb")) {
                editor.putBoolean(OUTLINE_RGB, values.getBoolean("outline_rgb"));
                ModConfigStore.putSetting(ModIds.BLOCK_OUTLINE, OUTLINE_RGB,
                        values.getBoolean("outline_rgb"));
            }
            if (values.containsKey("outline_color")) {
                editor.putInt(OUTLINE_COLOR, values.getInt("outline_color"));
                ModConfigStore.putSetting(ModIds.BLOCK_OUTLINE, OUTLINE_COLOR,
                        values.getInt("outline_color"));
            }
            if (values.containsKey("nametag_rgb")) {
                editor.putBoolean(NAMETAG_RGB, values.getBoolean("nametag_rgb"));
                ModConfigStore.putSetting(ModIds.NAMETAG_COLOR, NAMETAG_RGB,
                        values.getBoolean("nametag_rgb"));
            }
            if (values.containsKey("nametag_color")) {
                editor.putInt(NAMETAG_COLOR, values.getInt("nametag_color"));
                ModConfigStore.putSetting(ModIds.NAMETAG_COLOR, NAMETAG_COLOR,
                        values.getInt("nametag_color"));
            }
            if (values.containsKey("hit_color")) {
                editor.putInt(HIT_COLOR, values.getInt("hit_color"));
                ModConfigStore.putSetting(ModIds.HIT_COLOR, HIT_COLOR,
                        values.getInt("hit_color"));
            }
            if (values.containsKey("hit_rgb")) {
                editor.putBoolean(HIT_RGB, values.getBoolean("hit_rgb"));
                ModConfigStore.putSetting(ModIds.HIT_COLOR, HIT_RGB,
                        values.getBoolean("hit_rgb"));
            }
            if (values.containsKey("hit_opacity")) {
                int opacity = Math.max(0, Math.min(100, values.getInt("hit_opacity")));
                editor.putInt(HIT_OPACITY, opacity);
                ModConfigStore.putSetting(ModIds.HIT_COLOR, HIT_OPACITY, opacity);
            }
            if (values.containsKey("fog_color")) {
                editor.putInt(FOG_COLOR, values.getInt("fog_color"));
                ModConfigStore.putSetting(ModIds.FOG_COLOR, FOG_COLOR,
                        values.getInt("fog_color"));
            }
            if (values.containsKey("fog_rgb")) {
                editor.putBoolean(FOG_RGB, values.getBoolean("fog_rgb"));
                ModConfigStore.putSetting(ModIds.FOG_COLOR, FOG_RGB,
                        values.getBoolean("fog_rgb"));
            }
            if (values.containsKey("shadow_color")) {
                editor.putInt(SHADOW_COLOR, values.getInt("shadow_color"));
                ModConfigStore.putSetting(ModIds.SHADOW_COLOR_OVERRIDE, SHADOW_COLOR,
                        values.getInt("shadow_color"));
            }
            editor.commit();
            UnViableTweaksMod.syncSettings(context);
        } catch (RuntimeException ignored) {
            // Ignore malformed or incompatible broadcast payloads.
        }
    }

    /** Broadcasts a settings change so a separate game process applies it. */
    public static void sync(Context context) {
        UnViableTweaksMod.syncSettings(context);
        ModStateSync.sendUnViableTweaksSettings(context);
    }

    /**
     * Imports old root/group values once. Existing per-module JSON values win;
     * preferences are used only when no shared-file value exists.
     */
    static boolean migrateLegacy(Context context, SharedPreferences preferences, Set<String> addedMods) {
        SharedPreferences settings = prefs(context);
        if (preferences.getBoolean(LEGACY_MIGRATED, false)) return false;
        if (!ModConfigStore.getFile().exists()) {
            boolean changed = exportPreferences(settings);
            preferences.edit().putBoolean(LEGACY_MIGRATED, true).apply();
            return changed;
        }

        final JSONObject config = ModConfigStore.read();
        if (config == null) return false;
        boolean changed = false;
        changed |= migrateMod(config, addedMods, "particles_disabler", ModIds.NO_PARTICLES);
        changed |= migrateMod(config, addedMods, "no_flipbook_animations", ModIds.NO_FLIPBOOK);
        changed |= migrateMod(config, addedMods, "no_shadows", ModIds.NO_SHADOWS);
        changed |= migrateMod(config, addedMods, "no_weather", ModIds.NO_WEATHER);
        changed |= migrateMod(config, addedMods, "no_stars", ModIds.NO_STARS);
        changed |= migrateMod(config, addedMods, "no_sunmoon", ModIds.NO_SUN_MOON);
        changed |= migrateMod(config, addedMods, "nametag_enabled", ModIds.NAMETAG_COLOR);
        changed |= migrateMod(config, addedMods, "shadow_override_color",
                ModIds.SHADOW_COLOR_OVERRIDE);
        changed |= migrateMod(config, addedMods, ModIds.BLOCK_OUTLINE, ModIds.BLOCK_OUTLINE);
        changed |= migrateWhiteOutlineColor(config, settings);

        changed |= migrateRootBoolean(config, "outline_rgb", ModIds.BLOCK_OUTLINE,
                OUTLINE_RGB, settings, OUTLINE_RGB);
        changed |= migrateRootBoolean(config, "nametag_rgb", ModIds.NAMETAG_COLOR,
                NAMETAG_RGB, settings, NAMETAG_RGB);
        changed |= migrateRootColor(config, "outline_color", ModIds.BLOCK_OUTLINE,
                OUTLINE_COLOR, settings, OUTLINE_COLOR);
        changed |= migrateRootColor(config, "nametag_color", ModIds.NAMETAG_COLOR,
                NAMETAG_COLOR, settings, NAMETAG_COLOR);
        changed |= migrateRootColor(config, "shadow_color", ModIds.SHADOW_COLOR_OVERRIDE,
                SHADOW_COLOR, settings, SHADOW_COLOR);

        // Values written by the intermediate shared-group implementation are
        // migrated too, without replacing a newer per-module value.
        changed |= migrateGroupValue(config, OUTLINE_RGB, ModIds.BLOCK_OUTLINE,
                OUTLINE_RGB, settings, OUTLINE_RGB, false);
        changed |= migrateGroupValue(config, OUTLINE_COLOR, ModIds.BLOCK_OUTLINE,
                OUTLINE_COLOR, settings, OUTLINE_COLOR, true);
        changed |= migrateGroupValue(config, NAMETAG_RGB, ModIds.NAMETAG_COLOR,
                NAMETAG_RGB, settings, NAMETAG_RGB, false);
        changed |= migrateGroupValue(config, NAMETAG_COLOR, ModIds.NAMETAG_COLOR,
                NAMETAG_COLOR, settings, NAMETAG_COLOR, true);
        changed |= migrateGroupValue(config, HIT_COLOR, ModIds.HIT_COLOR,
                HIT_COLOR, settings, HIT_COLOR, true);
        changed |= migrateGroupValue(config, HIT_RGB, ModIds.HIT_COLOR,
                HIT_RGB, settings, HIT_RGB, false);
        changed |= migrateGroupIntValue(config, HIT_OPACITY, ModIds.HIT_COLOR,
                HIT_OPACITY, settings, HIT_OPACITY);
        changed |= migrateGroupValue(config, FOG_COLOR, ModIds.FOG_COLOR,
                FOG_COLOR, settings, FOG_COLOR, true);
        changed |= migrateGroupValue(config, FOG_RGB, ModIds.FOG_COLOR,
                FOG_RGB, settings, FOG_RGB, false);
        changed |= migrateGroupValue(config, SHADOW_COLOR, ModIds.SHADOW_COLOR_OVERRIDE,
                SHADOW_COLOR, settings, SHADOW_COLOR, true);

        changed |= exportPreferences(settings);
        preferences.edit().putBoolean(LEGACY_MIGRATED, true).apply();
        return changed;
    }

    private static boolean migrateMod(JSONObject config, Set<String> addedMods,
                                      String oldKey, String newId) {
        if (!config.has(oldKey)) return false;
        // Do not let an old alias overwrite an explicit canonical selection.
        if (!oldKey.equals(newId) && config.has(newId)) return false;
        Boolean enabled = booleanValue(config.opt(oldKey));
        if (enabled == null) return false;
        boolean changed = enabled != addedMods.contains(newId);
        if (enabled) addedMods.add(newId);
        else addedMods.remove(newId);
        return changed;
    }

    private static boolean migrateWhiteOutlineColor(JSONObject config,
                                                     SharedPreferences settings) {
        if (!config.has(ModIds.BLOCK_OUTLINE)) return false;
        Boolean enabled = booleanValue(config.opt(ModIds.BLOCK_OUTLINE));
        if (enabled == null || !enabled) return false;
        // The old white-outline switch used white as its color. Do not replace
        // an explicitly saved color from preferences or either JSON location.
        if (config.has("outline_color")
                || ModConfigStore.getSettings(ModIds.BLOCK_OUTLINE).has(OUTLINE_COLOR)
                || ModConfigStore.getSettings(LEGACY_CONFIG_GROUP).has(OUTLINE_COLOR)
                || settings.contains(OUTLINE_COLOR)) return false;
        settings.edit().putInt(OUTLINE_COLOR, Color.WHITE).apply();
        return ModConfigStore.putSetting(ModIds.BLOCK_OUTLINE, OUTLINE_COLOR, Color.WHITE);
    }

    private static boolean migrateRootBoolean(JSONObject config, String oldKey, String modId,
                                              String newKey, SharedPreferences settings,
                                              String preferenceKey) {
        if (!config.has(oldKey)) return false;
        Boolean value = booleanValue(config.opt(oldKey));
        if (value == null) return false;
        return migrateValue(modId, newKey, value, settings, preferenceKey, false);
    }

    private static boolean migrateRootColor(JSONObject config, String oldKey, String modId,
                                            String newKey, SharedPreferences settings,
                                            String preferenceKey) {
        if (!config.has(oldKey)) return false;
        Integer value = colorValue(config.opt(oldKey));
        if (value == null) return false;
        return migrateValue(modId, newKey, value, settings, preferenceKey, true);
    }

    private static boolean migrateGroupValue(JSONObject config, String oldKey, String modId,
                                             String newKey, SharedPreferences settings,
                                             String preferenceKey, boolean color) {
        JSONObject settingsObject = config.optJSONObject("settings");
        JSONObject group = settingsObject == null ? null : settingsObject.optJSONObject(LEGACY_CONFIG_GROUP);
        if (group == null || !group.has(oldKey)) return false;
        Object raw = group.opt(oldKey);
        if (color) {
            Integer value = colorValue(raw);
            if (value == null) return false;
            return migrateValue(modId, newKey, value, settings, preferenceKey, true);
        }
        Boolean value = booleanValue(raw);
        if (value == null) return false;
        return migrateValue(modId, newKey, value, settings, preferenceKey, false);
    }

    private static boolean migrateGroupIntValue(JSONObject config, String oldKey, String modId,
                                                String newKey, SharedPreferences settings,
                                                String preferenceKey) {
        JSONObject settingsObject = config.optJSONObject("settings");
        JSONObject group = settingsObject == null ? null : settingsObject.optJSONObject(LEGACY_CONFIG_GROUP);
        if (group == null || !group.has(oldKey)) return false;
        Integer value = intValue(group.opt(oldKey));
        if (value == null) return false;
        int clamped = Math.max(0, Math.min(100, value));
        return migrateValue(modId, newKey, clamped, settings, preferenceKey, false);
    }

    private static boolean migrateValue(String modId, String key, Object value,
                                        SharedPreferences settings, String preferenceKey,
                                        boolean color) {
        if (ModConfigStore.getSettings(modId).has(key)) {
            // Mirror the authoritative JSON value into the old preference too.
            if (color) {
                Integer current = ModConfigStore.getIntSetting(modId, key, null);
                if (current != null) settings.edit().putInt(preferenceKey, current).apply();
            } else if (value instanceof Boolean) {
                Boolean current = ModConfigStore.getBooleanSetting(modId, key, null);
                if (current != null) settings.edit().putBoolean(preferenceKey, current).apply();
            } else {
                Integer current = ModConfigStore.getIntSetting(modId, key, null);
                if (current != null) settings.edit().putInt(preferenceKey, current).apply();
            }
            return false;
        }
        if (value instanceof Boolean) settings.edit().putBoolean(preferenceKey, (Boolean) value).apply();
        else settings.edit().putInt(preferenceKey, ((Number) value).intValue()).apply();
        return ModConfigStore.putSetting(modId, key, value);
    }

    /** Exports only preferences which have no corresponding JSON value. */
    private static boolean exportPreferences(SharedPreferences settings) {
        boolean changed = false;
        changed |= exportBoolean(settings, ModIds.BLOCK_OUTLINE, OUTLINE_RGB, OUTLINE_RGB);
        changed |= exportInt(settings, ModIds.BLOCK_OUTLINE, OUTLINE_COLOR, OUTLINE_COLOR);
        changed |= exportBoolean(settings, ModIds.NAMETAG_COLOR, NAMETAG_RGB, NAMETAG_RGB);
        changed |= exportInt(settings, ModIds.NAMETAG_COLOR, NAMETAG_COLOR, NAMETAG_COLOR);
        changed |= exportInt(settings, ModIds.HIT_COLOR, HIT_COLOR, HIT_COLOR);
        changed |= exportBoolean(settings, ModIds.HIT_COLOR, HIT_RGB, HIT_RGB);
        changed |= exportInt(settings, ModIds.HIT_COLOR, HIT_OPACITY, HIT_OPACITY);
        changed |= exportInt(settings, ModIds.FOG_COLOR, FOG_COLOR, FOG_COLOR);
        changed |= exportBoolean(settings, ModIds.FOG_COLOR, FOG_RGB, FOG_RGB);
        changed |= exportInt(settings, ModIds.SHADOW_COLOR_OVERRIDE, SHADOW_COLOR, SHADOW_COLOR);
        return changed;
    }

    private static boolean exportBoolean(SharedPreferences settings, String modId,
                                         String key, String preferenceKey) {
        if (!settings.contains(preferenceKey)
                || ModConfigStore.getSettings(modId).has(key)) return false;
        try {
            return ModConfigStore.putSetting(modId, key, settings.getBoolean(preferenceKey, false));
        } catch (ClassCastException ignored) {
            return false;
        }
    }

    private static boolean exportInt(SharedPreferences settings, String modId,
                                     String key, String preferenceKey) {
        if (!settings.contains(preferenceKey)
                || ModConfigStore.getSettings(modId).has(key)) return false;
        try {
            return ModConfigStore.putSetting(modId, key, settings.getInt(preferenceKey, 0));
        } catch (ClassCastException ignored) {
            return false;
        }
    }
}
