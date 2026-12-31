package com.origin.launcher.Launcher.inbuilt.overlay;

import android.content.Context;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.TextView;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

/** Applies the customize-screen size and opacity values to a stats counter. */
public final class StatsDisplayOverlayStyle {
    private static final int DEFAULT_SIZE_DP = 56;
    private static final float DEFAULT_TEXT_SIZE_SP = 12f;
    private static final float DEFAULT_HORIZONTAL_PADDING_DP = 8f;
    private static final float DEFAULT_VERTICAL_PADDING_DP = 4f;

    private StatsDisplayOverlayStyle() {}

    /** Creates the same stats-counter layout used by the in-game overlay. */
    public static View createPreview(Context context, String modId, int sizeDp, int opacity) {
        View view = LayoutInflater.from(context).inflate(R.layout.overlay_stats_display, null);
        TextView statsText = view.findViewById(R.id.stats_text);
        statsText.setText(ModIds.FPS_DISPLAY.equals(modId) ? "FPS: --" : "CPS: 0");
        apply(context, view, statsText, modId, sizeDp, opacity);
        return view;
    }

    public static void apply(Context context, View overlayView, TextView statsText, String modId) {
        InbuiltModManager manager = InbuiltModManager.getInstance(context);
        apply(context, overlayView, statsText, modId,
                manager.getOverlayButtonSize(modId), manager.getOverlayButtonOpacity(modId));
    }

    public static void apply(Context context, View overlayView, TextView statsText, String modId,
                             int sizeDp, int opacity) {
        int clampedOpacity = Math.max(0, Math.min(100, opacity));
        overlayView.setAlpha(clampedOpacity / 100f);

        // The manager's default overlay size is 56dp. Scale the existing stats
        // layout proportionally so the default appearance remains unchanged.
        float scale = Math.max(1, sizeDp) / (float) DEFAULT_SIZE_DP;
        statsText.setTextSize(DEFAULT_TEXT_SIZE_SP * scale);

        float density = context.getResources().getDisplayMetrics().density;
        int horizontalPadding = Math.round(DEFAULT_HORIZONTAL_PADDING_DP * scale * density);
        int verticalPadding = Math.round(DEFAULT_VERTICAL_PADDING_DP * scale * density);
        statsText.setPaddingRelative(horizontalPadding, verticalPadding, horizontalPadding, verticalPadding);
    }
}
