package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;
import android.widget.ImageButton;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.ZoomMod;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.dialogs.ButtonStyleDialog;

public class ZoomOverlay extends BaseOverlayButton {

    private static final String TAG = "ZoomOverlay";
    private static final long HOLD_THRESHOLD_MS = 150;

    private boolean isZooming = false;
    private boolean initialized = false;
    private boolean initializationScheduled = false;
    private boolean isHolding = false;
    private boolean lastInWorldState = false;

    private final Handler handler = new Handler(Looper.getMainLooper());

    private final Runnable initializationRunnable = () -> {
        initializationScheduled = false;
        if (initialized || !hasAttachedOverlay()) return;
        try {
            if (ZoomMod.init()) {
                initialized = true;
                applyZoomLevel();
                Log.i(TAG, "Zoom native initialized successfully");
            } else {
                Log.e(TAG, "Failed to initialize zoom native");
            }
        } catch (LinkageError | RuntimeException error) {
            initialized = false;
            Log.e(TAG, "Zoom native became unavailable", error);
        }
    };

    private final Runnable holdRunnable = () -> {
        if (!initialized || !hasAttachedOverlay()) {
            isHolding = false;
            return;
        }
        isHolding = true;
        if (!isZooming) {
            isZooming = true;
            applyZoomLevel();
            ZoomMod.nativeOnKeyDown();
            updateButtonState(true);
        }
    };

    private final Runnable worldPoller = new Runnable() {
        @Override
        public void run() {
            if (!hasAttachedOverlay()) return;
            boolean inWorld = isHudClear();
            if (inWorld != lastInWorldState) {
                lastInWorldState = inWorld;
                if (inWorld) {
                    showInWorld();
                } else {
                    hideOutOfWorld();
                }
            }
            handler.postDelayed(this, 50);
        }
    };

    public ZoomOverlay(Activity activity) {
        super(activity);
    }

    @Override
    protected String getModId() {
        return ModIds.ZOOM;
    }

    @Override
    protected int getIconResource() {
        boolean usePng = ButtonStyleDialog.isUsingPng(activity, ModIds.ZOOM);
        return usePng ? R.drawable.ic_zoom_selector : R.drawable.ic_zoom;
    }

    @Override
    public void show(int startX, int startY) {
        if (!initialized) {
            initializeNative();
        }
        super.show(startX, startY);
    }

    public void initializeForKeyboard() {
        if (!initialized) {
            initializeNative();
        }
    }

    @Override
    public void showImmediate(int startX, int startY) {
        initializeForKeyboard();
        super.showImmediate(startX, startY);
    }

    private void initializeNative() {
        if (initialized || initializationScheduled || activity.isFinishing() || activity.isDestroyed()) return;
        initializationScheduled = true;
        handler.postDelayed(initializationRunnable, 1000);
    }

    private boolean hasAttachedOverlay() {
        return overlayView != null && overlayView.isAttachedToWindow()
                && !activity.isFinishing() && !activity.isDestroyed();
    }

    private void applyZoomLevel() {
        if (!initialized) return;
        int zoomPercent = InbuiltModManager.getInstance(activity).getZoomLevel();
        float normalFov = 70.0f;
        float minimumFov = 10.0f;
        float zoomLevel = normalFov - (normalFov - minimumFov) * zoomPercent / 100.0f;
        ZoomMod.nativeSetZoomLevel(zoomLevel);
    }

    /** Reapplies the saved amount without changing zoom or input state. */
    public void updateZoomLevel() {
        applyZoomLevel();
    }

    private boolean isHoldModeEnabled() {
        return InbuiltModManager.getInstance(activity).getZoomHoldMode();
    }

    @Override
    protected void onTouchDown(MotionEvent event) {
        if (!isHoldModeEnabled() || !initialized) return;
        isHolding = false;
        handler.postDelayed(holdRunnable, HOLD_THRESHOLD_MS);
    }

    @Override
    protected void onTouchUp(MotionEvent event, boolean wasDragging) {
        if (!isHoldModeEnabled()) return;
        handler.removeCallbacks(holdRunnable);
        if (wasDragging) {
            if (isHolding && isZooming) {
                isZooming = false;
                ZoomMod.nativeOnKeyUp();
                updateButtonState(false);
            }
            isHolding = false;
            return;
        }
        if (isHolding) {
            if (isZooming) {
                isZooming = false;
                ZoomMod.nativeOnKeyUp();
                updateButtonState(false);
            }
            isHolding = false;
        }
    }

    @Override
    protected void onTouchCancel(MotionEvent event) {
        if (!isHoldModeEnabled()) return;
        handler.removeCallbacks(holdRunnable);
        if (isHolding && isZooming) {
            isZooming = false;
            ZoomMod.nativeOnKeyUp();
            updateButtonState(false);
        }
        isHolding = false;
    }

    @Override
    protected void onDragStarted() {
        if (!isHoldModeEnabled()) return;
        handler.removeCallbacks(holdRunnable);
        if (isHolding && isZooming) {
            isZooming = false;
            ZoomMod.nativeOnKeyUp();
            updateButtonState(false);
        }
        isHolding = false;
    }

    @Override
    protected void onButtonClick() {
        if (!isHoldModeEnabled()) {
            toggleZoom();
        }
    }

    @Override
    protected void onOverlayViewCreated(ImageButton btn) {
        applyIconPadding(btn);
        handler.removeCallbacks(worldPoller);
        lastInWorldState = isHudClear();
        if (!lastInWorldState) {
            hideOutOfWorld();
        }
        handler.post(worldPoller);
    }

    public void onKeyDown() {
        if (!initialized) {
            Log.w(TAG, "Zoom not initialized yet");
            return;
        }
        if (isZooming) return;
        isZooming = true;
        applyZoomLevel();
        ZoomMod.nativeOnKeyDown();
        updateButtonState(true);
    }

    public void onKeyUp() {
        if (!initialized || !isZooming) return;
        isZooming = false;
        ZoomMod.nativeOnKeyUp();
        updateButtonState(false);
    }

    private void toggleZoom() {
        if (!initialized) {
            Log.w(TAG, "Zoom not initialized yet");
            return;
        }
        isZooming = !isZooming;
        if (isZooming) {
            applyZoomLevel();
            ZoomMod.nativeOnKeyDown();
            updateButtonState(true);
        } else {
            ZoomMod.nativeOnKeyUp();
            updateButtonState(false);
        }
    }

    private void applyIconPadding(ImageButton btn) {
        boolean usePng = ButtonStyleDialog.isUsingPng(activity, ModIds.ZOOM);
        int p = usePng ? 0 : dpToPx(6);
        btn.setPadding(p, p, p, p);
    }

    private int dpToPx(int dp) {
        return Math.round(dp * activity.getResources().getDisplayMetrics().density);
    }

    private void updateButtonState(boolean active) {
        if (overlayView != null) {
            ImageButton btn = overlayView.findViewById(R.id.mod_overlay_button);
            if (btn != null) {
                boolean usePng = ButtonStyleDialog.isUsingPng(activity, ModIds.ZOOM);
                btn.setActivated(active);
                btn.setAlpha(getButtonAlpha() * (active ? 1.1f : 1.0f));
                if (usePng) {
                    btn.setBackgroundResource(R.drawable.bg_overlay_button_png);
                } else {
                    btn.setBackgroundResource(active ? R.drawable.bg_overlay_button_active : R.drawable.bg_overlay_button);
                }
            }
        }
    }

    private void hideOutOfWorld() {
        if (overlayView == null) return;
        activity.runOnUiThread(() -> {
            if (!hasAttachedOverlay()) return;
            overlayView.setVisibility(View.GONE);
            handler.removeCallbacks(holdRunnable);
            if (isZooming && initialized) {
                isZooming = false;
                ZoomMod.nativeOnKeyUp();
                updateButtonState(false);
            }
            isHolding = false;
        });
    }

    private void showInWorld() {
        if (overlayView == null) return;
        activity.runOnUiThread(() -> {
            if (hasAttachedOverlay()) overlayView.setVisibility(View.VISIBLE);
        });
    }

    public void onScroll(float delta) {
        if (initialized && isZooming) {
            ZoomMod.nativeOnScroll(delta);
        }
    }

    /** Releases transient input without removing the overlay from the screen. */
    public void clearInputState() {
        handler.removeCallbacks(holdRunnable);
        if (isZooming && initialized) {
            try {
                ZoomMod.nativeOnKeyUp();
            } catch (LinkageError | RuntimeException error) {
                Log.e(TAG, "Could not release Zoom input", error);
            }
            updateButtonState(false);
        }
        isZooming = false;
        isHolding = false;
    }

    @Override
    public void hide() {
        handler.removeCallbacks(initializationRunnable);
        initializationScheduled = false;
        handler.removeCallbacks(worldPoller);
        clearInputState();
        super.hide();
    }

    public void destroy() {
        handler.removeCallbacks(holdRunnable);
        handler.removeCallbacks(worldPoller);
        hide();
    }

    public boolean isZooming() {
        return isZooming;
    }

    public boolean isInitialized() {
        return initialized;
    }
}
