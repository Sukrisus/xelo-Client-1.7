package com.origin.launcher.Launcher.inbuilt.model;

public final class ModIds {
    public static final String QUICK_DROP = "quick_drop";
    public static final String HOTBAR_ONE = "hotbar_one";
    public static final String HOTBAR_TWO   = "hotbar_two";
    public static final String HOTBAR_THREE = "hotbar_three";
    public static final String HOTBAR_FOUR  = "hotbar_four";
    public static final String HOTBAR_FIVE  = "hotbar_five";
    public static final String HOTBAR_SIX   = "hotbar_six";
    public static final String HOTBAR_SEVEN = "hotbar_seven";
    public static final String HOTBAR_EIGHT = "hotbar_eight";
    public static final String HOTBAR_NINE  = "hotbar_nine";
    public static final String CAMERA_PERSPECTIVE = "camera_perspective";
    public static final String TOGGLE_HUD = "toggle_hud";
    public static final String AUTO_SPRINT = "auto_sprint";
    public static final String ZOOM = "zoom";
    public static final String FPS_DISPLAY = "fps_display";
    public static final String DEBUG_MENU = "debug_menu";
    public static final String CPS_DISPLAY = "cps_display";
    public static final String DISABLE_VSYNC = "disable_vsync";
    public static final String ARMOR_HUD = "armor_hud";
    public static final String THIRD_PERSON_NAMETAG = "third_person_nametag";
    public static final String MOTION_BLUR = "motion_blur";
    public static final String NO_FOG = "no_fog";
    public static final String FULLBRIGHT = "fullbright";
    public static final String FORCE_GLOBAL_RP = "force_global_rp";
    // The supplied archive's native mod ID is ingame_pack_switcher; its
    // LeviMenu toggle is named ingame_pack_switcher_toggle. Xelo uses the
    // native mod ID for this inbuilt selection.
    public static final String INGAME_PACK_SWITCHER = "ingame_pack_switcher";
    public static final String FORCE_CLOSE_ORE_UI = "force_close_ore_ui";

    // UnViableTweaks. The first four IDs retain the old launcher config keys
    // so existing selections can be migrated instead of duplicated.
    public static final String NO_PARTICLES = "particles_disabler";
    public static final String NO_FLIPBOOK = "no_flipbook_animations";
    public static final String NO_SHADOWS = "no_shadows";
    public static final String BLOCK_OUTLINE = "white_block_outline";
    public static final String NO_WEATHER = "no_weather";
    public static final String NO_STARS = "no_stars";
    public static final String NO_SUN_MOON = "no_sunmoon";
    public static final String NAMETAG_COLOR = "nametag_color_enabled";
    public static final String HIT_COLOR = "hit_color";
    public static final String FOG_COLOR = "fog_color";
    public static final String SHADOW_COLOR_OVERRIDE = "shadow_override_color";

    public static final String KEYSTROKES = "keystrokes";
    public static final String SKIN_LAYERS = "skin_layers_3d";
    public static final String VIA = "via";
    public static final String FREELOOK = "freelook";
    public static final String MOD_MENU = "mod_menu";

    /** Every module owned by InbuiltModManager, in stable config-key form. */
    private static final String[] ALL_IDS = {
            MOD_MENU, QUICK_DROP, HOTBAR_ONE, HOTBAR_TWO, HOTBAR_THREE, HOTBAR_FOUR,
            HOTBAR_FIVE, HOTBAR_SIX, HOTBAR_SEVEN, HOTBAR_EIGHT, HOTBAR_NINE,
            CAMERA_PERSPECTIVE, TOGGLE_HUD, AUTO_SPRINT, ZOOM, FPS_DISPLAY, DEBUG_MENU, CPS_DISPLAY,
            DISABLE_VSYNC, ARMOR_HUD, THIRD_PERSON_NAMETAG, MOTION_BLUR, NO_FOG, FULLBRIGHT,
            FORCE_GLOBAL_RP, INGAME_PACK_SWITCHER, FORCE_CLOSE_ORE_UI, NO_PARTICLES, NO_FLIPBOOK,
            NO_SHADOWS, BLOCK_OUTLINE, NO_WEATHER, NO_STARS, NO_SUN_MOON,
            NAMETAG_COLOR, HIT_COLOR, FOG_COLOR, SHADOW_COLOR_OVERRIDE,
            KEYSTROKES, SKIN_LAYERS, VIA, FREELOOK
    };

    public static String[] allIds() {
        return ALL_IDS.clone();
    }

    public static boolean isUnViableTweaks(String id) {
        return NO_PARTICLES.equals(id) || NO_FLIPBOOK.equals(id) || NO_SHADOWS.equals(id)
                || BLOCK_OUTLINE.equals(id) || NO_WEATHER.equals(id) || NO_STARS.equals(id)
                || NO_SUN_MOON.equals(id) || NAMETAG_COLOR.equals(id)
                || HIT_COLOR.equals(id) || FOG_COLOR.equals(id)
                || SHADOW_COLOR_OVERRIDE.equals(id);
    }

    public static boolean isUnViableTweaksSetting(String id) {
        return BLOCK_OUTLINE.equals(id) || NAMETAG_COLOR.equals(id) || HIT_COLOR.equals(id)
                || FOG_COLOR.equals(id) || SHADOW_COLOR_OVERRIDE.equals(id);
    }

    /** Mods owned by the Modules screen, rather than the Touch Modules screen. */
    public static boolean isModulesScreenMod(String id) {
        return NO_FOG.equals(id) || FULLBRIGHT.equals(id) || FORCE_GLOBAL_RP.equals(id)
                || DISABLE_VSYNC.equals(id) || INGAME_PACK_SWITCHER.equals(id) || ARMOR_HUD.equals(id)
                || THIRD_PERSON_NAMETAG.equals(id)
                || isUnViableTweaks(id);
    }

    public static boolean hasModuleSettings(String id) {
        return AUTO_SPRINT.equals(id) || ZOOM.equals(id) || MOTION_BLUR.equals(id)
                || ARMOR_HUD.equals(id) || isUnViableTweaksSetting(id);
    }

    private ModIds() {}
}
