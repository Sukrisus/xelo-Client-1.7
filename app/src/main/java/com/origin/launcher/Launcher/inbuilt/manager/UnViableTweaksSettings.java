package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.os.Bundle;

import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.UnViableTweaksMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.util.Set;

/** Persisted OpenGL visual settings shared by the launcher and game process. */
public final class UnViableTweaksSettings {
    private static final String PREFS = "unviable_tweaks_settings";
    private static final String OUTLINE_RGB = "outline_rgb";
    private static final String OUTLINE_COLOR = "outline_color";
    private static final String NAMETAG_RGB = "nametag_rgb";
    private static final String NAMETAG_COLOR = "nametag_color";
    private static final String SHADOW_COLOR = "shadow_color";
    private static final String LEGACY_MIGRATED = "legacy_config_migrated";
    private static final String LEGACY_CONFIG =
            "/storage/emulated/0/games/xelo_client/xelo_mods/config.json";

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

    private static int defaultShadowColor() {
        return Color.parseColor("#4DFF0000");
    }

    public static boolean isOutlineRgbEnabled(Context context) {
        return prefs(context).getBoolean(OUTLINE_RGB, false);
    }

    public static void setOutlineRgbEnabled(Context context, boolean enabled) {
        prefs(context).edit().putBoolean(OUTLINE_RGB, enabled).commit();
        sync(context);
    }

    public static int getOutlineColor(Context context) {
        return prefs(context).getInt(OUTLINE_COLOR, defaultOutlineColor());
    }

    public static void setOutlineColor(Context context, int color) {
        prefs(context).edit().putInt(OUTLINE_COLOR, color).commit();
        sync(context);
    }

    public static boolean isNametagRgbEnabled(Context context) {
        return prefs(context).getBoolean(NAMETAG_RGB, false);
    }

    public static void setNametagRgbEnabled(Context context, boolean enabled) {
        prefs(context).edit().putBoolean(NAMETAG_RGB, enabled).commit();
        sync(context);
    }

    public static int getNametagColor(Context context) {
        return prefs(context).getInt(NAMETAG_COLOR, defaultNametagColor());
    }

    public static void setNametagColor(Context context, int color) {
        prefs(context).edit().putInt(NAMETAG_COLOR, color).commit();
        sync(context);
    }

    public static int getShadowColor(Context context) {
        return prefs(context).getInt(SHADOW_COLOR, defaultShadowColor());
    }

    public static void setShadowColor(Context context, int color) {
        prefs(context).edit().putInt(SHADOW_COLOR, color).commit();
        sync(context);
    }

    public static void reset(Context context) {
        prefs(context).edit().clear().commit();
        sync(context);
    }

    /** Primitive values only, so this bundle is safe to send between processes. */
    public static Bundle createSyncBundle(Context context) {
        Bundle values = new Bundle();
        values.putBoolean("outline_rgb", isOutlineRgbEnabled(context));
        values.putInt("outline_color", getOutlineColor(context));
        values.putBoolean("nametag_rgb", isNametagRgbEnabled(context));
        values.putInt("nametag_color", getNametagColor(context));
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
            }
            if (values.containsKey("outline_color")) {
                editor.putInt(OUTLINE_COLOR, values.getInt("outline_color"));
            }
            if (values.containsKey("nametag_rgb")) {
                editor.putBoolean(NAMETAG_RGB, values.getBoolean("nametag_rgb"));
            }
            if (values.containsKey("nametag_color")) {
                editor.putInt(NAMETAG_COLOR, values.getInt("nametag_color"));
            }
            if (values.containsKey("shadow_color")) {
                editor.putInt(SHADOW_COLOR, values.getInt("shadow_color"));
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
     * Imports the old config-only switches once. The four old IDs are retained
     * as the new native mod IDs, while the other supplied switches are added.
     */
    static boolean migrateLegacy(Context context, SharedPreferences preferences, Set<String> addedMods) {
        SharedPreferences settings = prefs(context);
        if (preferences.getBoolean(LEGACY_MIGRATED, false)) return false;
        File file = new File(LEGACY_CONFIG);
        if (!file.exists()) {
            preferences.edit().putBoolean(LEGACY_MIGRATED, true).apply();
            return false;
        }

        final JSONObject config;
        try (BufferedReader reader = new BufferedReader(new FileReader(file))) {
            StringBuilder content = new StringBuilder();
            String line;
            while ((line = reader.readLine()) != null) content.append(line);
            config = new JSONObject(content.toString());
        } catch (IOException | JSONException error) {
            return false;
        }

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

        if (config.has("white_block_outline")) {
            boolean enabled = config.optBoolean("white_block_outline", false);
            if (enabled) addedMods.add(ModIds.BLOCK_OUTLINE);
            else addedMods.remove(ModIds.BLOCK_OUTLINE);
            // The old entry was specifically a white outline.
            if (enabled) settings.edit().putInt(OUTLINE_COLOR, Color.WHITE).apply();
            changed = true;
        }

        changed |= migrateBoolean(settings, config, "outline_rgb", OUTLINE_RGB);
        changed |= migrateBoolean(settings, config, "nametag_rgb", NAMETAG_RGB);
        changed |= migrateColor(settings, config, "outline_color", OUTLINE_COLOR,
                defaultOutlineColor());
        changed |= migrateColor(settings, config, "nametag_color", NAMETAG_COLOR,
                defaultNametagColor());
        changed |= migrateColor(settings, config, "shadow_color", SHADOW_COLOR,
                defaultShadowColor());

        preferences.edit().putBoolean(LEGACY_MIGRATED, true).apply();
        return changed;
    }

    private static boolean migrateMod(JSONObject config, Set<String> addedMods,
            String oldKey, String newId) {
        if (!config.has(oldKey)) return false;
        if (config.optBoolean(oldKey, false)) addedMods.add(newId);
        else addedMods.remove(newId);
        return true;
    }

    private static boolean migrateBoolean(SharedPreferences preferences, JSONObject config,
            String oldKey, String newKey) {
        if (!config.has(oldKey)) return false;
        preferences.edit().putBoolean(newKey, config.optBoolean(oldKey, false)).apply();
        return true;
    }

    private static boolean migrateColor(SharedPreferences preferences, JSONObject config,
            String oldKey, String newKey, int fallback) {
        if (!config.has(oldKey)) return false;
        int color = fallback;
        try {
            color = Color.parseColor(config.optString(oldKey, ""));
        } catch (RuntimeException ignored) {
            // Keep the supplied default for malformed legacy colors.
        }
        preferences.edit().putInt(newKey, color).apply();
        return true;
    }
}
