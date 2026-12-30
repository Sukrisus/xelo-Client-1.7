package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import com.origin.launcher.Launcher.inbuilt.manager.InbuiltModManager;
import com.origin.launcher.Launcher.inbuilt.model.ModIds;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/** A small, non-consuming keyboard and mouse HUD. */
public class KeystrokesOverlay {
    private static final int LEFT_MOUSE = -1001;
    private static final int RIGHT_MOUSE = -1002;

    private final Activity activity;
    private final WindowManager windowManager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Set<Integer> pressedKeys = new HashSet<>();
    private final Map<Integer, TextView> keyViews = new HashMap<>();

    private View overlayView;
    private WindowManager.LayoutParams windowParams;
    private boolean showing;
    private Runnable pendingShow;
    private int lastMouseButtons;

    public KeystrokesOverlay(Activity activity) {
        this.activity = activity;
        this.windowManager = (WindowManager) activity.getSystemService(Activity.WINDOW_SERVICE);
    }

    public void show(int x, int y) {
        if (showing) return;
        if (pendingShow != null) handler.removeCallbacks(pendingShow);
        pendingShow = () -> showInternal(x, y);
        handler.post(pendingShow);
    }

    public void showImmediate(int x, int y) {
        if (pendingShow != null) {
            handler.removeCallbacks(pendingShow);
            pendingShow = null;
        }
        showInternal(x, y);
    }

    private int dp(int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private int keySize() {
        int size = InbuiltModManager.getInstance(activity).getOverlayButtonSize(ModIds.KEYSTROKES);
        return dp(Math.max(24, Math.min(56, Math.round(size * 0.65f))));
    }

    private GradientDrawable keyBackground(boolean pressed) {
        GradientDrawable background = new GradientDrawable();
        background.setShape(GradientDrawable.RECTANGLE);
        background.setCornerRadius(dp(4));
        background.setColor(pressed ? 0xff00a86b : 0xbb202028);
        background.setStroke(dp(1), pressed ? 0xffffffff : 0x66ffffff);
        return background;
    }

    private TextView makeKey(String label, int keyCode, int width) {
        TextView key = new TextView(activity);
        key.setText(label);
        key.setTextSize(10);
        key.setTextColor(Color.WHITE);
        key.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        key.setGravity(Gravity.CENTER);
        key.setBackground(keyBackground(false));
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(width, keySize());
        int margin = dp(2);
        params.setMargins(margin, margin, margin, margin);
        key.setLayoutParams(params);
        keyViews.put(keyCode, key);
        return key;
    }

    private void addRow(LinearLayout parent, int[] keyCodes, String... labels) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER);
        parent.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        for (int i = 0; i < labels.length; ++i) {
            int width = keySize() * (labels[i].length() > 3 ? 2 : 1);
            row.addView(makeKey(labels[i], keyCodes[i], width));
        }
    }

    private View createContent() {
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setGravity(Gravity.CENTER_HORIZONTAL);
        int padding = dp(4);
        content.setPadding(padding, padding, padding, padding);
        GradientDrawable background = new GradientDrawable();
        background.setShape(GradientDrawable.RECTANGLE);
        background.setCornerRadius(dp(8));
        background.setColor(0x99101014);
        content.setBackground(background);

        addRow(content, new int[]{KeyEvent.KEYCODE_W}, "W");
        addRow(content, new int[]{KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_S, KeyEvent.KEYCODE_D},
                "A", "S", "D");
        addRow(content, new int[]{KeyEvent.KEYCODE_SPACE}, "SPACE");
        addRow(content, new int[]{KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_CTRL_LEFT},
                "SHIFT", "CTRL");
        addRow(content, new int[]{LEFT_MOUSE, RIGHT_MOUSE}, "LMB", "RMB");

        // Right shift/control share the same visual key as their left counterparts.
        keyViews.put(KeyEvent.KEYCODE_SHIFT_RIGHT, keyViews.get(KeyEvent.KEYCODE_SHIFT_LEFT));
        keyViews.put(KeyEvent.KEYCODE_CTRL_RIGHT, keyViews.get(KeyEvent.KEYCODE_CTRL_LEFT));
        content.setAlpha(InbuiltModManager.getInstance(activity)
                .getOverlayButtonOpacity(ModIds.KEYSTROKES) / 100f);
        updateKeys();
        return content;
    }

    private void updateKeys() {
        Set<TextView> updated = new HashSet<>();
        for (Map.Entry<Integer, TextView> entry : keyViews.entrySet()) {
            TextView view = entry.getValue();
            if (!updated.add(view)) continue;
            boolean pressed = false;
            for (Map.Entry<Integer, TextView> candidate : keyViews.entrySet()) {
                if (candidate.getValue() == view && pressedKeys.contains(candidate.getKey())) {
                    pressed = true;
                    break;
                }
            }
            view.setBackground(keyBackground(pressed));
        }
    }

    private void setKey(int keyCode, boolean pressed) {
        if (pressed) pressedKeys.add(keyCode);
        else pressedKeys.remove(keyCode);
        updateKeys();
    }

    /** Observes keys but always lets the game receive them. */
    public boolean handleKeyEvent(int keyCode, int action) {
        if (!showing) return false;
        if (action == KeyEvent.ACTION_DOWN) setKey(keyCode, true);
        else if (action == KeyEvent.ACTION_UP) setKey(keyCode, false);
        return false;
    }

    public boolean handleTouchEvent(MotionEvent event) {
        if (!showing) return false;
        // A touchscreen reports primary-button state as zero on ACTION_DOWN. Use
        // the touch action itself, and always clear it on up/cancel.
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) setKey(LEFT_MOUSE, true);
        else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            setKey(LEFT_MOUSE, false);
        }
        return false;
    }

    public boolean handleMouseEvent(MotionEvent event) {
        if (!showing) return false;
        int action = event.getActionMasked();
        int actionButton = event.getActionButton();
        int current = event.getButtonState();
        if (action == MotionEvent.ACTION_BUTTON_PRESS || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            if (actionButton != 0) {
                boolean down = action == MotionEvent.ACTION_BUTTON_PRESS;
                if (actionButton == MotionEvent.BUTTON_PRIMARY) setKey(LEFT_MOUSE, down);
                if (actionButton == MotionEvent.BUTTON_SECONDARY) setKey(RIGHT_MOUSE, down);
            } else {
                // Fallback for devices that do not identify actionButton.
                if ((current & MotionEvent.BUTTON_PRIMARY) != 0 &&
                        (lastMouseButtons & MotionEvent.BUTTON_PRIMARY) == 0) setKey(LEFT_MOUSE, true);
                if ((current & MotionEvent.BUTTON_SECONDARY) != 0 &&
                        (lastMouseButtons & MotionEvent.BUTTON_SECONDARY) == 0) setKey(RIGHT_MOUSE, true);
                if ((current & MotionEvent.BUTTON_PRIMARY) == 0) setKey(LEFT_MOUSE, false);
                if ((current & MotionEvent.BUTTON_SECONDARY) == 0) setKey(RIGHT_MOUSE, false);
            }
            lastMouseButtons = current;
        }
        return false;
    }

    private void showInternal(int x, int y) {
        pendingShow = null;
        if (showing || activity.isFinishing() || activity.isDestroyed()) return;
        try {
            overlayView = createContent();
            windowParams = new WindowManager.LayoutParams(
                    WindowManager.LayoutParams.WRAP_CONTENT,
                    WindowManager.LayoutParams.WRAP_CONTENT,
                    WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                    WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                            | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                            | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                            | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                    PixelFormat.TRANSLUCENT);
            windowParams.gravity = Gravity.TOP | Gravity.START;
            windowParams.x = x;
            windowParams.y = y;
            windowParams.token = activity.getWindow().getDecorView().getWindowToken();
            windowManager.addView(overlayView, windowParams);
            showing = true;
        } catch (Exception error) {
            showFallback(x, y);
        }
    }

    private void showFallback(int x, int y) {
        if (showing) return;
        ViewGroup root = activity.findViewById(android.R.id.content);
        if (root == null) return;
        try {
            overlayView = createContent();
            FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            params.gravity = Gravity.TOP | Gravity.START;
            params.leftMargin = x;
            params.topMargin = y;
            root.addView(overlayView, params);
            windowParams = null;
            showing = true;
        } catch (Exception ignored) {
            overlayView = null;
        }
    }

    public void hide() {
        if (pendingShow != null) {
            handler.removeCallbacks(pendingShow);
            pendingShow = null;
        }
        showing = false;
        pressedKeys.clear();
        lastMouseButtons = 0;
        keyViews.clear();
        if (overlayView != null) {
            try {
                if (windowParams != null && windowManager != null) windowManager.removeView(overlayView);
                else {
                    ViewGroup root = activity.findViewById(android.R.id.content);
                    if (root != null) root.removeView(overlayView);
                }
            } catch (Exception ignored) {
            }
        }
        overlayView = null;
        windowParams = null;
    }
}
