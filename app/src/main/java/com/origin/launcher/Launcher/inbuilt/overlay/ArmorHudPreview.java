package com.origin.launcher.Launcher.inbuilt.overlay;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.View;

import com.origin.launcher.Launcher.inbuilt.manager.ArmorHudSettings;

/** A lightweight, draggable representation of the Armor HUD in the edit screen. */
public final class ArmorHudPreview extends View {
    private static final int[] SLOTS = {ArmorHudSettings.HELMET, ArmorHudSettings.CHESTPLATE,
            ArmorHudSettings.LEGGINGS, ArmorHudSettings.BOOTS, ArmorHudSettings.OFFHAND,
            ArmorHudSettings.MAINHAND};
    private static final String[] LABELS = {"H", "C", "L", "B", "O", "M"};
    private static final float[] DURABILITY = {0.82f, 0.64f, 0.91f, 0.73f, 0.55f, 1f};

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int sizeDp;
    private int opacity;

    public ArmorHudPreview(Context context, int sizeDp, int opacity) {
        super(context);
        this.sizeDp = sizeDp;
        this.opacity = opacity;
        setAlpha(opacity / 100f);
    }

    public void apply(int newSizeDp, int newOpacity) {
        sizeDp = newSizeDp;
        opacity = newOpacity;
        setAlpha(opacity / 100f);
        requestLayout();
        invalidate();
    }

    private float dp(float value) {
        return value * getResources().getDisplayMetrics().density;
    }

    private float cellSize() {
        // Match the native renderer's ItemSizeScale and Android-density scale.
        return dp(Math.max(1f, sizeDp * ArmorHudSettings.ITEM_SIZE_SCALE));
    }

    private float gap() {
        return dp(3);
    }

    private float textHeight() {
        return dp(14);
    }

    private int visibleCount() {
        int count = 0;
        int visible = ArmorHudSettings.getVisibleSlots(getContext());
        for (int slot : SLOTS) if ((visible & slot) != 0) ++count;
        return count;
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        float cell = cellSize();
        int count = Math.max(1, visibleCount());
        boolean horizontal = ArmorHudSettings.isHorizontal(getContext());
        float gap = gap();
        int desiredWidth = horizontal
                ? Math.round(count * cell + (count - 1) * gap + dp(8))
                : Math.round(cell + dp(8));
        int desiredHeight = horizontal
                ? Math.round(cell + textHeight() + dp(8))
                : Math.round(count * (cell + textHeight())
                        + (count - 1) * gap + dp(8));
        setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                resolveSize(desiredHeight, heightMeasureSpec));
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int visible = ArmorHudSettings.getVisibleSlots(getContext());
        if (visible == 0) {
            paint.setColor(Color.GRAY);
            paint.setTextSize(dp(12));
            paint.setTextAlign(Paint.Align.CENTER);
            canvas.drawText("No slots selected", getWidth() / 2f, getHeight() / 2f, paint);
            return;
        }

        float cell = cellSize();
        float gap = gap();
        boolean horizontal = ArmorHudSettings.isHorizontal(getContext());
        int textColor = ArmorHudSettings.getTextColor(getContext());
        float index = 0;
        for (int i = 0; i < SLOTS.length; ++i) {
            if ((visible & SLOTS[i]) == 0) continue;
            float x = dp(4) + (horizontal ? index * (cell + gap) : 0);
            float y = dp(4) + (horizontal ? 0 : index * (cell + gap + textHeight()));
            drawSlot(canvas, x, y, cell, LABELS[i], DURABILITY[i], textColor);
            index += 1f;
        }
    }

    private void drawSlot(Canvas canvas, float x, float y, float cell, String label,
                          float durability, int textColor) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(0xc0111117);
        canvas.drawRect(x, y, x + cell, y + cell, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(dp(1));
        paint.setColor(0x66ffffff);
        canvas.drawRect(x, y, x + cell, y + cell, paint);
        paint.setStyle(Paint.Style.FILL);

        paint.setColor(textColor);
        paint.setTextSize(Math.max(dp(9), cell * 0.42f));
        paint.setTextAlign(Paint.Align.CENTER);
        canvas.drawText(label, x + cell / 2f, y + cell * 0.62f, paint);

        if (ArmorHudSettings.isDurabilityEnabled(getContext())) {
            float barY = y + cell - dp(3);
            paint.setColor(0x99000000);
            canvas.drawRect(x + dp(2), barY, x + cell - dp(2), barY + dp(2), paint);
            int barColor = durability > 0.5f ? Color.GREEN : durability > 0.25f ? Color.YELLOW : Color.RED;
            paint.setColor(barColor);
            canvas.drawRect(x + dp(2), barY,
                    x + dp(2) + (cell - dp(4)) * durability, barY + dp(2), paint);
        }
        if (ArmorHudSettings.areDurabilityNumbersEnabled(getContext())) {
            paint.setColor(textColor);
            paint.setTextSize(dp(9));
            paint.setTextAlign(Paint.Align.CENTER);
            canvas.drawText(Math.round(durability * 100) + "%",
                    x + cell / 2f, y + cell + dp(11), paint);
        }
    }
}
