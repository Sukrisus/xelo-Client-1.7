package com.origin.launcher.dialogs;

import android.content.Context;
import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.View;

/** A Gaussian-blurred rounded-rectangle shadow behind the mod menu panel. */
final class MenuShadowView extends View {
    static final int INSET_DP = 48;
    private static final float BLUR_RADIUS_DP = 18f;
    private static final float CORNER_RADIUS_DP = 20f;
    private static final float MAX_ALPHA = 0.38f;

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int shadowOpacity = 100;

    MenuShadowView(Context context) {
        super(context);
        // BlurMaskFilter is rendered reliably through a software layer on all supported APIs.
        setLayerType(LAYER_TYPE_SOFTWARE, null);
        setWillNotDraw(false);
        paint.setStyle(Paint.Style.FILL);
        updateBlurFilter();
    }

    private void updateBlurFilter() {
        float density = getResources().getDisplayMetrics().density;
        paint.setMaskFilter(new BlurMaskFilter(BLUR_RADIUS_DP * density,
                BlurMaskFilter.Blur.NORMAL));
    }

    void setShadowOpacity(int opacity) {
        shadowOpacity = Math.max(0, Math.min(100, opacity));
        invalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        updateBlurFilter();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        if (shadowOpacity <= 0) return;

        float density = getResources().getDisplayMetrics().density;
        float inset = INSET_DP * density;
        float left = inset;
        float top = inset;
        float right = getWidth() - inset;
        float bottom = getHeight() - inset;
        if (right <= left || bottom <= top) return;

        int alpha = Math.round(255 * MAX_ALPHA * (shadowOpacity / 100f));
        paint.setColor(Color.argb(alpha, 0, 0, 0));
        canvas.drawRoundRect(left, top, right, bottom,
                CORNER_RADIUS_DP * density, CORNER_RADIUS_DP * density, paint);
    }
}
