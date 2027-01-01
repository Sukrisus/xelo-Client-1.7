package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.view.MotionEvent;
import android.view.KeyEvent;

import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModSizeStore;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.AutoSprintOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.CameraPerspectiveOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.CpsDisplayOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.FpsDisplayOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.ModMenuOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.QuickDropOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.HotbarOneOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.ToggleHudOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.ZoomOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.KeystrokesOverlay;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FreeLookMod;

import java.util.ArrayList;
import java.util.List;

public class InbuiltOverlayManager {
    private static volatile InbuiltOverlayManager instance;
    private final Activity activity;
    private final List<Object> overlays = new ArrayList<>();
    private final InbuiltModManager modManager;
    private static final int SPACING = 70;
    private static final int START_X = 50;
    private QuickDropOverlay quickDropOverlay;
    private HotbarOneOverlay hotbarOneOverlay;
    private HotbarTwoOverlay   hotbarTwoOverlay;
    private HotbarThreeOverlay hotbarThreeOverlay;
    private HotbarFourOverlay  hotbarFourOverlay;
    private HotbarFiveOverlay  hotbarFiveOverlay;
    private HotbarSixOverlay   hotbarSixOverlay;
    private HotbarSevenOverlay hotbarSevenOverlay;
    private HotbarEightOverlay hotbarEightOverlay;
    private HotbarNineOverlay  hotbarNineOverlay;
    private CameraPerspectiveOverlay cameraPerspectiveOverlay;
    private ToggleHudOverlay toggleHudOverlay;
    private AutoSprintOverlay autoSprintOverlay;
    private ZoomOverlay zoomOverlay;
    private FpsDisplayOverlay fpsDisplayOverlay;
    private CpsDisplayOverlay cpsDisplayOverlay;
    private KeystrokesOverlay keystrokesOverlay;
    private ModMenuOverlay modMenuOverlay;
    private boolean modMenuOpen = false;
    private boolean customizeOpen = false;

    public InbuiltOverlayManager(Activity activity) {
        this.activity = activity;
        this.modManager = InbuiltModManager.getInstance(activity);
        instance = this;
    }

    public boolean handleKeyEvent(int keyCode, int action) {
        if (keystrokesOverlay != null) {
            // Observe first; a menu must not leave the HUD with stale key state.
            keystrokesOverlay.handleKeyEvent(keyCode, action);
        }
        if (!isGameplayInputEnabled()) return false;
        boolean zoomEnabled = modManager.isModAdded(ModIds.ZOOM);
        if (!zoomEnabled || zoomOverlay == null) {
            return false;
        }
        int zoomKeybind = modManager.getZoomKeybind();
        if (keyCode == zoomKeybind) {
            if (action == android.view.KeyEvent.ACTION_DOWN) {
                zoomOverlay.onKeyDown();
                return true;
            } else if (action == android.view.KeyEvent.ACTION_UP) {
                zoomOverlay.onKeyUp();
                return true;
            }
        }
        return false;
    }

    public boolean handleScrollEvent(float scrollDelta) {
        if (!isGameplayInputEnabled()) return false;
        if (zoomOverlay != null && zoomOverlay.isZooming()) {
            zoomOverlay.onScroll(scrollDelta);
            return true;
        }
        return false;
    }

    public boolean handleTouchEvent(MotionEvent event) {
        if (keystrokesOverlay != null) keystrokesOverlay.handleTouchEvent(event);
        if (!isGameplayInputEnabled()) return false;
        if (cpsDisplayOverlay != null) {
            return cpsDisplayOverlay.handleTouchEvent(event);
        }
        return false;
    }

    public boolean handleMouseEvent(MotionEvent event) {
        if (keystrokesOverlay != null) keystrokesOverlay.handleMouseEvent(event);
        if (!isGameplayInputEnabled()) return false;
        if (cpsDisplayOverlay != null) {
            return cpsDisplayOverlay.handleMouseEvent(event);
        }
        return false;
    }

    public ZoomOverlay getZoomOverlay() {
        return zoomOverlay;
    }

    public ModMenuOverlay getModMenuOverlay() {
        return modMenuOverlay;
    }

    public static InbuiltOverlayManager getInstance() {
        InbuiltOverlayManager current = instance;
        if (current != null && (current.activity.isFinishing() || current.activity.isDestroyed())) {
            instance = null;
            return null;
        }
        return current;
    }

    private int[] getStartPosition(String modId, int defaultX, int defaultY) {
        InbuiltModSizeStore store = InbuiltModSizeStore.getInstance();
        float savedX = store.getPositionX(modId);
        float savedY = store.getPositionY(modId);
        int x = savedX >= 0f ? (int) savedX : defaultX;
        int y = savedY >= 0f ? (int) savedY : defaultY;
        return new int[]{x, y};
    }

    public void showEnabledOverlays() {
        if (modMenuOpen || customizeOpen) {
            hideAllOverlays();
            return;
        }
        for (Object overlay : new ArrayList<>(overlays)) {
            if (overlay instanceof BaseOverlayButton) {
                ((BaseOverlayButton) overlay).hide();
            } else {
                try {
                    overlay.getClass().getMethod("hide").invoke(overlay);
                } catch (Exception ignored) {}
            }
        }
        overlays.clear();
        int nextY = 150;

        if (modManager.isModAdded(ModIds.MOD_MENU)) {
            if (modMenuOverlay == null) modMenuOverlay = new ModMenuOverlay(activity);
            int[] menuPos = getStartPosition(ModIds.MOD_MENU, START_X, 10);
            modMenuOverlay.showImmediate(menuPos[0], menuPos[1]);
            overlays.add(modMenuOverlay);
            nextY += SPACING;
        }

        if (modManager.isModAdded(ModIds.QUICK_DROP)) {
            int[] pos = getStartPosition(ModIds.QUICK_DROP, START_X, nextY);
            if (quickDropOverlay == null) quickDropOverlay = new QuickDropOverlay(activity);
            quickDropOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(quickDropOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.CAMERA_PERSPECTIVE)) {
            int[] pos = getStartPosition(ModIds.CAMERA_PERSPECTIVE, START_X, nextY);
            if (cameraPerspectiveOverlay == null) cameraPerspectiveOverlay = new CameraPerspectiveOverlay(activity);
            cameraPerspectiveOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(cameraPerspectiveOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.TOGGLE_HUD)) {
            int[] pos = getStartPosition(ModIds.TOGGLE_HUD, START_X, nextY);
            if (toggleHudOverlay == null) toggleHudOverlay = new ToggleHudOverlay(activity);
            toggleHudOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(toggleHudOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.HOTBAR_ONE)) {
            int[] pos = getStartPosition(ModIds.HOTBAR_ONE, START_X, nextY);

            if (hotbarOneOverlay == null)
                hotbarOneOverlay = new HotbarOneOverlay(activity);
            
            hotbarOneOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(hotbarOneOverlay);
            nextY += SPACING;
        }
        
if (modManager.isModAdded(ModIds.HOTBAR_TWO)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_TWO, START_X, nextY);
    if (hotbarTwoOverlay == null) hotbarTwoOverlay = new HotbarTwoOverlay(activity);
    hotbarTwoOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarTwoOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_THREE)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_THREE, START_X, nextY);
    if (hotbarThreeOverlay == null) hotbarThreeOverlay = new HotbarThreeOverlay(activity);
    hotbarThreeOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarThreeOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_FOUR)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_FOUR, START_X, nextY);
    if (hotbarFourOverlay == null) hotbarFourOverlay = new HotbarFourOverlay(activity);
    hotbarFourOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarFourOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_FIVE)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_FIVE, START_X, nextY);
    if (hotbarFiveOverlay == null) hotbarFiveOverlay = new HotbarFiveOverlay(activity);
    hotbarFiveOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarFiveOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_SIX)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_SIX, START_X, nextY);
    if (hotbarSixOverlay == null) hotbarSixOverlay = new HotbarSixOverlay(activity);
    hotbarSixOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarSixOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_SEVEN)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_SEVEN, START_X, nextY);
    if (hotbarSevenOverlay == null) hotbarSevenOverlay = new HotbarSevenOverlay(activity);
    hotbarSevenOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarSevenOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_EIGHT)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_EIGHT, START_X, nextY);
    if (hotbarEightOverlay == null) hotbarEightOverlay = new HotbarEightOverlay(activity);
    hotbarEightOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarEightOverlay);
    nextY += SPACING;
}
if (modManager.isModAdded(ModIds.HOTBAR_NINE)) {
    int[] pos = getStartPosition(ModIds.HOTBAR_NINE, START_X, nextY);
    if (hotbarNineOverlay == null) hotbarNineOverlay = new HotbarNineOverlay(activity);
    hotbarNineOverlay.showImmediate(pos[0], pos[1]);
    overlays.add(hotbarNineOverlay);
    nextY += SPACING;
}
        if (modManager.isModAdded(ModIds.AUTO_SPRINT)) {
            int[] pos = getStartPosition(ModIds.AUTO_SPRINT, START_X, nextY);
            if (autoSprintOverlay == null) autoSprintOverlay = new AutoSprintOverlay(activity, modManager.getAutoSprintKey());
            autoSprintOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(autoSprintOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.ZOOM)) {
            if (zoomOverlay == null) zoomOverlay = new ZoomOverlay(activity);
            zoomOverlay.initializeForKeyboard();
            int[] pos = getStartPosition(ModIds.ZOOM, START_X, nextY);
            zoomOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(zoomOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.FPS_DISPLAY)) {
            int[] pos = getStartPosition(ModIds.FPS_DISPLAY, START_X, nextY);
            if (fpsDisplayOverlay == null) fpsDisplayOverlay = new FpsDisplayOverlay(activity);
            fpsDisplayOverlay.show(pos[0], pos[1]);
            overlays.add(fpsDisplayOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.CPS_DISPLAY)) {
            int[] pos = getStartPosition(ModIds.CPS_DISPLAY, START_X, nextY);
            if (cpsDisplayOverlay == null) cpsDisplayOverlay = new CpsDisplayOverlay(activity);
            cpsDisplayOverlay.show(pos[0], pos[1]);
            overlays.add(cpsDisplayOverlay);
            nextY += SPACING;
        }
        if (modManager.isModAdded(ModIds.KEYSTROKES)) {
            int[] pos = getStartPosition(ModIds.KEYSTROKES, START_X, nextY);
            if (keystrokesOverlay == null) keystrokesOverlay = new KeystrokesOverlay(activity);
            keystrokesOverlay.showImmediate(pos[0], pos[1]);
            overlays.add(keystrokesOverlay);
            nextY += SPACING;
        }
    }

    public void hideAllOverlays() {
        for (Object overlay : new ArrayList<>(overlays)) {
            if (overlay instanceof BaseOverlayButton) {
                ((BaseOverlayButton) overlay).hide();
            } else {
                try {
                    overlay.getClass().getMethod("hide").invoke(overlay);
                } catch (Exception ignored) {}
            }
        }
        overlays.clear();
    }

    public void tick() {
        for (Object overlay : overlays) {
            if (overlay instanceof BaseOverlayButton) {
                ((BaseOverlayButton) overlay).tick();
            }
        }
    }

    private boolean isNativeEffectMod(String modId) {
        // setModEnabled() applies these patches directly. Do not apply the whole
        // patch set again after a name tag or visual-effect toggle.
        return ModIds.THIRD_PERSON_NAMETAG.equals(modId) || ModIds.MOTION_BLUR.equals(modId)
                || ModIds.NO_FOG.equals(modId) || ModIds.FULLBRIGHT.equals(modId)
                || ModIds.FORCE_GLOBAL_RP.equals(modId) || ModIds.ARMOR_HUD.equals(modId)
                || ModIds.isUnViableTweaks(modId);
    }

    public void toggleMod(String modId) {
        final boolean targetEnabled = !modManager.isModAdded(modId);
        if (!modManager.setModEnabled(modId, targetEnabled)) {
            android.widget.Toast.makeText(activity, modId
                    + " could not be applied. See the autosaved logcat for details.",
                    android.widget.Toast.LENGTH_LONG).show();
            showEnabledOverlays();
            return;
        }
        if (!isNativeEffectMod(modId)) modManager.applyAllPatches(activity);
        if (targetEnabled && ModIds.FREELOOK.equals(modId) && !FreeLookMod.setEnabled(true)) {
            android.widget.Toast.makeText(activity, "FreeLook needs Minecraft 1.26.71 (64-bit).",
                    android.widget.Toast.LENGTH_LONG).show();
        }
        if (targetEnabled && ModIds.SKIN_LAYERS.equals(modId) && !modManager.applySkinLayers()) {
            android.widget.Toast.makeText(activity, "3D Skin Layers needs Minecraft 1.26.66.1, 1.26.70.3 or 1.26.71.1 (64-bit).",
                    android.widget.Toast.LENGTH_LONG).show();
        }
        showEnabledOverlays();
    }

    public void refreshPositions() {
        showEnabledOverlays();
    }

    private void updateNativeRenderSuspension() {
        modManager.setNativeRenderSuspended(modMenuOpen || customizeOpen);
    }

    public void hideForModMenu() {
        modMenuOpen = true;
        updateNativeRenderSuspension();
        hideAllOverlays();
    }

    public void showAfterModMenu() {
        modMenuOpen = false;
        updateNativeRenderSuspension();
        if (customizeOpen) hideAllOverlays();
        else showEnabledOverlays();
    }

    public void hideForCustomize() {
        customizeOpen = true;
        updateNativeRenderSuspension();
        hideAllOverlays();
    }

    public void showAfterCustomize() {
        customizeOpen = false;
        updateNativeRenderSuspension();
        if (modMenuOpen) hideAllOverlays();
        else showEnabledOverlays();
    }

    public boolean isGameplayInputEnabled() {
        return !modMenuOpen && !customizeOpen;
    }

    public void clearInputState() {
        if (keystrokesOverlay != null) keystrokesOverlay.clearInputState();
        if (zoomOverlay != null) zoomOverlay.clearInputState();
    }

    public void updatePosition(String modId, float x, float y) {
        // Position writes are editor commits only. Do not rebuild live overlays or
        // interrupt a gameplay tap/hold while a position is being changed.
        InbuiltModSizeStore.getInstance().setPositionX(modId, x);
        InbuiltModSizeStore.getInstance().setPositionY(modId, y);
    }

    public void enableAllMods() {
        String[] allIds = {
            ModIds.MOD_MENU, ModIds.QUICK_DROP, ModIds.CAMERA_PERSPECTIVE, ModIds.TOGGLE_HUD,
            ModIds.AUTO_SPRINT, ModIds.ZOOM, ModIds.FPS_DISPLAY, ModIds.CPS_DISPLAY,
            ModIds.ARMOR_HUD, ModIds.THIRD_PERSON_NAMETAG, ModIds.MOTION_BLUR, ModIds.NO_FOG,
            ModIds.FULLBRIGHT, ModIds.FORCE_GLOBAL_RP, ModIds.NO_PARTICLES, ModIds.NO_FLIPBOOK,
            ModIds.NO_SHADOWS, ModIds.BLOCK_OUTLINE, ModIds.NO_WEATHER, ModIds.NO_STARS,
            ModIds.NO_SUN_MOON, ModIds.NAMETAG_COLOR, ModIds.SHADOW_COLOR_OVERRIDE,
            ModIds.KEYSTROKES, ModIds.FREELOOK, ModIds.SKIN_LAYERS,
            ModIds.HOTBAR_ONE, ModIds.HOTBAR_TWO, ModIds.HOTBAR_THREE, ModIds.HOTBAR_FOUR,
            ModIds.HOTBAR_FIVE, ModIds.HOTBAR_SIX, ModIds.HOTBAR_SEVEN, ModIds.HOTBAR_EIGHT,
            ModIds.HOTBAR_NINE,
        };
        modManager.setAllModsEnabled(allIds, true);
        showEnabledOverlays();
    }

    public void disableAllMods() {
        String[] allIds = {
            ModIds.MOD_MENU, ModIds.QUICK_DROP, ModIds.CAMERA_PERSPECTIVE, ModIds.TOGGLE_HUD,
            ModIds.AUTO_SPRINT, ModIds.ZOOM, ModIds.FPS_DISPLAY, ModIds.CPS_DISPLAY,
            ModIds.ARMOR_HUD, ModIds.THIRD_PERSON_NAMETAG, ModIds.MOTION_BLUR, ModIds.NO_FOG,
            ModIds.FULLBRIGHT, ModIds.FORCE_GLOBAL_RP, ModIds.NO_PARTICLES, ModIds.NO_FLIPBOOK,
            ModIds.NO_SHADOWS, ModIds.BLOCK_OUTLINE, ModIds.NO_WEATHER, ModIds.NO_STARS,
            ModIds.NO_SUN_MOON, ModIds.NAMETAG_COLOR, ModIds.SHADOW_COLOR_OVERRIDE,
            ModIds.KEYSTROKES, ModIds.FREELOOK, ModIds.SKIN_LAYERS,
            ModIds.HOTBAR_ONE, ModIds.HOTBAR_TWO, ModIds.HOTBAR_THREE, ModIds.HOTBAR_FOUR,
            ModIds.HOTBAR_FIVE, ModIds.HOTBAR_SIX, ModIds.HOTBAR_SEVEN, ModIds.HOTBAR_EIGHT,
            ModIds.HOTBAR_NINE,
        };
        modManager.setAllModsEnabled(allIds, false);
        showEnabledOverlays();
    }
}
