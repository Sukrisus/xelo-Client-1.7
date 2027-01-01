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
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FullbrightMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ForceGlobalRPMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.UnViableTweaksMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NoFogMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FreeLookMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.SkinLayersMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ViaMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NativeModRuntime;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ArmorHudMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FpsMod;
import com.origin.launcher.Launcher.inbuilt.overlay.InbuiltOverlayManager;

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
    private static final String KEY_OVERLAY_BUTTON_SIZE_GLOBAL = "overlay_button_size";
    private static final String KEY_OVERLAY_BUTTON_OPACITY_PREFIX = "overlay_button_opacity_";
    private static final String KEY_ZOOM_LEVEL = "zoom_level";
    private static final String KEY_MOTION_BLUR_AMOUNT = "motion_blur_amount";
    private static final String KEY_ZOOM_KEYBIND = "zoom_keybind";
    private static final String KEY_ZOOM_HOLD_MODE = "zoom_hold_mode";
    private static final String KEY_MOD_MENU_MIGRATED = "mod_menu_migrated";
    private static final String KEY_MOD_MENU_OPACITY = "mod_menu_opacity";
    private static final String KEY_MOD_MENU_PANEL_OPACITY = "mod_menu_panel_opacity";
    private static final String KEY_MOD_MENU_CARD_OPACITY = "mod_menu_card_opacity";
    private static final String KEY_MOD_MENU_TAB_OPACITY = "mod_menu_tab_opacity";
    private static final String KEY_MOD_MENU_SLIDE_IN_DURATION = "mod_menu_slide_in_duration";
    private static final String KEY_MOD_MENU_SLIDE_OUT_DURATION = "mod_menu_slide_out_duration";
    private static final int DEFAULT_OVERLAY_BUTTON_SIZE = 56;
    private static final int DEFAULT_OVERLAY_BUTTON_OPACITY = 100;
    private static final int DEFAULT_ZOOM_LEVEL = 50;
    private static final int DEFAULT_MOTION_BLUR_AMOUNT = 50;
    private static final int DEFAULT_MOD_MENU_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_PANEL_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_CARD_OPACITY = 100;
    private static final int DEFAULT_MOD_MENU_TAB_OPACITY = 100;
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
        migrateModMenu();
        if (UnViableTweaksSettings.migrateLegacy(appContext, prefs, addedMods)) savePrefs();
    }

    private void migrateModMenu() {
        if (!prefs.getBoolean(KEY_MOD_MENU_MIGRATED, false)) {
            addedMods.add(ModIds.MOD_MENU);
            savePrefs();
            prefs.edit().putBoolean(KEY_MOD_MENU_MIGRATED, true).apply();
        }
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
                ModIds.FORCE_GLOBAL_RP,
                context.getString(R.string.inbuilt_mod_force_global_rp),
                context.getString(R.string.inbuilt_mod_force_global_rp_desc),
                false,
                addedMods.contains(ModIds.FORCE_GLOBAL_RP)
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
        addedMods.add(modId);
        savePrefs();
        ModStateSync.send(appContext, addedMods);
    }

    public void removeMod(String modId) {
        addedMods.remove(modId);
        savePrefs();
        ModStateSync.send(appContext, addedMods);
    }

    /** Applies a bulk selection with one preference write and one game-process update. */
    public void setAllModsEnabled(String[] modIds, boolean enabled) {
        for (String modId : modIds) {
            if (enabled) addedMods.add(modId);
            else addedMods.remove(modId);
        }
        savePrefs();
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
                ModIds.SHADOW_COLOR_OVERRIDE};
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
        final boolean previous = addedMods.contains(modId);
        if (enabled) addedMods.add(modId);
        else addedMods.remove(modId);
        savePrefs();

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
        savePrefs();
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
            case ModIds.FORCE_GLOBAL_RP:
                result = ForceGlobalRPMod.setEnabled(enabled);
                break;
            case ModIds.NO_PARTICLES:
            case ModIds.NO_FLIPBOOK:
            case ModIds.NO_SHADOWS:
            case ModIds.BLOCK_OUTLINE:
            case ModIds.NO_WEATHER:
            case ModIds.NO_STARS:
            case ModIds.NO_SUN_MOON:
            case ModIds.NAMETAG_COLOR:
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
        applyModPatch(ModIds.FPS_DISPLAY);
        applyModPatch(ModIds.THIRD_PERSON_NAMETAG);
        applyModPatch(ModIds.MOTION_BLUR);
        applyModPatch(ModIds.NO_FOG);
        applyModPatch(ModIds.FULLBRIGHT);
        applyModPatch(ModIds.FORCE_GLOBAL_RP);
        applyModPatch(ModIds.NO_PARTICLES);
        applyModPatch(ModIds.NO_FLIPBOOK);
        applyModPatch(ModIds.NO_SHADOWS);
        applyModPatch(ModIds.BLOCK_OUTLINE);
        applyModPatch(ModIds.NO_WEATHER);
        applyModPatch(ModIds.NO_STARS);
        applyModPatch(ModIds.NO_SUN_MOON);
        applyModPatch(ModIds.NAMETAG_COLOR);
        applyModPatch(ModIds.SHADOW_COLOR_OVERRIDE);
        applyModPatch(ModIds.ARMOR_HUD);
    }

    /** Applies a selection received from another process without rebroadcasting it. */
    public void applySyncedMods(Set<String> mods) {
        if (!NativeModRuntime.isGameProcessReady()) return;
        addedMods.clear();
        addedMods.addAll(mods);
        prefs.edit().putStringSet(KEY_ADDED_MODS, new HashSet<>(addedMods)).apply();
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
        FpsMod.setEnabled(false);
        ViaMod.setEnabled(context, false);
        SkinLayersMod.setEnabled(appContext, false);
        NameTagMod.unpatch();
        final boolean deferNativeRender = nativeRenderSuspended;
        if (!deferNativeRender) MotionBlurMod.disable();
        if (NoFogMod.isEnabled()) NoFogMod.setEnabled(false);
        if (FullbrightMod.isEnabled()) FullbrightMod.setEnabled(false);
        if (ForceGlobalRPMod.isEnabled()) ForceGlobalRPMod.setEnabled(false);
        if (!deferNativeRender) UnViableTweaksMod.disableAll();
        if (!deferNativeRender) ArmorHudMod.setEnabled(false);
    }

    public boolean isModAdded(String modId) {
        return addedMods.contains(modId);
    }

    public int getAutoSprintKey() {
        return prefs.getInt(KEY_AUTOSPRINT_KEY, KeyEvent.KEYCODE_CTRL_LEFT);
    }

    public void setAutoSprintKey(int keyCode) {
        prefs.edit().putInt(KEY_AUTOSPRINT_KEY, keyCode).apply();
    }

    public int getZoomLevel() {
        try {
            return Math.max(0, Math.min(100, prefs.getInt(KEY_ZOOM_LEVEL, DEFAULT_ZOOM_LEVEL)));
        } catch (ClassCastException e) {
            prefs.edit().remove(KEY_ZOOM_LEVEL).apply();
            return DEFAULT_ZOOM_LEVEL;
        }
    }

    public void setZoomLevel(int level) {
        prefs.edit().putInt(KEY_ZOOM_LEVEL, Math.max(0, Math.min(100, level))).apply();
    }

    public int getMotionBlurAmount() {
        try {
            return Math.max(0, Math.min(100,
                    prefs.getInt(KEY_MOTION_BLUR_AMOUNT, DEFAULT_MOTION_BLUR_AMOUNT)));
        } catch (ClassCastException e) {
            prefs.edit().remove(KEY_MOTION_BLUR_AMOUNT).apply();
            return DEFAULT_MOTION_BLUR_AMOUNT;
        }
    }

    public void setMotionBlurAmount(int amount) {
        int clamped = Math.max(0, Math.min(100, amount));
        prefs.edit().putInt(KEY_MOTION_BLUR_AMOUNT, clamped).apply();
        MotionBlurMod.setAmount(clamped);
    }

    public int getZoomKeybind() {
        return prefs.getInt(KEY_ZOOM_KEYBIND, KeyEvent.KEYCODE_C);
    }

    public void setZoomKeybind(int keyCode) {
        prefs.edit().putInt(KEY_ZOOM_KEYBIND, keyCode).apply();
    }

    public boolean getZoomHoldMode() {
        return prefs.getBoolean(KEY_ZOOM_HOLD_MODE, false);
    }

    public void setZoomHoldMode(boolean holdMode) {
        prefs.edit().putBoolean(KEY_ZOOM_HOLD_MODE, holdMode).apply();
    }

    public int getModMenuOpacity() {
        return prefs.getInt(KEY_MOD_MENU_OPACITY, DEFAULT_MOD_MENU_OPACITY);
    }

    public void setModMenuOpacity(int opacity) {
        prefs.edit().putInt(KEY_MOD_MENU_OPACITY, Math.max(20, Math.min(100, opacity))).apply();
    }

    public int getModMenuPanelOpacity() {
        return prefs.getInt(KEY_MOD_MENU_PANEL_OPACITY, DEFAULT_MOD_MENU_PANEL_OPACITY);
    }

    public void setModMenuPanelOpacity(int opacity) {
        prefs.edit().putInt(KEY_MOD_MENU_PANEL_OPACITY,
                Math.max(20, Math.min(100, opacity))).apply();
    }

    public int getModMenuCardOpacity() {
        return prefs.getInt(KEY_MOD_MENU_CARD_OPACITY, DEFAULT_MOD_MENU_CARD_OPACITY);
    }

    public void setModMenuCardOpacity(int opacity) {
        prefs.edit().putInt(KEY_MOD_MENU_CARD_OPACITY,
                Math.max(20, Math.min(100, opacity))).apply();
    }

    public int getModMenuTabOpacity() {
        return prefs.getInt(KEY_MOD_MENU_TAB_OPACITY, DEFAULT_MOD_MENU_TAB_OPACITY);
    }

    public void setModMenuTabOpacity(int opacity) {
        prefs.edit().putInt(KEY_MOD_MENU_TAB_OPACITY,
                Math.max(20, Math.min(100, opacity))).apply();
    }

    public int getModMenuSlideInDuration() {
        return prefs.getInt(KEY_MOD_MENU_SLIDE_IN_DURATION,
                DEFAULT_MOD_MENU_SLIDE_IN_DURATION);
    }

    public void setModMenuSlideInDuration(int duration) {
        prefs.edit().putInt(KEY_MOD_MENU_SLIDE_IN_DURATION,
                clampAnimationDuration(duration)).apply();
    }

    public int getModMenuSlideOutDuration() {
        return prefs.getInt(KEY_MOD_MENU_SLIDE_OUT_DURATION,
                DEFAULT_MOD_MENU_SLIDE_OUT_DURATION);
    }

    public void setModMenuSlideOutDuration(int duration) {
        prefs.edit().putInt(KEY_MOD_MENU_SLIDE_OUT_DURATION,
                clampAnimationDuration(duration)).apply();
    }

    private int clampAnimationDuration(int duration) {
        return Math.max(MIN_MOD_MENU_ANIMATION_DURATION,
                Math.min(MAX_MOD_MENU_ANIMATION_DURATION, duration));
    }

    public int getOverlayButtonSize() {
        return prefs.getInt(KEY_OVERLAY_BUTTON_SIZE_GLOBAL, DEFAULT_OVERLAY_BUTTON_SIZE);
    }

    public void setOverlayButtonSize(int sizeDp) {
        prefs.edit().putInt(KEY_OVERLAY_BUTTON_SIZE_GLOBAL, sizeDp).apply();
    }

    public int getOverlayButtonSize(String modId) {
        return getOverlayButtonSize(modId, DEFAULT_OVERLAY_BUTTON_SIZE);
    }

    public int getOverlayButtonSize(String modId, int defaultSize) {
        return prefs.getInt(KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId, defaultSize);
    }

    public void setOverlayButtonSize(String modId, int sizeDp) {
        setOverlayButtonSize(modId, sizeDp, false);
    }

    public void setOverlayButtonSize(String modId, int sizeDp, boolean synchronous) {
        if (synchronous) prefs.edit().putInt(KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId, sizeDp).commit();
        else prefs.edit().putInt(KEY_OVERLAY_BUTTON_SIZE_PREFIX + modId, sizeDp).apply();
    }

    public int getOverlayButtonOpacity(String modId) {
        return getOverlayButtonOpacity(modId, DEFAULT_OVERLAY_BUTTON_OPACITY);
    }

    public int getOverlayButtonOpacity(String modId, int defaultOpacity) {
        return prefs.getInt(KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId, defaultOpacity);
    }

    public void setOverlayButtonOpacity(String modId, int opacity) {
        setOverlayButtonOpacity(modId, opacity, false);
    }

    public void setOverlayButtonOpacity(String modId, int opacity, boolean synchronous) {
        if (synchronous) prefs.edit().putInt(KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId, opacity).commit();
        else prefs.edit().putInt(KEY_OVERLAY_BUTTON_OPACITY_PREFIX + modId, opacity).apply();
    }

    private void savePrefs() {
        // A synchronous write makes the selection available to a game process
        // that starts immediately after a settings-activity toggle. The broadcast
        // carries the full set as well, so no MODE_MULTI_PROCESS flag is needed.
        if (!prefs.edit().putStringSet(KEY_ADDED_MODS, new HashSet<>(addedMods)).commit()) {
            Log.w(TAG, "Could not persist inbuilt mod selection");
        }
    }

    public void setOverlayButtonLocked(String modId, boolean locked) {
        prefs.edit().putBoolean("lock_" + modId, locked).apply();
    }
}
