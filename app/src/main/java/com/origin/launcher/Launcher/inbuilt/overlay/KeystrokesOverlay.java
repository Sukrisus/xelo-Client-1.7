package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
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
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.KeystrokesMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.XeloCore;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/** A small, non-consuming keyboard HUD. */
public class KeystrokesOverlay {
    private static final String TAG = "XeloKeystrokes";

    private final Activity activity;
    private final WindowManager windowManager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Set<Integer> pressedKeys = new HashSet<>();
    private final Map<Integer, TextView> keyViews = new HashMap<>();

    private View overlayView;
    private WindowManager.LayoutParams windowParams;
    private boolean showing;
    private Runnable pendingShow;
    private int keyOpacity = 100;

    private static final long NATIVE_POLL_INTERVAL_MS = 50;
    private int nativeInputState;
    private boolean nativeInputValid;
    private boolean nativeReady;
    private final Runnable nativePoll = new Runnable() {
        @Override
        public void run() {
            if (!showing) return;
            if (!XeloCore.shouldShowDisplayModulesSafe()) {
                hide();
                return;
            }
            if (!nativeReady) return;
            int state = KeystrokesMod.getInputState();
            nativeInputValid = state >= 0;
            nativeInputState = nativeInputValid ? state : 0;
            updateKeys();
            if (showing && nativeReady) handler.postDelayed(this, NATIVE_POLL_INTERVAL_MS);
        }
    };

    public KeystrokesOverlay(Activity activity) {
        this.activity = activity;
        this.windowManager = (WindowManager) activity.getSystemService(Activity.WINDOW_SERVICE);
    }

    public void show(int x, int y) {
        if (pendingShow != null) {
            handler.removeCallbacks(pendingShow);
            pendingShow = null;
        }
        if (showing || !XeloCore.shouldShowDisplayModulesSafe()) return;
        pendingShow = () -> showInternal(x, y);
        handler.post(pendingShow);
    }

    public void showImmediate(int x, int y) {
        if (pendingShow != null) {
            handler.removeCallbacks(pendingShow);
            pendingShow = null;
        }
        if (!XeloCore.shouldShowDisplayModulesSafe()) return;
        showInternal(x, y);
    }

    private static int dp(Context context, int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    private static int keySize(Context context, int sizeDp) {
        return dp(context, Math.max(24, Math.min(56, Math.round(sizeDp * 0.65f))));
    }

    private static int clampOpacity(int opacity) {
        return Math.max(0, Math.min(100, opacity));
    }

    private static GradientDrawable keyBackground(Context context, int opacity, boolean pressed) {
        int alpha = Math.round(255 * clampOpacity(opacity) / 100f);
        int baseColor = pressed ? Color.WHITE : Color.BLACK;
        GradientDrawable background = new GradientDrawable();
        background.setShape(GradientDrawable.RECTANGLE);
        background.setCornerRadius(dp(context, 4));
        // Opacity belongs to the key background, never to its text.
        background.setColor(Color.argb(alpha, Color.red(baseColor), Color.green(baseColor),
                Color.blue(baseColor)));
        background.setStroke(0, Color.TRANSPARENT);
        return background;
    }

    private static TextView makeKey(Context context, int sizeDp, int opacity, String label,
                                    int keyCode, int width, Map<Integer, TextView> keyViews) {
        TextView key = new TextView(context);
        key.setText(label);
        key.setTextSize(10);
        key.setTextColor(Color.WHITE);
        key.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        key.setGravity(Gravity.CENTER);
        key.setAlpha(1f);
        key.setTag(keyCode);
        key.setBackground(keyBackground(context, opacity, false));
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(width, keySize(context, sizeDp));
        int margin = dp(context, 2);
        params.setMargins(margin, margin, margin, margin);
        key.setLayoutParams(params);
        if (keyViews != null) keyViews.put(keyCode, key);
        return key;
    }

    private static void addRow(Context context, int sizeDp, int opacity, LinearLayout parent,
                               int[] keyCodes, String[] labels, Map<Integer, TextView> keyViews) {
        LinearLayout row = new LinearLayout(context);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER);
        parent.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        for (int i = 0; i < labels.length; ++i) {
            int width = keySize(context, sizeDp) * (labels[i].length() > 3 ? 2 : 1);
            row.addView(makeKey(context, sizeDp, opacity, labels[i], keyCodes[i], width, keyViews));
        }
    }

    private static LinearLayout buildContent(Context context, int sizeDp, int opacity,
                                             Map<Integer, TextView> keyViews) {
        if (keyViews != null) keyViews.clear();
        LinearLayout content = new LinearLayout(context);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setGravity(Gravity.CENTER_HORIZONTAL);
        int padding = dp(context, 4);
        content.setPadding(padding, padding, padding, padding);
        content.setAlpha(1f);
        // Keep the parent panel transparent. Individual keys own their backgrounds.
        content.setBackground(null);

        addRow(context, sizeDp, opacity, content, new int[]{KeyEvent.KEYCODE_W},
                new String[]{"W"}, keyViews);
        addRow(context, sizeDp, opacity, content,
                new int[]{KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_S, KeyEvent.KEYCODE_D},
                new String[]{"A", "S", "D"}, keyViews);
        addRow(context, sizeDp, opacity, content, new int[]{KeyEvent.KEYCODE_SPACE},
                new String[]{"SPACE"}, keyViews);
        return content;
    }

    /** Creates the same keyboard layout for the edit-screen preview. */
    public static View createPreview(Context context, int sizeDp, int opacity) {
        return buildContent(context, sizeDp, opacity, null);
    }

    /** Updates a preview without changing the opacity of its text. */
    public static void updatePreview(View root, int sizeDp, int opacity) {
        if (root == null) return;
        root.setAlpha(1f);
        updatePreviewRecursive(root, root.getContext(), sizeDp, opacity);
    }

    private static void updatePreviewRecursive(View view, Context context, int sizeDp, int opacity) {
        if (view instanceof TextView && view.getTag() instanceof Integer) {
            TextView key = (TextView) view;
            int keySize = keySize(context, sizeDp);
            int width = keySize * (key.getText().length() > 3 ? 2 : 1);
            ViewGroup.LayoutParams rawParams = key.getLayoutParams();
            if (rawParams instanceof LinearLayout.LayoutParams) {
                LinearLayout.LayoutParams params = (LinearLayout.LayoutParams) rawParams;
                params.width = width;
                params.height = keySize;
                int margin = dp(context, 2);
                params.setMargins(margin, margin, margin, margin);
                key.setLayoutParams(params);
            }
            key.setBackground(keyBackground(context, opacity, false));
            key.setTextColor(Color.WHITE);
            key.setAlpha(1f);
        }
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); ++i) {
                updatePreviewRecursive(group.getChildAt(i), context, sizeDp, opacity);
            }
        }
    }

    private View createContent() {
        int size = InbuiltModManager.getInstance(activity).getOverlayButtonSize(ModIds.KEYSTROKES);
        keyOpacity = clampOpacity(InbuiltModManager.getInstance(activity)
                .getOverlayButtonOpacity(ModIds.KEYSTROKES));
        View content = buildContent(activity, size, keyOpacity, keyViews);
        updateKeys();
        return content;
    }

    private void startNativeInput() {
        nativeReady = KeystrokesMod.setEnabled(true);
        nativeInputState = 0;
        nativeInputValid = false;
        handler.removeCallbacks(nativePoll);
        if (nativeReady) handler.post(nativePoll);
    }

    private void stopNativeInput() {
        handler.removeCallbacks(nativePoll);
        nativeReady = false;
        nativeInputState = 0;
        nativeInputValid = false;
        KeystrokesMod.setEnabled(false);
    }

    private int nativeBitForKey(int keyCode) {
        if (keyCode == KeyEvent.KEYCODE_W) return KeystrokesMod.INPUT_FORWARD;
        if (keyCode == KeyEvent.KEYCODE_A) return KeystrokesMod.INPUT_LEFT;
        if (keyCode == KeyEvent.KEYCODE_S) return KeystrokesMod.INPUT_BACKWARD;
        if (keyCode == KeyEvent.KEYCODE_D) return KeystrokesMod.INPUT_RIGHT;
        if (keyCode == KeyEvent.KEYCODE_SPACE) return KeystrokesMod.INPUT_JUMP;
        return 0;
    }

    private boolean isPressed(int keyCode) {
        if (nativeInputValid) {
            int bit = nativeBitForKey(keyCode);
            if (bit != 0 && (nativeInputState & bit) != 0) return true;
        }
        // Android keyboard events remain a fallback for the native reader.
        return pressedKeys.contains(keyCode);
    }

    private void updateKeys() {
        Set<TextView> updated = new HashSet<>();
        for (Map.Entry<Integer, TextView> entry : keyViews.entrySet()) {
            TextView view = entry.getValue();
            if (!updated.add(view)) continue;
            boolean pressed = isPressed(entry.getKey());
            view.setBackground(keyBackground(activity, keyOpacity, pressed));
            view.setTextColor(pressed ? Color.BLACK : Color.WHITE);
            view.setAlpha(1f);
        }
    }

    private void setKey(int keyCode, boolean pressed) {
        boolean wasPressed = pressedKeys.contains(keyCode);
        if (pressed) pressedKeys.add(keyCode);
        else pressedKeys.remove(keyCode);
        if (wasPressed != pressed && keyViews.containsKey(keyCode)) {
            Log.d(TAG, "key " + keyCode + " pressed=" + pressed);
        }
        updateKeys();
    }

    /** Observes keys but always lets the game receive them. */
    public boolean handleKeyEvent(int keyCode, int action) {
        if (!showing || XeloCore.isShowingMenuSafe()
                || action == KeyEvent.ACTION_MULTIPLE) return false;
        if (action == KeyEvent.ACTION_DOWN) setKey(keyCode, true);
        else if (action == KeyEvent.ACTION_UP) setKey(keyCode, false);
        return false;
    }

    /** Mouse and touch input belongs to the other overlay input handlers. */
    public boolean handleTouchEvent(MotionEvent event) {
        return false;
    }

    /** Mouse and touch input belongs to the other overlay input handlers. */
    public boolean handleMouseEvent(MotionEvent event) {
        return false;
    }

    /** Clears transient input when Android pauses or the game loses focus. */
    public void clearInputState() {
        pressedKeys.clear();
        nativeInputState = 0;
        nativeInputValid = false;
        updateKeys();
    }

    private void showInternal(int x, int y) {
        pendingShow = null;
        if (showing || activity.isFinishing() || activity.isDestroyed()
                || !XeloCore.shouldShowDisplayModulesSafe()) return;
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
            startNativeInput();
        } catch (Exception error) {
            showFallback(x, y);
        }
    }

    private void showFallback(int x, int y) {
        if (showing || !XeloCore.shouldShowDisplayModulesSafe()) return;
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
            startNativeInput();
        } catch (Exception ignored) {
            overlayView = null;
        }
    }

    public void hide() {
        stopNativeInput();
        if (pendingShow != null) {
            handler.removeCallbacks(pendingShow);
            pendingShow = null;
        }
        showing = false;
        pressedKeys.clear();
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
