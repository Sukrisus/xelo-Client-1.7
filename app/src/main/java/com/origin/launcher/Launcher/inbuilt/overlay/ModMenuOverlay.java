package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.view.View;
import android.widget.ImageButton;

import com.origin.launcher.dialogs.ModMenuDialog;
import com.origin.launcher.R;

public class ModMenuOverlay extends BaseOverlayButton {

    private ModMenuDialog dialog;
    private volatile boolean lastPauseState = false;
    private volatile boolean destroyed = false;
    private boolean dismissingDialog = false;

    public ModMenuOverlay(Activity activity) {
        super(activity);
    }

    @Override
    protected String getModId() {
        return "mod_menu";
    }

    @Override
    protected int getIconResource() {
        return R.drawable.ic_modmenu;
    }

    @Override
    protected void onOverlayViewCreated(ImageButton btn) {
        btn.setBackgroundResource(R.drawable.round_button_bg);
        if (destroyed) {
            hideOverlay();
            return;
        }
        lastPauseState = isPauseVisible();
        if (lastPauseState) {
            showOverlay();
        } else {
            hideOverlay();
            dismissDialog();
        }
    }

    @Override
    public void show(int startX, int startY) {
        if (!destroyed) super.show(startX, startY);
    }

    @Override
    public void showImmediate(int startX, int startY) {
        if (!destroyed) super.showImmediate(startX, startY);
    }

    @Override
    protected void onButtonClick() {
        if (dialog != null && dialog.isShowing()) {
            dialog.playNormalClick();
            dialog.hide();
            return;
        }
        if (!lastPauseState || !isPauseVisible()) {
            onPauseScreenChanged(false);
            return;
        }
        if (dialog != null) dialog.hide();
        dialog = new ModMenuDialog(activity);
        dialog.show();
    }

    /** Called by the native pause-screen callback on Android's main thread. */
    public void onPauseScreenChanged(boolean open) {
        if (destroyed) return;
        // A queued callback can be stale after a rapid close/reopen. Re-read the
        // native state and ignore it rather than dismissing a newer dialog.
        boolean paused = isPauseVisible();
        if (paused != open) return;
        if (paused != lastPauseState) {
            lastPauseState = paused;
            if (paused) {
                showOverlay();
            } else {
                hideOverlay();
            }
        }
        if (!paused) dismissDialog();
    }

    @Override
    public void tick() {
        if (destroyed) return;
        boolean paused = isPauseVisible();
        if (paused != lastPauseState) {
            // Native ticks can run on the game thread; dialogs and WindowManager
            // view changes must remain on Android's main thread.
            activity.runOnUiThread(() -> onPauseScreenChanged(paused));
        }
    }

    private void showOverlay() {
        if (!lastPauseState || overlayView == null
                || activity.isFinishing() || activity.isDestroyed()) return;
        ImageButton btn = overlayView.findViewById(R.id.mod_overlay_button);
        if (btn != null) {
            activity.runOnUiThread(() -> {
                if (!destroyed && lastPauseState && overlayView != null) {
                    btn.setVisibility(View.VISIBLE);
                }
            });
        }
    }

    private void hideOverlay() {
        if (overlayView == null) return;
        ImageButton btn = overlayView.findViewById(R.id.mod_overlay_button);
        if (btn != null) {
            activity.runOnUiThread(() -> {
                if (overlayView != null) btn.setVisibility(View.GONE);
            });
        }
    }

    private void dismissDialog() {
        // ModMenuDialog.hide() also closes its customization editor when needed.
        // Do not gate this on the button's visibility: the button is deliberately
        // hidden while the dialog itself is open.
        if (dialog == null || dismissingDialog) return;
        dismissingDialog = true;
        try {
            dialog.hide();
        } finally {
            dismissingDialog = false;
        }
    }

    public void destroy() {
        destroyed = true;
        dismissDialog();
        hide();
    }
}
