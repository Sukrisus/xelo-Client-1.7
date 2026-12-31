package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Gravity;
import android.view.InputDevice;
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

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/** A small, non-consuming keyboard and mouse HUD. */
public class KeystrokesOverlay {
    private static final String TAG = "XeloKeystrokes";
    private static final int LEFT_MOUSE = -1001;
    private static final int RIGHT_MOUSE = -1002;

    private final Activity activity;
    private final WindowManager windowManager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Set<Integer> pressedKeys = new HashSet<>();
    private final Map<Integer, TextView> keyViews = new HashMap<>();
    private final Map<Integer, Boolean> keyVisualStates = new HashMap<>();

    private View overlayView;
    private WindowManager.LayoutParams windowParams;
    private boolean showing;
    private Runnable pendingShow;
    private boolean touchPrimaryDown;
    private int lastMouseButtons;

    private static final long NATIVE_POLL_INTERVAL_MS = 50;
    private int nativeInputState;
    private boolean nativeInputValid;
    private boolean nativeReady;
    private final Runnable nativePoll = new Runnable() {
        @Override
        public void run() {
            if (!showing || !nativeReady) return;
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
        keyVisualStates.put(keyCode, false);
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
        keyViews.clear();
        keyVisualStates.clear();
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setGravity(Gravity.CENTER_HORIZONTAL);
        int padding = dp(4);
        content.setPadding(padding, padding, padding, padding);
        // Keep the parent panel transparent. Individual keys keep their own
        // backgrounds so pressed states remain visible without a black rectangle.
        content.setBackground(null);

        addRow(content, new int[]{KeyEvent.KEYCODE_W}, "W");
        addRow(content, new int[]{KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_S, KeyEvent.KEYCODE_D},
                "A", "S", "D");
        addRow(content, new int[]{KeyEvent.KEYCODE_SPACE}, "SPACE");
        addRow(content, new int[]{LEFT_MOUSE, RIGHT_MOUSE}, "LMB", "RMB");

        content.setAlpha(InbuiltModManager.getInstance(activity)
                .getOverlayButtonOpacity(ModIds.KEYSTROKES) / 100f);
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
        // Keep Android events as a fallback as well as an additional source.
        // This also preserves mouse/touch buttons, whose component mapping is
        // not assumed here.
        return pressedKeys.contains(keyCode);
    }

    private void updateKeys() {
        Set<TextView> updated = new HashSet<>();
        for (Map.Entry<Integer, TextView> entry : keyViews.entrySet()) {
            TextView view = entry.getValue();
            if (!updated.add(view)) continue;
            int keyCode = entry.getKey();
            boolean pressed = isPressed(keyCode);
            Boolean previous = keyVisualStates.put(keyCode, pressed);
            if (previous == null || previous != pressed) {
                view.setBackground(keyBackground(pressed));
            }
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
        if (!showing || action == KeyEvent.ACTION_MULTIPLE) return false;
        if (action == KeyEvent.ACTION_DOWN) setKey(keyCode, true);
        else if (action == KeyEvent.ACTION_UP) setKey(keyCode, false);
        return false;
    }

    public boolean handleTouchEvent(MotionEvent event) {
        if (!showing) return false;
        // Touch and mouse button state are independent. A touchscreen commonly
        // reports BUTTON_PRIMARY as zero, and a later mouse MOVE must not erase
        // an active touch. Track the last pointer up as well as the final up.
        int action = event.getActionMasked();
        // Mouse events can arrive through dispatchTouchEvent on some devices.
        // They are handled by handleMouseEvent so an RMB press is not shown as
        // a touch/primary-button press. Unknown sources retain touch behavior.
        if (event.isFromSource(InputDevice.SOURCE_MOUSE)
                || action == MotionEvent.ACTION_BUTTON_PRESS
                || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            return false;
        }
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            touchPrimaryDown = true;
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL
                || action == MotionEvent.ACTION_OUTSIDE) {
            touchPrimaryDown = false;
        } else if (action == MotionEvent.ACTION_POINTER_UP && event.getPointerCount() <= 1) {
            touchPrimaryDown = false;
        }
        refreshMouseKeys();
        return false;
    }

    private void refreshMouseKeys() {
        boolean left = touchPrimaryDown || (lastMouseButtons & MotionEvent.BUTTON_PRIMARY) != 0;
        boolean right = (lastMouseButtons & MotionEvent.BUTTON_SECONDARY) != 0;
        setKey(LEFT_MOUSE, left);
        setKey(RIGHT_MOUSE, right);
    }

    private void updateMouseButtons(int current) {
        lastMouseButtons = current & (MotionEvent.BUTTON_PRIMARY | MotionEvent.BUTTON_SECONDARY);
        refreshMouseKeys();
    }

    public boolean handleMouseEvent(MotionEvent event) {
        if (!showing) return false;
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            touchPrimaryDown = false;
            lastMouseButtons = 0;
            refreshMouseKeys();
            return false;
        }
        // Touch DOWN/UP events are handled by handleTouchEvent. A mouse can
        // instead arrive here through dispatchTouchEvent, so snapshot its button
        // state without treating the event as a touchscreen press.
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_UP) {
            if (event.isFromSource(InputDevice.SOURCE_MOUSE)) {
                updateMouseButtons(event.getButtonState());
            }
            return false;
        }
        if (action == MotionEvent.ACTION_POINTER_DOWN || action == MotionEvent.ACTION_POINTER_UP) {
            return false;
        }

        int current = event.getButtonState();
        int actionButton = event.getActionButton();
        if (action == MotionEvent.ACTION_BUTTON_PRESS || action == MotionEvent.ACTION_BUTTON_RELEASE) {
            boolean down = action == MotionEvent.ACTION_BUTTON_PRESS;
            current &= MotionEvent.BUTTON_PRIMARY | MotionEvent.BUTTON_SECONDARY;
            if (actionButton == MotionEvent.BUTTON_PRIMARY) {
                if (down) current |= MotionEvent.BUTTON_PRIMARY;
                else current &= ~MotionEvent.BUTTON_PRIMARY;
            } else if (actionButton == MotionEvent.BUTTON_SECONDARY) {
                if (down) current |= MotionEvent.BUTTON_SECONDARY;
                else current &= ~MotionEvent.BUTTON_SECONDARY;
            } else if (actionButton != 0) {
                // Ignore buttons that are not represented by this HUD.
                lastMouseButtons = current;
                refreshMouseKeys();
                return false;
            }
            // Some devices do not identify actionButton; the state snapshot is
            // sufficient in that case too.
            lastMouseButtons = current;
            refreshMouseKeys();
            return false;
        }

        // MOVE/HOVER/scroll events can carry the current button state.
        if (action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_HOVER_MOVE
                || action == MotionEvent.ACTION_HOVER_EXIT || action == MotionEvent.ACTION_SCROLL) {
            updateMouseButtons(current);
        }
        return false;
    }

    /** Clears transient input when Android pauses or the game loses focus. */
    public void clearInputState() {
        pressedKeys.clear();
        touchPrimaryDown = false;
        lastMouseButtons = 0;
        nativeInputState = 0;
        nativeInputValid = false;
        updateKeys();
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
            startNativeInput();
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
        touchPrimaryDown = false;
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
