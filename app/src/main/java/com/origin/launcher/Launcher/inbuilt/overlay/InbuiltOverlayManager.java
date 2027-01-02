package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.MotionEvent;
import android.view.KeyEvent;

import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModSizeStore;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.overlay.AutoSprintOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.CameraPerspectiveOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.CpsDisplayOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.DebugMenuOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.FpsDisplayOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.ModMenuOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.QuickDropOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.HotbarOneOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.ToggleHudOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.ZoomOverlay;
import com.origin.launcher.Launcher.inbuilt.overlay.KeystrokesOverlay;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FreeLookMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ModMenuBlurMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.XeloCore;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

public class InbuiltOverlayManager {
    private static final String TAG = "XeloOverlays";
    private static volatile InbuiltOverlayManager instance;
    private final Activity activity;
    private final Handler screenHandler = new Handler(Looper.getMainLooper());
    private final List<Object> overlays = new CopyOnWriteArrayList<>();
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
    private DebugMenuOverlay debugMenuOverlay;
    private CpsDisplayOverlay cpsDisplayOverlay;
    private KeystrokesOverlay keystrokesOverlay;
    private ModMenuOverlay modMenuOverlay;
    private boolean modMenuOpen = false;
    private boolean customizeOpen = false;
    private volatile boolean screenHudOpen = false;
    private volatile boolean screenPauseOpen = false;
    private volatile boolean screenRefreshPending = false;
    private volatile boolean screenStateInitialized = false;
    private volatile boolean screenDisplayVisible = false;
    private boolean f3Down = false;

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
        if (debugMenuOverlay != null && modManager.isModAdded(ModIds.DEBUG_MENU)
                && keyCode == KeyEvent.KEYCODE_F3) {
            if (action == KeyEvent.ACTION_DOWN) {
                // dispatchKeyEvent can deliver repeated DOWN events while held.
                if (!f3Down) {
                    f3Down = true;
                    debugMenuOverlay.toggle();
                }
                return true;
            }
            if (action == KeyEvent.ACTION_UP) {
                f3Down = false;
                return true;
            }
        }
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
        boolean displayVisible = updateNativeRenderSuspension();
        hideAllOverlays();
        if (modMenuOpen || customizeOpen || !displayVisible) return;

        int nextY = 150;

        // The mod-menu control stays available on pause, but is hidden by
        // ModMenuOverlay in the normal HUD.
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
        if (modManager.isModAdded(ModIds.DEBUG_MENU)) {
            if (debugMenuOverlay == null) debugMenuOverlay = new DebugMenuOverlay(activity);
            debugMenuOverlay.show(0, 0);
            overlays.add(debugMenuOverlay);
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

    /** Coalesces native callbacks and ticks onto one current-state UI pass. */
    public void requestScreenStateChanged() {
        if (screenRefreshPending) return;
        screenRefreshPending = true;
        screenHandler.post(() -> {
            screenRefreshPending = false;
            onScreenStateChanged();
        });
    }

    /** Re-reads the native screen state after a controller transition. */
    public void onScreenStateChanged() {
        if (activity.isFinishing() || activity.isDestroyed()) return;
        final boolean currentHudOpen = XeloCore.isHudScreenSafe();
        final boolean currentPauseOpen = XeloCore.isPauseVisibleSafe();
        final boolean displayVisible = XeloCore.shouldShowDisplayModules(
                currentHudOpen, currentPauseOpen);
        final boolean wasInitialized = screenStateInitialized;
        final boolean wasDisplayVisible = screenDisplayVisible;
        final boolean stateChanged = !wasInitialized
                || currentHudOpen != screenHudOpen
                || currentPauseOpen != screenPauseOpen;

        screenHudOpen = currentHudOpen;
        screenPauseOpen = currentPauseOpen;
        screenStateInitialized = true;
        screenDisplayVisible = displayVisible;
        if (stateChanged || displayVisible != wasDisplayVisible) {
            Log.i(TAG, "Screen state hud=" + currentHudOpen + " pause=" + currentPauseOpen
                    + " display=" + displayVisible + " overlays=" + overlays.size());
        }
        modManager.setNativeRenderSuspended(
                !displayVisible || modMenuOpen || customizeOpen);

        if (!displayVisible || modMenuOpen || customizeOpen) {
            // Also hide when the state did not change: a previous queued show
            // must not survive a transition to a non-HUD screen.
            hideAllOverlays();
            return;
        }
        // Pause and HUD share the same display state. Keep existing views alive
        // across that transition instead of hiding and recreating them.
        if (!wasInitialized || !wasDisplayVisible || stateChanged && overlays.isEmpty()) {
            showEnabledOverlays();
        }
    }

    public void tick() {
        boolean currentHudOpen = XeloCore.isHudScreenSafe();
        boolean currentPauseOpen = XeloCore.isPauseVisibleSafe();
        if (!screenStateInitialized
                || currentHudOpen != screenHudOpen
                || currentPauseOpen != screenPauseOpen) {
            // Native ticks can run on the game thread; WindowManager changes
            // must remain on Android's main thread.
            requestScreenStateChanged();
            return;
        }
        for (Object overlay : new ArrayList<>(overlays)) {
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
                || ModIds.DISABLE_VSYNC.equals(modId) || ModIds.FORCE_GLOBAL_RP.equals(modId)
                || ModIds.INGAME_PACK_SWITCHER.equals(modId) || ModIds.ARMOR_HUD.equals(modId)
                || ModIds.DEBUG_MENU.equals(modId) || ModIds.HANDEDNESS.equals(modId)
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

    private boolean updateNativeRenderSuspension() {
        // Native display modules follow the same HUD-or-pause rule as the Java
        // overlays. In particular, pause must not freeze the FPS sampler, while
        // start/play and other non-HUD screens suspend native rendering.
        screenHudOpen = XeloCore.isHudScreenSafe();
        screenPauseOpen = XeloCore.isPauseVisibleSafe();
        screenStateInitialized = true;
        boolean displayVisible = XeloCore.shouldShowDisplayModules(
                screenHudOpen, screenPauseOpen);
        screenDisplayVisible = displayVisible;
        modManager.setNativeRenderSuspended(!displayVisible || modMenuOpen || customizeOpen);
        return displayVisible;
    }

    public void hideForModMenu() {
        boolean wasOpen = modMenuOpen;
        modMenuOpen = true;
        updateNativeRenderSuspension();
        if (!wasOpen) {
            ModMenuBlurMod.setAmount(modManager.getModMenuBlurAmount());
            ModMenuBlurMod.setMenuOpen(true);
        }
        hideAllOverlays();
    }

    public void showAfterModMenu() {
        modMenuOpen = false;
        updateNativeRenderSuspension();
        ModMenuBlurMod.setMenuOpen(false);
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
        f3Down = false;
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
        modManager.setAllModsEnabled(ModIds.allIds(), true);
        showEnabledOverlays();
    }

    public void disableAllMods() {
        modManager.setAllModsEnabled(ModIds.allIds(), false);
        showEnabledOverlays();
    }
}
