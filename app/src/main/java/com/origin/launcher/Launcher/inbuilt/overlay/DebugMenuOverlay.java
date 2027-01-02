package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;

import com.mojang.minecraftpe.MainActivity;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.DebugMenuMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FpsMod;

import java.text.DateFormat;
import java.util.Date;
import java.util.Locale;

/** A non-interactive, Java F3-style debug screen. F3 owns its visibility. */
public class DebugMenuOverlay {
    private static final String TAG = "XeloDebugMenu";
    private static final long UPDATE_INTERVAL_MS = 100;

    private final Activity activity;
    private final WindowManager windowManager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final long startedAt = SystemClock.uptimeMillis();

    private TextView statsText;
    private TextView systemText;
    private WindowManager.LayoutParams wmParams;
    private WindowManager.LayoutParams systemParams;
    private boolean showing;
    private boolean debugVisible = true;
    private boolean fpsInitAttempted;
    private boolean fpsInitSucceeded;

    private final Runnable updateRunnable = new Runnable() {
        @Override
        public void run() {
            if (!showing) return;
            updateDisplay();
            handler.postDelayed(this, UPDATE_INTERVAL_MS);
        }
    };

    public DebugMenuOverlay(Activity activity) {
        this.activity = activity;
        this.windowManager = (WindowManager) activity.getSystemService(Activity.WINDOW_SERVICE);
    }

    private int dp(int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private TextView makeTextView(boolean rightAligned) {
        TextView view = new TextView(activity);
        view.setTypeface(Typeface.MONOSPACE);
        view.setTextSize(12);
        // Light monospace text with a dark shadow gives the Java F3 presentation.
        view.setTextColor(Color.rgb(224, 224, 224));
        view.setShadowLayer(2f, 1f, 1f, Color.BLACK);
        view.setIncludeFontPadding(false);
        view.setGravity(Gravity.TOP | (rightAligned ? Gravity.END : Gravity.START));
        view.setPadding(dp(4), dp(4), dp(4), dp(4));
        view.setVisibility(debugVisible ? View.VISIBLE : View.GONE);
        return view;
    }

    private WindowManager.LayoutParams makeWindowParams(int gravity) {
        WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                        | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT
        );
        params.gravity = gravity;
        params.x = dp(4);
        params.y = dp(4);
        params.token = activity.getWindow().getDecorView().getWindowToken();
        return params;
    }

    private void initializeDebugFps() {
        if (fpsInitSucceeded) {
            FpsMod.setDebugActive(true);
            return;
        }
        if (fpsInitAttempted) return;
        fpsInitAttempted = true;
        fpsInitSucceeded = FpsMod.initForDebug();
    }

    public void show(int x, int y) {
        if (showing || activity.isFinishing() || activity.isDestroyed()) return;
        statsText = makeTextView(false);
        systemText = makeTextView(true);
        try {
            wmParams = makeWindowParams(Gravity.TOP | Gravity.START);
            systemParams = makeWindowParams(Gravity.TOP | Gravity.END);
            windowManager.addView(statsText, wmParams);
            windowManager.addView(systemText, systemParams);
            showing = true;
        } catch (Exception error) {
            Log.w(TAG, "Could not create the debug windows; using the activity view", error);
            removeWindowViews();
            showInActivity();
        }

        if (!showing) return;
        if (debugVisible) initializeDebugFps();
        updateDisplay();
        handler.removeCallbacks(updateRunnable);
        handler.post(updateRunnable);
    }

    private void showInActivity() {
        ViewGroup root = activity.findViewById(android.R.id.content);
        if (root == null || statsText == null || systemText == null) return;
        try {
            FrameLayout.LayoutParams leftParams = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT);
            leftParams.gravity = Gravity.TOP | Gravity.START;
            leftParams.leftMargin = dp(4);
            leftParams.topMargin = dp(4);
            FrameLayout.LayoutParams rightParams = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT);
            rightParams.gravity = Gravity.TOP | Gravity.END;
            rightParams.rightMargin = dp(4);
            rightParams.topMargin = dp(4);
            root.addView(statsText, leftParams);
            root.addView(systemText, rightParams);
            wmParams = null;
            systemParams = null;
            showing = true;
        } catch (Exception error) {
            Log.e(TAG, "Could not attach the Debug Menu", error);
            removeActivityViews();
            statsText = null;
            systemText = null;
        }
    }

    private void removeWindowViews() {
        if (statsText != null && wmParams != null) {
            try {
                windowManager.removeView(statsText);
            } catch (Exception ignored) {}
        }
        if (systemText != null && systemParams != null) {
            try {
                windowManager.removeView(systemText);
            } catch (Exception ignored) {}
        }
        wmParams = null;
        systemParams = null;
    }

    private void removeActivityViews() {
        if (statsText != null && statsText.getParent() instanceof ViewGroup) {
            ((ViewGroup) statsText.getParent()).removeView(statsText);
        }
        if (systemText != null && systemText.getParent() instanceof ViewGroup) {
            ((ViewGroup) systemText.getParent()).removeView(systemText);
        }
    }

    public void hide() {
        handler.removeCallbacks(updateRunnable);
        removeWindowViews();
        removeActivityViews();
        statsText = null;
        systemText = null;
        showing = false;
        FpsMod.setDebugActive(false);
    }

    public void toggle() {
        if (!showing) {
            debugVisible = true;
            show(0, 0);
            return;
        }
        if (statsText == null || systemText == null) return;
        debugVisible = !debugVisible;
        int visibility = debugVisible ? View.VISIBLE : View.GONE;
        statsText.setVisibility(visibility);
        systemText.setVisibility(visibility);
        if (debugVisible) {
            if (!fpsInitSucceeded) fpsInitAttempted = false;
            initializeDebugFps();
            updateDisplay();
        } else {
            FpsMod.setDebugActive(false);
        }
    }

    private void setViewsVisibility(int visibility) {
        if (statsText != null) statsText.setVisibility(visibility);
        if (systemText != null) systemText.setVisibility(visibility);
    }

    private String systemInfo(int fps) {
        StringBuilder text = new StringBuilder();
        final String[] supportedAbis = Build.SUPPORTED_ABIS;
        final String abi = supportedAbis != null && supportedAbis.length > 0
                ? supportedAbis[0] : "unknown";
        text.append("Android ").append(Build.VERSION.RELEASE).append(" | ")
                .append(abi).append('\n');
        text.append("CPU: ").append(Build.HARDWARE).append('\n');
        Runtime runtime = Runtime.getRuntime();
        long usedMiB = (runtime.totalMemory() - runtime.freeMemory()) / (1024L * 1024L);
        long maxMiB = runtime.maxMemory() / (1024L * 1024L);
        text.append(String.format(Locale.US, "Memory: %d / %d MiB\n", usedMiB, maxMiB));
        text.append(String.format(Locale.US, "Display: %d x %d\n",
                activity.getResources().getDisplayMetrics().widthPixels,
                activity.getResources().getDisplayMetrics().heightPixels));
        text.append(fps > 0 ? "FPS: " + fps : "FPS: --").append('\n');
        text.append(fps > 0
                ? String.format(Locale.US, "Frame Time: %.2f ms\n", 1000.0 / fps)
                : "Frame Time: -- ms\n");
        text.append("Local Time: ").append(DateFormat.getTimeInstance(DateFormat.SHORT)
                .format(new Date())).append('\n');
        long uptimeMillis = activity instanceof MainActivity game
                ? game.getTimeFromProcessStart()
                : SystemClock.uptimeMillis() - startedAt;
        long uptimeSeconds = uptimeMillis / 1000L;
        text.append(String.format(Locale.US, "Uptime: %02d:%02d:%02d\n",
                uptimeSeconds / 3600L, (uptimeSeconds / 60L) % 60L, uptimeSeconds % 60L));
        return text.toString();
    }

    private void updateDisplay() {
        if (!showing || statsText == null || systemText == null || !debugVisible) return;
        setViewsVisibility(View.VISIBLE);
        initializeDebugFps();

        int fps = -1;
        try {
            if (FpsMod.isLoaded() && FpsMod.nativeIsInitialized()) fps = FpsMod.nativeGetFps();
        } catch (LinkageError | RuntimeException error) {
            Log.w(TAG, "FPS data became unavailable", error);
        }

        StringBuilder left = new StringBuilder();
        left.append("Xelo Client | ").append(Build.MODEL).append("\n\n");
        String playerText = DebugMenuMod.getDebugText();
        if (playerText.isEmpty()) {
            left.append("XYZ: -- / -- / --\n")
                    .append("Block: --\n")
                    .append("Chunk Relative: --\n")
                    .append("Chunk: --\n")
                    .append("Facing: --\n")
                    .append("Slime Chunk: --\n")
                    .append("Speed: -- blocks/s\n")
                    .append("Velocity: -- / -- / -- blocks/s\n");
        } else {
            left.append(playerText);
        }
        statsText.setText(left.toString());
        systemText.setText(systemInfo(fps));
    }
}
