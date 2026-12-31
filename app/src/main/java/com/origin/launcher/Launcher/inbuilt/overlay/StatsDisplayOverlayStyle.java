package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.view.View;
import android.widget.TextView;

import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;

/** Applies the customize-screen size and opacity values to a stats counter. */
final class StatsDisplayOverlayStyle {
    private static final int DEFAULT_SIZE_DP = 56;
    private static final float DEFAULT_TEXT_SIZE_SP = 12f;
    private static final float DEFAULT_HORIZONTAL_PADDING_DP = 8f;
    private static final float DEFAULT_VERTICAL_PADDING_DP = 4f;

    private StatsDisplayOverlayStyle() {}

    static void apply(Activity activity, View overlayView, TextView statsText, String modId) {
        InbuiltModManager manager = InbuiltModManager.getInstance(activity);
        int opacity = Math.max(0, Math.min(100, manager.getOverlayButtonOpacity(modId)));
        overlayView.setAlpha(opacity / 100f);

        // The manager's default overlay size is 56dp. Scale the existing stats
        // layout proportionally so the default appearance remains unchanged.
        int sizeDp = Math.max(1, manager.getOverlayButtonSize(modId));
        float scale = sizeDp / (float) DEFAULT_SIZE_DP;
        statsText.setTextSize(DEFAULT_TEXT_SIZE_SP * scale);

        float density = activity.getResources().getDisplayMetrics().density;
        int horizontalPadding = Math.round(DEFAULT_HORIZONTAL_PADDING_DP * scale * density);
        int verticalPadding = Math.round(DEFAULT_VERTICAL_PADDING_DP * scale * density);
        statsText.setPaddingRelative(horizontalPadding, verticalPadding, horizontalPadding, verticalPadding);
    }
}
