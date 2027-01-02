package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.Log;
import android.view.KeyEvent;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.model.InbuiltMod;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NameTagMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.MotionBlurMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ModMenuBlurMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FullbrightMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.DisableVSyncMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ForceCloseOreUiMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ForceGlobalRPMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.InGamePackSwitcherMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.UnViableTweaksMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NoFogMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FreeLookMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.HandednessMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.SkinLayersMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ViaMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NativeModRuntime;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ArmorHudMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FpsMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.DebugMenuMod;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;

import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

public class InbuiltModManager {
    private static final String TAG = "InbuiltModManager";
    private static final String PREFS_NAME = "inbuilt_mods_prefs";
    private static final String KEY_ADDED_MODS = "added_mods";
    private static final String KEY_AUTOSPRINT_KEY = "autosprint_key";
    private static final String KEY_OVERLAY_BUTTON_SIZE_PREFIX = "overlay_button_size_";
    private static final String KEY_OVERLAY_BUTTON_OPACITY_PREFIX = "overlay_button_opacity_";
    private static final String KEY_ZOOM_LEVEL = "zoom_level";
    private static final String KEY_MOTION_BLUR_AMOUNT = "motion_blur_amount";
    private static final String KEY_ZOOM_KEYBIND = "zoom_keybind";
    private static final String KEY_ZOOM_HOLD_MODE = "zoom_hold_mode";
    private static final String KEY_MOD_MENU_MIGRATED = "mod_menu_migrated";
    private static final String KEY_PACK_SWITCHER_DEFAULTED = "pack_switcher_defaulted";
    private static final String KEY_MOD_MENU_OPACITY = "mod_menu_opacity";
    private static final String KEY_MOD_MENU_PANEL_OPACITY = "mod_menu_panel_opacity";
    private static final String KEY_MOD_MENU_CARD_OPACITY = "mod_menu_card_opacity";
    private static final String KEY_MOD_MENU_TAB_OPACITY = "mod_menu_tab_opacity";
    private static final String KEY_MOD_MENU_BLUR_AMOUNT = "mod_menu_blur_amount";
    private static final String KEY_MOD_MENU_ENABLE_SOUND = "mod_menu_enable_sound";
    private static final String KEY_MOD_MENU_START_SOUND = "mod_menu_start_sound";
    private static final String KEY_MOD_MENU_NORMAL_SOUND = "mod_menu_normal_sound";
    private static final String KEY_MOD_MENU_SLIDE_IN_DURATION = "mod_menu_slide_in_duration";
    private static final String KEY_MOD_MENU_SLIDE_OUT_DURATION = "mod_menu_slide_out_duration";
    private static final int DEFAULT_OVERLAY_BUTTON_SIZE = 56;
    private static final int DEFAULT_OVERLAY_BUTTON_OPACITY = 100;
    private static final int DEFAULT_ZOOM_LEVEL = 100;
    private static final int DEFAULT_MOTION_BLUR_AMOUNT = 50;
    private static final int DEFAULT_MOD_MENU_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_PANEL_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_CARD_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_TAB_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_BLUR_AMOUNT = 50;
    private static final int DEFAULT_MOD_MENU_SLIDE_IN_DURATION = 220;
    private static final int DEFAULT_MOD_MENU_SLIDE_OUT_DURATION = 180;
    private static final int MIN_MOD_MENU_ANIMATION_DURATION = 80;
    private static final int MAX_MOD_MENU_ANIMATION_DURATION = 500;

    private static volatile InbuiltModManager instance;
    private final SharedPreferences prefs;
    private final Context appContext;
    private final Set<String> addedMods;
    private final Set<String> nativeRenderSelectionSnapshot = new HashSet<>();
    private boolean nativeRenderSuspended;

    private InbuiltModManager(Context context) {
        appContext = context;
        prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        addedMods = new HashSet<>(prefs.getStringSet(KEY_ADDED_MODS, new HashSet<>()));
        boolean hadPreferenceSelection = prefs.contains(KEY_ADDED_MODS);
        JSONObject initialConfig = ModConfigStore.read();
        boolean hadConfigModMenu = initialConfig != null && initialConfig.has(ModIds.MOD_MENU);
        boolean hadConfigPackSwitcher = initialConfig != null
                && initialConfig.has(ModIds.INGAME_PACK_SWITCHER);

        // JSON wins when it contains a value. Preferences are only a fallback
        // for installations which predate the shared file.
        importConfig();
        migratePackSwitcherDefault(hadConfigPackSwitcher);
        migrateModMenu(hadPreferenceSelection, hadConfigModMenu);
        UnViableTweaksSettings.migrateLegacy(appContext, prefs, addedMods);
        prefs.edit().putStringSet(KEY_ADDED_MODS, new HashSet<>(addedMods)).commit();
        exportConfig();
    }

    /** Replaces the in-memory selection after a complete config import. */
    public void syncImportedConfig() {
        addedMods.clear();
        importConfig();
        prefs.edit().putStringSet(KEY_ADDED_MODS, new HashSet<>(addedMods)).commit();
        ModStateSync.send(appContext, addedMods);
    }

    /** Imports values written by another launcher/game process or an older version. */
    public void reloadFromConfig() {
        importConfig();
    }

    private void importConfig() {
        JSONObject config = ModConfigStore.read();
        if (config == null) return;
        boolean selectionChanged = false;
        for (String modId : ModIds.allIds()) {
            if (!config.has(modId)) continue;
            Boolean enabled = booleanValue(config.opt(modId));
            // A malformed value is left untouched rather than turning a saved
            // module off because of a type error.
            if (enabled == null) continue;
            boolean changed = enabled != addedMods.contains(modId);
            if (enabled) addedMods.add(modId);
            else addedMods.remove(modId);
            selectionChanged |= changed;
        }

        JSONObject settings = config.optJSONObject("settings");
        SharedPreferences.Editor editor = prefs.edit();
        if (settings != null) {
            importInt(settings, ModIds.AUTO_SPRINT, "key_code", editor, KEY_AUTOSPRINT_KEY);
            importInt(settings, ModIds.ZOOM, "zoom_level", editor, KEY_ZOOM_LEVEL);
            importInt(settings, ModIds.ZOOM, "keybind", editor, KEY_ZOOM_KEYBIND);
            importBoolean(settings, ModIds.ZOOM, "hold_mode", editor, KEY_ZOOM_HOLD_MODE);
            importInt(settings, ModIds.MOTION_BLUR, "amount", editor, KEY_MOTION_BLUR_AMOUNT);
            importInt(settings, ModIds.MOD_MENU, "panel_opacity", editor, KEY_MOD_MENU_PANEL_OPACITY);
            importInt(settings, ModIds.MOD_MENU, "card_opacity", editor, KEY_MOD_MENU_CARD_OPACITY);
            importInt(settings, ModIds.MOD_MENU, "tab_opacity", editor, KEY_MOD_MENU_TAB_OPACITY);
            importInt(settings, ModIds.MOD_MENU, "blur_amount", editor, KEY_MOD_MENU_BLUR_AMOUNT);
            importBoolean(settings, ModIds.MOD_MENU, "enable_sound", editor, KEY_MOD_MENU_ENABLE_SOUND);
            importBoolean(settings, ModIds.MOD_MENU, "start_menu_sound", editor, KEY_MOD_MENU_START_SOUND);
            importBoolean(settings, ModIds.MOD_MENU, "normal_click_sound", editor, KEY_MOD_MENU_NORMAL_SOUND);
            importInt(settings, ModIds.MOD_MENU, "slide_in_duration", editor,
                    KEY_MOD_MENU_SLIDE_IN_DURATION);
            importInt(settings, ModIds.MOD_MENU, "slide_out_duration", editor,
                    KEY_MOD_MENU_SLIDE_OUT_DURATION);

            // button_opacity is shared by the customize screen and the overlay.
            // opacity was the old Mod Menu-specific name and is a fallback only.
            boolean hasButtonOpacity = hasInt(settings, ModIds.MOD_MENU, "button_opacity");
            importInt(settings, ModIds.MOD_MENU, "button_opacity", editor, KEY_MOD_MENU_OPACITY);
            importInt(settings, ModIds.MOD_MENU, "button_opacity", editor,
                    KEY_OVERLAY_BUTTON_OPACITY_PREFIX + ModIds.MOD_MENU);
            if (!hasButtonOpacity) {
                importInt(settings, ModIds.MOD_MENU, "opacity", editor, KEY_MOD_MENU_OPACITY);
                importInt(settings, ModIds.MOD_MENU, "opacity", editor,
                        KEY_OVERLAY_BUTTON_OPACITY_PREFIX + ModIds.MOD_MENU);
            }
            for (String modId : ModIds.allIds()) {
                importInt(settings, modId, "size_dp", editor, KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId);
                importInt(settings, modId, "button_opacity", editor,
                        KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId);
                importBoolean(settings, modId, "locked", editor, "lock_" + modId);
            }
        }
        if (selectionChanged) {
            editor.putStringSet(KEY_ADDED_MODS, new HashSet<>(addedMods));
        }
        editor.apply();
    }

    private void importInt(JSONObject settings, String modId, String key,
                           SharedPreferences.Editor editor, String preferenceKey) {
        JSONObject values = settings.optJSONObject(modId);
        if (values == null) return;
        Integer value = intValue(values.opt(key));
        if (value != null) editor.putInt(preferenceKey, value);
    }

    private boolean hasInt(JSONObject settings, String modId, String key) {
        JSONObject values = settings.optJSONObject(modId);
        return values != null && intValue(values.opt(key)) != null;
    }

    private void importBoolean(JSONObject settings, String modId, String key,
                               SharedPreferences.Editor editor, String preferenceKey) {
        JSONObject values = settings.optJSONObject(modId);
        if (values == null) return;
        Boolean value = booleanValue(values.opt(key));
        if (value != null) editor.putBoolean(preferenceKey, value);
    }

    private Integer intValue(Object value) {
        if (value instanceof Number) return ((Number) value).intValue();
        if (value != null) {
            try {
                return Integer.parseInt(value.toString());
            } catch (NumberFormatException ignored) {}
        }
        return null;
    }

    private Boolean booleanValue(Object value) {
        if (value instanceof Boolean) return (Boolean) value;
        if (value != null) {
            String text = value.toString();
            if ("true".equalsIgnoreCase(text)) return true;
            if ("false".equalsIgnoreCase(text)) return false;
        }
        return null;
    }

    /**
     * Fills values which exist only in the compatibility preferences. Existing
     * JSON values are never replaced during initialization or a screen reload.
     */
    private void exportConfig() {
        ModConfigStore.mutate(config -> {
            if (config.has("settings") && !(config.opt("settings") instanceof JSONObject)) return;
            for (String modId : ModIds.allIds()) {
                // Preferences are a fallback for missing legacy values only.
                // Never replace a selection which another process already wrote.
                if (!config.has(modId)) config.put(modId, addedMods.contains(modId));
            }
            JSONObject settings = config.optJSONObject("settings");
            if (settings == null) {
                settings = new JSONObject();
                config.put("settings", settings);
            }
            // Migrate an existing JSON value before considering preferences so
            // the file remains authoritative during the transition.
            migrateModMenuOpacity(settings);

            exportIntIfPresent(settings, ModIds.AUTO_SPRINT, "key_code", KEY_AUTOSPRINT_KEY);
            exportIntIfPresent(settings, ModIds.ZOOM, "zoom_level", KEY_ZOOM_LEVEL);
            exportIntIfPresent(settings, ModIds.ZOOM, "keybind", KEY_ZOOM_KEYBIND);
            exportBooleanIfPresent(settings, ModIds.ZOOM, "hold_mode", KEY_ZOOM_HOLD_MODE);
            exportIntIfPresent(settings, ModIds.MOTION_BLUR, "amount", KEY_MOTION_BLUR_AMOUNT);
            exportIntIfPresent(settings, ModIds.MOD_MENU, "panel_opacity", KEY_MOD_MENU_PANEL_OPACITY);
            exportIntIfPresent(settings, ModIds.MOD_MENU, "card_opacity", KEY_MOD_MENU_CARD_OPACITY);
            exportIntIfPresent(settings, ModIds.MOD_MENU, "tab_opacity", KEY_MOD_MENU_TAB_OPACITY);
            exportIntIfPresent(settings, ModIds.MOD_MENU, "blur_amount", KEY_MOD_MENU_BLUR_AMOUNT);
            exportBooleanIfPresent(settings, ModIds.MOD_MENU, "enable_sound", KEY_MOD_MENU_ENABLE_SOUND);
            exportBooleanIfPresent(settings, ModIds.MOD_MENU, "start_menu_sound", KEY_MOD_MENU_START_SOUND);
            exportBooleanIfPresent(settings, ModIds.MOD_MENU, "normal_click_sound", KEY_MOD_MENU_NORMAL_SOUND);
            exportIntIfPresent(settings, ModIds.MOD_MENU, "slide_in_duration",
                    KEY_MOD_MENU_SLIDE_IN_DURATION);
            exportIntIfPresent(settings, ModIds.MOD_MENU, "slide_out_duration",
                    KEY_MOD_MENU_SLIDE_OUT_DURATION);
            for (String modId : ModIds.allIds()) {
                exportIntIfPresent(settings, modId, "size_dp",
                        KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId);
                exportIntIfPresent(settings, modId, "button_opacity",
                        KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId);
                exportBooleanIfPresent(settings, modId, "locked", "lock_" + modId);
            }
            // The generic per-module preference is canonical; the old Mod Menu
            // preference is used only when no button value exists yet.
            exportIntIfPresent(settings, ModIds.MOD_MENU, "button_opacity", KEY_MOD_MENU_OPACITY);
            migrateModMenuOpacity(settings);
        });
    }

    private void exportIntIfPresent(JSONObject settings, String modId, String key,
                                    String preferenceKey) throws JSONException {
        Integer value = preferenceInt(preferenceKey);
        if (value != null) putConfigIntIfMissing(settings, modId, key, value);
    }

    private void exportBooleanIfPresent(JSONObject settings, String modId, String key,
                                        String preferenceKey) throws JSONException {
        if (!prefs.contains(preferenceKey)) return;
        try {
            putConfigBooleanIfMissing(settings, modId, key, prefs.getBoolean(preferenceKey, false));
        } catch (ClassCastException ignored) {}
    }

    private Integer preferenceInt(String preferenceKey) {
        if (!prefs.contains(preferenceKey)) return null;
        try {
            return prefs.getInt(preferenceKey, 0);
        } catch (ClassCastException ignored) {
            return null;
        }
    }

    private void putConfigIntIfMissing(JSONObject settings, String modId, String key, int value)
            throws JSONException {
        JSONObject values = settings.optJSONObject(modId);
        if (values != null && values.has(key)) return;
        if (settings.has(modId) && !(settings.opt(modId) instanceof JSONObject)) return;
        if (values == null) {
            values = new JSONObject();
            settings.put(modId, values);
        }
        values.put(key, value);
    }

    private void putConfigBooleanIfMissing(JSONObject settings, String modId, String key,
                                           boolean value) throws JSONException {
        JSONObject values = settings.optJSONObject(modId);
        if (values != null && values.has(key)) return;
        if (settings.has(modId) && !(settings.opt(modId) instanceof JSONObject)) return;
        if (values == null) {
            values = new JSONObject();
            settings.put(modId, values);
        }
        values.put(key, value);
    }

    /** Moves the old Mod Menu overlay opacity into the shared button key once. */
    private void migrateModMenuOpacity(JSONObject settings) throws JSONException {
        JSONObject menu = settings.optJSONObject(ModIds.MOD_MENU);
        if (menu == null || !menu.has("opacity")) return;
        Integer legacy = intValue(menu.opt("opacity"));
        if (legacy == null) return;
        if (!menu.has("button_opacity")) {
            menu.put("button_opacity", legacy);
            menu.remove("opacity");
        } else if (intValue(menu.opt("button_opacity")) != null) {
            // A valid canonical value wins over the legacy one. If the canonical
            // value is malformed, leave both untouched for manual inspection.
            menu.remove("opacity");
        }
    }

    private void migratePackSwitcherDefault(boolean hadConfigValue) {
        if (prefs.getBoolean(KEY_PACK_SWITCHER_DEFAULTED, false)) return;
        if (!hadConfigValue && !addedMods.contains(ModIds.INGAME_PACK_SWITCHER)) {
            addedMods.add(ModIds.INGAME_PACK_SWITCHER);
        }
        prefs.edit().putBoolean(KEY_PACK_SWITCHER_DEFAULTED, true).apply();
    }

    private void migrateModMenu(boolean hadPreferenceSelection, boolean hadConfigModMenu) {
        if (prefs.getBoolean(KEY_MOD_MENU_MIGRATED, false)) return;
        // The old first-run default must not override an explicit JSON false or
        // an intentionally empty preferences selection.
        if (!hadPreferenceSelection && !hadConfigModMenu) addedMods.add(ModIds.MOD_MENU);
        prefs.edit().putBoolean(KEY_MOD_MENU_MIGRATED, true).apply();
    }

    public static InbuiltModManager getInstance(Context context) {
        if (instance == null) {
            synchronized (InbuiltModManager.class) {
                if (instance == null) {
                    instance = new InbuiltModManager(context.getApplicationContext());
                }
            }
        }
        return instance;
    }

    public List<InbuiltMod> getAllMods(Context context) {
        importConfig();
        List<InbuiltMod> mods = new ArrayList<>();
        mods.add(new InbuiltMod(
                ModIds.MOD_MENU,
                context.getString(R.string.inbuilt_mod_mod_menu),
                context.getString(R.string.inbuilt_mod_mod_menu_desc),
                false,
                addedMods.contains(ModIds.MOD_MENU)
        ));
        mods.add(new InbuiltMod(
                ModIds.QUICK_DROP,
                context.getString(R.string.inbuilt_mod_quick_drop),
                context.getString(R.string.inbuilt_mod_quick_drop_desc),
                false,
                addedMods.contains(ModIds.QUICK_DROP)
        ));
        mods.add(new InbuiltMod(
                ModIds.CAMERA_PERSPECTIVE,
                context.getString(R.string.inbuilt_mod_camera),
                context.getString(R.string.inbuilt_mod_camera_desc),
                false,
                addedMods.contains(ModIds.CAMERA_PERSPECTIVE)
        ));
        mods.add(new InbuiltMod(
                ModIds.TOGGLE_HUD,
                context.getString(R.string.inbuilt_mod_hud),
                context.getString(R.string.inbuilt_mod_hud_desc),
                false,
                addedMods.contains(ModIds.TOGGLE_HUD)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_ONE,
                context.getString(R.string.inbuilt_mod_hotbarone),
                context.getString(R.string.inbuilt_mod_hotbarone_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_ONE)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_TWO,
                context.getString(R.string.inbuilt_mod_hotbartwo),
                context.getString(R.string.inbuilt_mod_hotbartwo_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_TWO)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_THREE,
                context.getString(R.string.inbuilt_mod_hotbarthree),
                context.getString(R.string.inbuilt_mod_hotbarthree_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_THREE)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_FOUR,
                context.getString(R.string.inbuilt_mod_hotbarfour),
                context.getString(R.string.inbuilt_mod_hotbarfour_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_FOUR)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_FIVE,
                context.getString(R.string.inbuilt_mod_hotbarfive),
                context.getString(R.string.inbuilt_mod_hotbarfive_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_FIVE)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_SIX,
                context.getString(R.string.inbuilt_mod_hotbarsix),
                context.getString(R.string.inbuilt_mod_hotbarsix_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_SIX)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_SEVEN,
                context.getString(R.string.inbuilt_mod_hotbarseven),
                context.getString(R.string.inbuilt_mod_hotbarseven_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_SEVEN)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_EIGHT,
                context.getString(R.string.inbuilt_mod_hotbareight),
                context.getString(R.string.inbuilt_mod_hotbareight_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_EIGHT)
        ));
        mods.add(new InbuiltMod(
                ModIds.HOTBAR_NINE,
                context.getString(R.string.inbuilt_mod_hotbarnine),
                context.getString(R.string.inbuilt_mod_hotbarnine_desc),
                false,
                addedMods.contains(ModIds.HOTBAR_NINE)
        ));
        mods.add(new InbuiltMod(
                ModIds.AUTO_SPRINT,
                context.getString(R.string.inbuilt_mod_autosprint),
                context.getString(R.string.inbuilt_mod_autosprint_desc),
                true,
                addedMods.contains(ModIds.AUTO_SPRINT)
        ));
        mods.add(new InbuiltMod(
                ModIds.ZOOM,
                context.getString(R.string.inbuilt_mod_zoom),
                context.getString(R.string.inbuilt_mod_zoom_desc),
                false,
                addedMods.contains(ModIds.ZOOM)
        ));
        mods.add(new InbuiltMod(
                ModIds.FPS_DISPLAY,
                context.getString(R.string.inbuilt_mod_fps_display),
                context.getString(R.string.inbuilt_mod_fps_display_desc),
                false,
                addedMods.contains(ModIds.FPS_DISPLAY)
        ));
        mods.add(new InbuiltMod(
                ModIds.DEBUG_MENU,
                context.getString(R.string.inbuilt_mod_debug_menu),
                context.getString(R.string.inbuilt_mod_debug_menu_desc),
                false,
                addedMods.contains(ModIds.DEBUG_MENU)
        ));
        mods.add(new InbuiltMod(
                ModIds.CPS_DISPLAY,
                context.getString(R.string.inbuilt_mod_cps_display),
                context.getString(R.string.inbuilt_mod_cps_display_desc),
                false,
                addedMods.contains(ModIds.CPS_DISPLAY)
        ));
        mods.add(new InbuiltMod(
                ModIds.ARMOR_HUD,
                context.getString(R.string.inbuilt_mod_armor_hud),
                context.getString(R.string.inbuilt_mod_armor_hud_desc),
                true,
                addedMods.contains(ModIds.ARMOR_HUD)
        ));
        mods.add(new InbuiltMod(
                ModIds.THIRD_PERSON_NAMETAG,
                context.getString(R.string.inbuilt_mod_nametag),
                context.getString(R.string.inbuilt_mod_nametag_desc),
                false,
                addedMods.contains(ModIds.THIRD_PERSON_NAMETAG)
        ));
        mods.add(new InbuiltMod(
                ModIds.MOTION_BLUR,
                context.getString(R.string.inbuilt_mod_motion_blur),
                context.getString(R.string.inbuilt_mod_motion_blur_desc),
                false,
                addedMods.contains(ModIds.MOTION_BLUR)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_FOG,
                context.getString(R.string.inbuilt_mod_no_fog),
                context.getString(R.string.inbuilt_mod_no_fog_desc),
                false,
                addedMods.contains(ModIds.NO_FOG)
        ));
        mods.add(new InbuiltMod(
                ModIds.FULLBRIGHT,
                context.getString(R.string.inbuilt_mod_fullbright),
                context.getString(R.string.inbuilt_mod_fullbright_desc),
                false,
                addedMods.contains(ModIds.FULLBRIGHT)
        ));
        mods.add(new InbuiltMod(
                ModIds.DISABLE_VSYNC,
                context.getString(R.string.inbuilt_mod_disable_vsync),
                context.getString(R.string.inbuilt_mod_disable_vsync_desc),
                false,
                addedMods.contains(ModIds.DISABLE_VSYNC)
        ));
        mods.add(new InbuiltMod(
                ModIds.FORCE_GLOBAL_RP,
                context.getString(R.string.inbuilt_mod_force_global_rp),
                context.getString(R.string.inbuilt_mod_force_global_rp_desc),
                false,
                addedMods.contains(ModIds.FORCE_GLOBAL_RP)
        ));
        mods.add(new InbuiltMod(
                ModIds.INGAME_PACK_SWITCHER,
                context.getString(R.string.inbuilt_mod_ingame_pack_switcher),
                context.getString(R.string.inbuilt_mod_ingame_pack_switcher_desc),
                false,
                addedMods.contains(ModIds.INGAME_PACK_SWITCHER)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_PARTICLES,
                context.getString(R.string.inbuilt_mod_no_particles),
                context.getString(R.string.inbuilt_mod_no_particles_desc),
                false,
                addedMods.contains(ModIds.NO_PARTICLES)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_FLIPBOOK,
                context.getString(R.string.inbuilt_mod_no_flipbook),
                context.getString(R.string.inbuilt_mod_no_flipbook_desc),
                false,
                addedMods.contains(ModIds.NO_FLIPBOOK)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_SHADOWS,
                context.getString(R.string.inbuilt_mod_no_shadows),
                context.getString(R.string.inbuilt_mod_no_shadows_desc),
                false,
                addedMods.contains(ModIds.NO_SHADOWS)
        ));
        mods.add(new InbuiltMod(
                ModIds.BLOCK_OUTLINE,
                context.getString(R.string.inbuilt_mod_block_outline),
                context.getString(R.string.inbuilt_mod_block_outline_desc),
                false,
                addedMods.contains(ModIds.BLOCK_OUTLINE)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_WEATHER,
                context.getString(R.string.inbuilt_mod_no_weather),
                context.getString(R.string.inbuilt_mod_no_weather_desc),
                false,
                addedMods.contains(ModIds.NO_WEATHER)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_STARS,
                context.getString(R.string.inbuilt_mod_no_stars),
                context.getString(R.string.inbuilt_mod_no_stars_desc),
                false,
                addedMods.contains(ModIds.NO_STARS)
        ));
        mods.add(new InbuiltMod(
                ModIds.NO_SUN_MOON,
                context.getString(R.string.inbuilt_mod_no_sun_moon),
                context.getString(R.string.inbuilt_mod_no_sun_moon_desc),
                false,
                addedMods.contains(ModIds.NO_SUN_MOON)
        ));
        mods.add(new InbuiltMod(
                ModIds.NAMETAG_COLOR,
                context.getString(R.string.inbuilt_mod_nametag_color),
                context.getString(R.string.inbuilt_mod_nametag_color_desc),
                false,
                addedMods.contains(ModIds.NAMETAG_COLOR)
        ));
        mods.add(new InbuiltMod(
                ModIds.HIT_COLOR,
                context.getString(R.string.inbuilt_mod_hit_color),
                context.getString(R.string.inbuilt_mod_hit_color_desc),
                false,
                addedMods.contains(ModIds.HIT_COLOR)
        ));
        mods.add(new InbuiltMod(
                ModIds.FOG_COLOR,
                context.getString(R.string.inbuilt_mod_fog_color),
                context.getString(R.string.inbuilt_mod_fog_color_desc),
                false,
                addedMods.contains(ModIds.FOG_COLOR)
        ));
        mods.add(new InbuiltMod(
                ModIds.SHADOW_COLOR_OVERRIDE,
                context.getString(R.string.inbuilt_mod_shadow_color_override),
                context.getString(R.string.inbuilt_mod_shadow_color_override_desc),
                false,
                addedMods.contains(ModIds.SHADOW_COLOR_OVERRIDE)
        ));
        mods.add(new InbuiltMod(
                ModIds.KEYSTROKES,
                context.getString(R.string.inbuilt_mod_keystrokes),
                context.getString(R.string.inbuilt_mod_keystrokes_desc),
                false,
                addedMods.contains(ModIds.KEYSTROKES)
        ));
        mods.add(new InbuiltMod(
                ModIds.FREELOOK,
                context.getString(R.string.inbuilt_mod_freelook),
                context.getString(R.string.inbuilt_mod_freelook_desc),
                false,
                addedMods.contains(ModIds.FREELOOK)
        ));
        mods.add(new InbuiltMod(
                ModIds.HANDEDNESS,
                context.getString(R.string.inbuilt_mod_handedness),
                context.getString(R.string.inbuilt_mod_handedness_desc),
                false,
                addedMods.contains(ModIds.HANDEDNESS)
        ));
        mods.add(new InbuiltMod(
                ModIds.SKIN_LAYERS,
                context.getString(R.string.inbuilt_mod_skin_layers),
                context.getString(R.string.inbuilt_mod_skin_layers_desc),
                false,
                addedMods.contains(ModIds.SKIN_LAYERS)
        ));
        mods.add(new InbuiltMod(
                ModIds.VIA,
                context.getString(R.string.inbuilt_mod_via),
                context.getString(R.string.inbuilt_mod_via_desc),
                false,
                addedMods.contains(ModIds.VIA)
        ));
        return mods;
    }

    /** Touch Modules excludes entries owned by the Modules screen. */
    public List<InbuiltMod> getTouchMods(Context context) {
        List<InbuiltMod> mods = new ArrayList<>();
        for (InbuiltMod mod : getAllMods(context)) {
            if (!ModIds.isModulesScreenMod(mod.getId())) mods.add(mod);
        }
        return mods;
    }

    public List<InbuiltMod> getAvailableMods(Context context) {
        List<InbuiltMod> all = getAllMods(context);
        List<InbuiltMod> available = new ArrayList<>();
        for (InbuiltMod mod : all) {
            if (!addedMods.contains(mod.getId())) {
                available.add(mod);
            }
        }
        return available;
    }

    public List<InbuiltMod> getAddedMods(Context context) {
        List<InbuiltMod> all = getAllMods(context);
        List<InbuiltMod> added = new ArrayList<>();
        for (InbuiltMod mod : all) {
            if (addedMods.contains(mod.getId())) {
                added.add(mod);
            }
        }
        return added;
    }

    public void addMod(String modId) {
        reloadFromConfig();
        addedMods.add(modId);
        savePrefs(modId);
        ModStateSync.send(appContext, addedMods);
    }

    public void removeMod(String modId) {
        reloadFromConfig();
        addedMods.remove(modId);
        savePrefs(modId);
        ModStateSync.send(appContext, addedMods);
    }

    /** Applies a bulk selection with one preference write and one game-process update. */
    public void setAllModsEnabled(String[] modIds, boolean enabled) {
        reloadFromConfig();
        for (String modId : modIds) {
            if (enabled) addedMods.add(modId);
            else addedMods.remove(modId);
        }
        savePrefs(modIds);
        ModStateSync.send(appContext, addedMods);
        if (!NativeModRuntime.isGameProcessReady()) return;
        if (enabled) applyAllPatches(appContext);
        else removeAllPatches(appContext);
    }

    private boolean isMenuSuspendedNativeMod(String modId) {
        return ModIds.MOTION_BLUR.equals(modId) || ModIds.ARMOR_HUD.equals(modId)
                || ModIds.isUnViableTweaks(modId);
    }

    private String[] menuSuspendedNativeModIds() {
        return new String[]{ModIds.MOTION_BLUR, ModIds.ARMOR_HUD, ModIds.NO_PARTICLES,
                ModIds.NO_FLIPBOOK, ModIds.NO_SHADOWS, ModIds.BLOCK_OUTLINE, ModIds.NO_WEATHER,
                ModIds.NO_STARS, ModIds.NO_SUN_MOON, ModIds.NAMETAG_COLOR,
                ModIds.HIT_COLOR, ModIds.FOG_COLOR, ModIds.SHADOW_COLOR_OVERRIDE};
    }

    private boolean deferNativeRenderPatch(String modId) {
        return nativeRenderSuspended && isMenuSuspendedNativeMod(modId);
    }

    /**
     * Temporarily makes native render hooks pass-throughs while a menu/editor is
     * open. This does not alter the persisted selection or uninstall GL hooks.
     */
    public synchronized void setNativeRenderSuspended(boolean suspended) {
        if (nativeRenderSuspended == suspended) return;
        nativeRenderSuspended = suspended;
        if (suspended) {
            nativeRenderSelectionSnapshot.clear();
            for (String modId : addedMods) {
                if (isMenuSuspendedNativeMod(modId)) nativeRenderSelectionSnapshot.add(modId);
            }
            FpsMod.setMenuSuspended(true);
            MotionBlurMod.setMenuSuspended(true);
            UnViableTweaksMod.setMenuSuspended(true);
            ArmorHudMod.setMenuSuspended(true);
            return;
        }

        FpsMod.setMenuSuspended(false);
        FpsMod.setEnabled(addedMods.contains(ModIds.FPS_DISPLAY));
        MotionBlurMod.setMenuSuspended(false);
        UnViableTweaksMod.setMenuSuspended(false);
        ArmorHudMod.setMenuSuspended(false);
        if (!NativeModRuntime.isGameProcessReady()) {
            nativeRenderSelectionSnapshot.clear();
            return;
        }
        for (String modId : menuSuspendedNativeModIds()) {
            final boolean wasSelected = nativeRenderSelectionSnapshot.contains(modId);
            final boolean isSelected = addedMods.contains(modId);
            if (wasSelected == isSelected) continue;
            if (!applyModPatch(modId)) {
                Log.w(TAG, "Could not restore native render patch for " + modId);
            }
        }
        nativeRenderSelectionSnapshot.clear();
    }

    /** Changes one mod and restores the previous state if its native patch fails. */
    public boolean setModEnabled(String modId, boolean enabled) {
        reloadFromConfig();
        final boolean previous = addedMods.contains(modId);
        if (enabled) addedMods.add(modId);
        else addedMods.remove(modId);
        savePrefs(modId);

        // The settings activity is not necessarily in the game process. Persist
        // the choice and let the game-side receiver apply it there.
        if (!NativeModRuntime.isGameProcessReady()) {
            ModStateSync.send(appContext, addedMods);
            return true;
        }

        if (applyModPatch(modId)) {
            ModStateSync.send(appContext, addedMods);
            return true;
        }
        if (previous) addedMods.add(modId);
        else addedMods.remove(modId);
        savePrefs(modId);
        applyModPatch(modId);
        ModStateSync.send(appContext, addedMods);
        return false;
    }

    public boolean applySkinLayers() {
        if (!NativeModRuntime.isGameProcessReady()) return true;
        return SkinLayersMod.setEnabled(appContext, addedMods.contains(ModIds.SKIN_LAYERS));
    }

    public boolean applyVia() {
        return applyVia(appContext);
    }

    public boolean applyVia(Context context) {
        if (!NativeModRuntime.isGameProcessReady()) return true;
        return ViaMod.setEnabled(context, addedMods.contains(ModIds.VIA));
    }

    public void applyAllPatches() {
        applyAllPatches(appContext);
    }

    /** Applies only the native side of one mod, without disturbing other modules. */
    public boolean applyModPatch(String modId) {
        if (!NativeModRuntime.isGameProcessReady()) return true;
        if (deferNativeRenderPatch(modId)) return true;
        final boolean enabled = addedMods.contains(modId);
        final boolean result;
        switch (modId) {
            case ModIds.THIRD_PERSON_NAMETAG:
                result = enabled ? NameTagMod.patch(appContext) : NameTagMod.unpatch();
                break;
            case ModIds.MOTION_BLUR:
                MotionBlurMod.setAmount(getMotionBlurAmount());
                result = MotionBlurMod.setEnabled(enabled);
                break;
            case ModIds.NO_FOG:
                result = NoFogMod.setEnabled(enabled);
                break;
            case ModIds.FULLBRIGHT:
                result = FullbrightMod.setEnabled(enabled);
                break;
            case ModIds.DISABLE_VSYNC:
                result = DisableVSyncMod.setEnabled(enabled);
                break;
            case ModIds.FORCE_GLOBAL_RP:
                result = ForceGlobalRPMod.setEnabled(enabled);
                break;
            case ModIds.INGAME_PACK_SWITCHER:
                result = InGamePackSwitcherMod.setEnabled(enabled);
                break;
            case ModIds.FORCE_CLOSE_ORE_UI:
                result = ForceCloseOreUiMod.setEnabled(enabled);
                break;
            case ModIds.NO_PARTICLES:
            case ModIds.NO_FLIPBOOK:
            case ModIds.NO_SHADOWS:
            case ModIds.BLOCK_OUTLINE:
            case ModIds.NO_WEATHER:
            case ModIds.NO_STARS:
            case ModIds.NO_SUN_MOON:
            case ModIds.NAMETAG_COLOR:
            case ModIds.HIT_COLOR:
            case ModIds.FOG_COLOR:
            case ModIds.SHADOW_COLOR_OVERRIDE:
                result = UnViableTweaksMod.setEnabled(appContext, modId, enabled);
                break;
            case ModIds.ARMOR_HUD:
                ArmorHudMod.syncSettings(appContext);
                result = ArmorHudMod.setEnabled(enabled);
                // The first enable loads the library; push saved values afterwards too.
                ArmorHudMod.syncSettings(appContext);
                break;
            case ModIds.FPS_DISPLAY:
                // The overlay initializes the hook lazily; this only keeps its
                // native pass-through gate in sync with the saved selection.
                FpsMod.setEnabled(enabled);
                result = true;
                break;
            case ModIds.DEBUG_MENU:
                result = DebugMenuMod.setEnabled(enabled);
                break;
            case ModIds.HANDEDNESS:
                result = HandednessMod.setEnabled(enabled);
                break;
            default:
                // Java overlays and the existing Java modules are managed by their
                // own overlay/lifecycle code.
                return true;
        }
        if (!result) {
            Log.w(TAG, "Native patch did not apply for " + modId
                    + " (enabled=" + enabled + "); see the autosaved logcat");
        }
        return result;
    }

    public void applyAllPatches(Context context) {
        if (!NativeModRuntime.isGameProcessReady()) return;
        applySkinLayers();
        applyVia(context);
        FreeLookMod.setEnabled(addedMods.contains(ModIds.FREELOOK));
        applyModPatch(ModIds.HANDEDNESS);
        applyModPatch(ModIds.FPS_DISPLAY);
        applyModPatch(ModIds.DEBUG_MENU);
        applyModPatch(ModIds.THIRD_PERSON_NAMETAG);
        applyModPatch(ModIds.MOTION_BLUR);
        applyModPatch(ModIds.NO_FOG);
        applyModPatch(ModIds.FULLBRIGHT);
        applyModPatch(ModIds.DISABLE_VSYNC);
        applyModPatch(ModIds.FORCE_GLOBAL_RP);
        applyModPatch(ModIds.INGAME_PACK_SWITCHER);
        applyModPatch(ModIds.FORCE_CLOSE_ORE_UI);
        applyModPatch(ModIds.NO_PARTICLES);
        applyModPatch(ModIds.NO_FLIPBOOK);
        applyModPatch(ModIds.NO_SHADOWS);
        applyModPatch(ModIds.BLOCK_OUTLINE);
        applyModPatch(ModIds.NO_WEATHER);
        applyModPatch(ModIds.NO_STARS);
        applyModPatch(ModIds.NO_SUN_MOON);
        applyModPatch(ModIds.NAMETAG_COLOR);
        applyModPatch(ModIds.HIT_COLOR);
        applyModPatch(ModIds.FOG_COLOR);
        applyModPatch(ModIds.SHADOW_COLOR_OVERRIDE);
        applyModPatch(ModIds.ARMOR_HUD);
    }

    /** Applies a selection received from another process without rebroadcasting it. */
    public void applySyncedMods(Set<String> mods) {
        if (!NativeModRuntime.isGameProcessReady()) return;
        addedMods.clear();
        addedMods.addAll(mods);
        savePrefs();
        applyAllPatches(appContext);
        InbuiltOverlayManager overlays = InbuiltOverlayManager.getInstance();
        if (overlays != null) overlays.showEnabledOverlays();
    }

    public void removeAllPatches() {
        removeAllPatches(appContext);
    }

    public void removeAllPatches(Context context) {
        if (!NativeModRuntime.isGameProcessReady()) return;
        FreeLookMod.setEnabled(false);
        HandednessMod.setEnabled(false);
        FpsMod.setEnabled(false);
        DebugMenuMod.setEnabled(false);
        ViaMod.setEnabled(context, false);
        SkinLayersMod.setEnabled(appContext, false);
        NameTagMod.unpatch();
        final boolean deferNativeRender = nativeRenderSuspended;
        if (!deferNativeRender) MotionBlurMod.disable();
        if (NoFogMod.isEnabled()) NoFogMod.setEnabled(false);
        if (FullbrightMod.isEnabled()) FullbrightMod.setEnabled(false);
        if (DisableVSyncMod.isEnabled()) DisableVSyncMod.setEnabled(false);
        if (ForceGlobalRPMod.isEnabled()) ForceGlobalRPMod.setEnabled(false);
        if (InGamePackSwitcherMod.isEnabled()) InGamePackSwitcherMod.setEnabled(false);
        if (ForceCloseOreUiMod.isEnabled()) ForceCloseOreUiMod.setEnabled(false);
        if (!deferNativeRender) UnViableTweaksMod.disableAll();
        if (!deferNativeRender) ArmorHudMod.setEnabled(false);
    }

    public boolean isModAdded(String modId) {
        return addedMods.contains(modId);
    }

    private int getIntPreference(String preferenceKey, String modId, String configKey,
                                 int fallback) {
        JSONObject values = ModConfigStore.getSettings(modId);
        if (values.has(configKey)) {
            Integer value = intValue(values.opt(configKey));
            // A present malformed value is not a missing legacy preference.
            return value != null ? value : fallback;
        }
        try {
            return prefs.getInt(preferenceKey, fallback);
        } catch (ClassCastException error) {
            return fallback;
        }
    }

    private void setIntPreference(String preferenceKey, String modId, String configKey, int value) {
        prefs.edit().putInt(preferenceKey, value).apply();
        ModConfigStore.putSetting(modId, configKey, value);
    }

    private boolean getBooleanPreference(String preferenceKey, String modId, String configKey,
                                         boolean fallback) {
        JSONObject values = ModConfigStore.getSettings(modId);
        if (values.has(configKey)) {
            Boolean value = booleanValue(values.opt(configKey));
            return value != null ? value : fallback;
        }
        try {
            return prefs.getBoolean(preferenceKey, fallback);
        } catch (ClassCastException error) {
            return fallback;
        }
    }

    private void setBooleanPreference(String preferenceKey, String modId, String configKey,
                                      boolean value) {
        prefs.edit().putBoolean(preferenceKey, value).apply();
        ModConfigStore.putSetting(modId, configKey, value);
    }

    public int getAutoSprintKey() {
        return getIntPreference(KEY_AUTOSPRINT_KEY, ModIds.AUTO_SPRINT, "key_code",
                KeyEvent.KEYCODE_CTRL_LEFT);
    }

    public void setAutoSprintKey(int keyCode) {
        setIntPreference(KEY_AUTOSPRINT_KEY, ModIds.AUTO_SPRINT, "key_code", keyCode);
    }

    public int getZoomLevel() {
        return Math.max(0, Math.min(100, getIntPreference(KEY_ZOOM_LEVEL, ModIds.ZOOM,
                "zoom_level", DEFAULT_ZOOM_LEVEL)));
    }

    public void setZoomLevel(int level) {
        setIntPreference(KEY_ZOOM_LEVEL, ModIds.ZOOM, "zoom_level",
                Math.max(0, Math.min(100, level)));
    }

    public int getMotionBlurAmount() {
        return Math.max(0, Math.min(100, getIntPreference(KEY_MOTION_BLUR_AMOUNT,
                ModIds.MOTION_BLUR, "amount", DEFAULT_MOTION_BLUR_AMOUNT)));
    }

    public void setMotionBlurAmount(int amount) {
        int clamped = Math.max(0, Math.min(100, amount));
        setIntPreference(KEY_MOTION_BLUR_AMOUNT, ModIds.MOTION_BLUR, "amount", clamped);
        MotionBlurMod.setAmount(clamped);
    }

    public int getZoomKeybind() {
        return getIntPreference(KEY_ZOOM_KEYBIND, ModIds.ZOOM, "keybind", KeyEvent.KEYCODE_C);
    }

    public void setZoomKeybind(int keyCode) {
        setIntPreference(KEY_ZOOM_KEYBIND, ModIds.ZOOM, "keybind", keyCode);
    }

    public boolean getZoomHoldMode() {
        return getBooleanPreference(KEY_ZOOM_HOLD_MODE, ModIds.ZOOM, "hold_mode", false);
    }

    public void setZoomHoldMode(boolean holdMode) {
        setBooleanPreference(KEY_ZOOM_HOLD_MODE, ModIds.ZOOM, "hold_mode", holdMode);
    }

    public int getModMenuOpacity() {
        // This control changes the Mod Menu overlay button, just like the
        // generic button-opacity control. Keep one JSON value for both.
        return getOverlayButtonOpacity(ModIds.MOD_MENU, DEFAULT_MOD_MENU_OPACITY);
    }

    public void setModMenuOpacity(int opacity) {
        setOverlayButtonOpacity(ModIds.MOD_MENU, Math.max(20, Math.min(100, opacity)));
    }

    public int getModMenuPanelOpacity() {
        return getIntPreference(KEY_MOD_MENU_PANEL_OPACITY, ModIds.MOD_MENU, "panel_opacity",
                DEFAULT_MOD_MENU_PANEL_OPACITY);
    }

    public void setModMenuPanelOpacity(int opacity) {
        setIntPreference(KEY_MOD_MENU_PANEL_OPACITY, ModIds.MOD_MENU, "panel_opacity",
                Math.max(20, Math.min(100, opacity)));
    }

    public int getModMenuCardOpacity() {
        return getIntPreference(KEY_MOD_MENU_CARD_OPACITY, ModIds.MOD_MENU, "card_opacity",
                DEFAULT_MOD_MENU_CARD_OPACITY);
    }

    public void setModMenuCardOpacity(int opacity) {
        setIntPreference(KEY_MOD_MENU_CARD_OPACITY, ModIds.MOD_MENU, "card_opacity",
                Math.max(20, Math.min(100, opacity)));
    }

    public int getModMenuTabOpacity() {
        return getIntPreference(KEY_MOD_MENU_TAB_OPACITY, ModIds.MOD_MENU, "tab_opacity",
                DEFAULT_MOD_MENU_TAB_OPACITY);
    }

    public void setModMenuTabOpacity(int opacity) {
        setIntPreference(KEY_MOD_MENU_TAB_OPACITY, ModIds.MOD_MENU, "tab_opacity",
                Math.max(20, Math.min(100, opacity)));
    }

    public int getModMenuBlurAmount() {
        return Math.max(0, Math.min(100, getIntPreference(KEY_MOD_MENU_BLUR_AMOUNT,
                ModIds.MOD_MENU, "blur_amount", DEFAULT_MOD_MENU_BLUR_AMOUNT)));
    }

    public void setModMenuBlurAmount(int amount) {
        int clamped = Math.max(0, Math.min(100, amount));
        setIntPreference(KEY_MOD_MENU_BLUR_AMOUNT, ModIds.MOD_MENU, "blur_amount", clamped);
        ModMenuBlurMod.setAmount(clamped);
    }

    public boolean getModMenuEnableSoundEnabled() {
        return getBooleanPreference(KEY_MOD_MENU_ENABLE_SOUND, ModIds.MOD_MENU,
                "enable_sound", true);
    }

    public void setModMenuEnableSoundEnabled(boolean enabled) {
        setBooleanPreference(KEY_MOD_MENU_ENABLE_SOUND, ModIds.MOD_MENU, "enable_sound", enabled);
    }

    public boolean getModMenuStartSoundEnabled() {
        return getBooleanPreference(KEY_MOD_MENU_START_SOUND, ModIds.MOD_MENU,
                "start_menu_sound", true);
    }

    public void setModMenuStartSoundEnabled(boolean enabled) {
        setBooleanPreference(KEY_MOD_MENU_START_SOUND, ModIds.MOD_MENU, "start_menu_sound", enabled);
    }

    public boolean getModMenuNormalSoundEnabled() {
        return getBooleanPreference(KEY_MOD_MENU_NORMAL_SOUND, ModIds.MOD_MENU,
                "normal_click_sound", true);
    }

    public void setModMenuNormalSoundEnabled(boolean enabled) {
        setBooleanPreference(KEY_MOD_MENU_NORMAL_SOUND, ModIds.MOD_MENU, "normal_click_sound", enabled);
    }

    public int getModMenuSlideInDuration() {
        return getIntPreference(KEY_MOD_MENU_SLIDE_IN_DURATION, ModIds.MOD_MENU,
                "slide_in_duration", DEFAULT_MOD_MENU_SLIDE_IN_DURATION);
    }

    public void setModMenuSlideInDuration(int duration) {
        setIntPreference(KEY_MOD_MENU_SLIDE_IN_DURATION, ModIds.MOD_MENU,
                "slide_in_duration", clampAnimationDuration(duration));
    }

    public int getModMenuSlideOutDuration() {
        return getIntPreference(KEY_MOD_MENU_SLIDE_OUT_DURATION, ModIds.MOD_MENU,
                "slide_out_duration", DEFAULT_MOD_MENU_SLIDE_OUT_DURATION);
    }

    public void setModMenuSlideOutDuration(int duration) {
        setIntPreference(KEY_MOD_MENU_SLIDE_OUT_DURATION, ModIds.MOD_MENU,
                "slide_out_duration", clampAnimationDuration(duration));
    }

    private int clampAnimationDuration(int duration) {
        return Math.max(MIN_MOD_MENU_ANIMATION_DURATION,
                Math.min(MAX_MOD_MENU_ANIMATION_DURATION, duration));
    }

    public int getOverlayButtonSize(String modId) {
        return getOverlayButtonSize(modId, DEFAULT_OVERLAY_BUTTON_SIZE);
    }

    public int getOverlayButtonSize(String modId, int defaultSize) {
        return getIntPreference(KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId, modId, "size_dp", defaultSize);
    }

    public void setOverlayButtonSize(String modId, int sizeDp) {
        setOverlayButtonSize(modId, sizeDp, false);
    }

    public void setOverlayButtonSize(String modId, int sizeDp, boolean synchronous) {
        if (synchronous) {
            prefs.edit().putInt(KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId, sizeDp).commit();
        } else {
            prefs.edit().putInt(KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId, sizeDp).apply();
        }
        ModConfigStore.putSetting(modId, "size_dp", sizeDp);
    }

    public int getOverlayButtonOpacity(String modId) {
        return getOverlayButtonOpacity(modId, DEFAULT_OVERLAY_BUTTON_OPACITY);
    }

    public int getOverlayButtonOpacity(String modId, int defaultOpacity) {
        if (ModIds.MOD_MENU.equals(modId)) {
            JSONObject menu = ModConfigStore.getSettings(modId);
            Object configured = null;
            if (menu.has("button_opacity")) {
                configured = menu.opt("button_opacity");
            } else if (menu.has("opacity")) {
                // Read the old JSON key only when the canonical key is absent.
                configured = menu.opt("opacity");
            }
            if (configured != null || menu.has("button_opacity") || menu.has("opacity")) {
                Integer value = intValue(configured);
                return value != null ? value : defaultOpacity;
            }
            try {
                String key = KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId;
                if (prefs.contains(key)) return prefs.getInt(key, defaultOpacity);
                return prefs.getInt(KEY_MOD_MENU_OPACITY, defaultOpacity);
            } catch (ClassCastException error) {
                return defaultOpacity;
            }
        }
        return getIntPreference(KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId, modId, "button_opacity",
                defaultOpacity);
    }

    public void setOverlayButtonOpacity(String modId, int opacity) {
        setOverlayButtonOpacity(modId, opacity, false);
    }

    public void setOverlayButtonOpacity(String modId, int opacity, boolean synchronous) {
        SharedPreferences.Editor editor = prefs.edit()
                .putInt(KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId, opacity);
        if (ModIds.MOD_MENU.equals(modId)) editor.putInt(KEY_MOD_MENU_OPACITY, opacity);
        if (synchronous) editor.commit();
        else editor.apply();
        boolean saved = ModConfigStore.putSetting(modId, "button_opacity", opacity);
        if (saved && ModIds.MOD_MENU.equals(modId)) ModConfigStore.removeSetting(modId, "opacity");
    }

    private void savePrefs(String... modIds) {
        // A synchronous preference write makes the selection available to a
        // game process which starts immediately after a settings toggle.
        if (!prefs.edit().putStringSet(KEY_ADDED_MODS, new HashSet<>(addedMods)).commit()) {
            Log.w(TAG, "Could not persist inbuilt mod selection");
        }
        if (modIds == null || modIds.length == 0) return;
        ModConfigStore.mutate(config -> {
            // Only write the requested IDs. In particular, do not replace the
            // other root flags with a stale in-memory snapshot.
            for (String modId : modIds) config.put(modId, addedMods.contains(modId));
        });
    }

    private void savePrefs() {
        savePrefs(ModIds.allIds());
    }

    public void setOverlayButtonLocked(String modId, boolean locked) {
        prefs.edit().putBoolean("lock_" + modId, locked).apply();
        ModConfigStore.putSetting(modId, "locked", locked);
    }
}
