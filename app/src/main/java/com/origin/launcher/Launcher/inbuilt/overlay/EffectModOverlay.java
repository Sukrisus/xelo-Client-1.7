package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.ImageButton;
import android.widget.Toast;

import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FullbrightMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.MotionBlurMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NameTagMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NoFogMod;

/** Draggable in the editor and tappable in gameplay for a native effect. */
public class EffectModOverlay extends BaseOverlayButton {
    private final String modId;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean lastWorldState;

    private final Runnable worldPoller = new Runnable() {
        @Override
        public void run() {
            if (overlayView == null) return;
            boolean inWorld = isHudClear();
            if (inWorld != lastWorldState) {
                lastWorldState = inWorld;
                overlayView.setVisibility(inWorld ? View.VISIBLE : View.GONE);
            }
            handler.postDelayed(this, 100);
        }
    };

    public EffectModOverlay(Activity activity, String modId) {
        super(activity);
        this.modId = modId;
    }

    @Override
    protected String getModId() {
        return modId;
    }

    @Override
    protected int getIconResource() {
        switch (modId) {
            case ModIds.THIRD_PERSON_NAMETAG:
                return R.drawable.ic_nametag;
            case ModIds.NO_FOG:
                return R.drawable.ic_no_fog;
            case ModIds.FULLBRIGHT:
                return R.drawable.ic_fullbright;
            case ModIds.MOTION_BLUR:
                return R.drawable.ic_motion_blur;
            default:
                return R.drawable.ic_inbuilt_mods;
        }
    }

    private boolean isNativeEnabled() {
        switch (modId) {
            case ModIds.THIRD_PERSON_NAMETAG:
                return NameTagMod.isPatched();
            case ModIds.NO_FOG:
                return NoFogMod.isEnabled();
            case ModIds.FULLBRIGHT:
                return FullbrightMod.isEnabled();
            case ModIds.MOTION_BLUR:
                return MotionBlurMod.isEnabled();
            default:
                return false;
        }
    }

    private void updateVisualState() {
        if (overlayView == null) return;
        boolean active = isNativeEnabled();
        overlayView.setActivated(active);
        overlayView.setAlpha(getButtonAlpha() * (active ? 1.0f : 0.55f));
        overlayView.setContentDescription((active ? "Disable " : "Enable ") + modId);
    }

    @Override
    protected void onOverlayViewCreated(ImageButton button) {
        lastWorldState = isHudClear();
        button.setVisibility(lastWorldState ? View.VISIBLE : View.GONE);
        updateVisualState();
        handler.removeCallbacks(worldPoller);
        handler.post(worldPoller);
    }

    @Override
    protected void onButtonClick() {
        final boolean target = !isNativeEnabled();
        final boolean success;
        switch (modId) {
            case ModIds.THIRD_PERSON_NAMETAG:
                success = target ? NameTagMod.patch() : NameTagMod.unpatch();
                break;
            case ModIds.NO_FOG:
                success = NoFogMod.setEnabled(target);
                break;
            case ModIds.FULLBRIGHT:
                success = FullbrightMod.setEnabled(target);
                break;
            case ModIds.MOTION_BLUR:
                success = MotionBlurMod.setEnabled(target);
                break;
            default:
                success = false;
                break;
        }
        if (!success) {
            Toast.makeText(activity, modId
                    + " could not be applied. See the autosaved logcat for details.",
                    Toast.LENGTH_LONG).show();
            return;
        }
        updateVisualState();
    }

    @Override
    public void hide() {
        handler.removeCallbacks(worldPoller);
        super.hide();
    }
}
