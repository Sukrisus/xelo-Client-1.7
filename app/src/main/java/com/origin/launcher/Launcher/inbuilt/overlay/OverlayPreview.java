package com.origin.launcher.Launcher.inbuilt.overlay;

import android.content.Context;
import android.view.View;
import android.widget.TextView;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

/** Shared edit-screen previews for overlays that are not simple icon buttons. */
public final class OverlayPreview {
    private OverlayPreview() {}

    public static boolean supports(String modId) {
        return ModIds.KEYSTROKES.equals(modId)
                || ModIds.FPS_DISPLAY.equals(modId)
                || ModIds.CPS_DISPLAY.equals(modId)
                || ModIds.ARMOR_HUD.equals(modId);
    }

    /** Returns null for ordinary icon-based overlay buttons. */
    public static View create(Context context, String modId, int sizeDp, int opacity) {
        if (ModIds.KEYSTROKES.equals(modId)) {
            return KeystrokesOverlay.createPreview(context, sizeDp, opacity);
        }
        if (ModIds.FPS_DISPLAY.equals(modId) || ModIds.CPS_DISPLAY.equals(modId)) {
            return StatsDisplayOverlayStyle.createPreview(context, modId, sizeDp, opacity);
        }
        if (ModIds.ARMOR_HUD.equals(modId)) {
            return new ArmorHudPreview(context, sizeDp, opacity);
        }
        return null;
    }

    public static void apply(View view, String modId, int sizeDp, int opacity) {
        if (view == null) return;
        if (ModIds.KEYSTROKES.equals(modId)) {
            KeystrokesOverlay.updatePreview(view, sizeDp, opacity);
            return;
        }
        if (ModIds.FPS_DISPLAY.equals(modId) || ModIds.CPS_DISPLAY.equals(modId)) {
            TextView statsText = view.findViewById(R.id.stats_text);
            if (statsText != null) {
                StatsDisplayOverlayStyle.apply(view.getContext(), view, statsText, modId,
                        sizeDp, opacity);
            }
            return;
        }
        if (ModIds.ARMOR_HUD.equals(modId) && view instanceof ArmorHudPreview) {
            ((ArmorHudPreview) view).apply(sizeDp, opacity);
        }
    }
}
