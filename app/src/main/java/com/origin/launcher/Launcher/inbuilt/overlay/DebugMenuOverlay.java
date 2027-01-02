package com.origin.launcher.Launcher.inbuilt.overlay;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.content.pm.ConfigurationInfo;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Debug;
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

import androidx.core.content.res.ResourcesCompat;

import com.mojang.minecraftpe.MainActivity;
import com.origin.launcher.R;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.DebugMenuMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.FpsMod;
import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.XeloCore;

import java.text.DateFormat;
import java.util.Date;
import java.util.Locale;

/** A non-interactive, Java F3-style debug screen. F3 owns its visibility. */
public class DebugMenuOverlay {
    private static final String TAG = "XeloDebugMenu";
    private static final long UPDATE_INTERVAL_MS = 100;
    private static final long MEMORY_UPDATE_INTERVAL_MS = 1000;

    private final Activity activity;
    private final WindowManager windowManager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final long startedAt = SystemClock.uptimeMillis();
    private final ActivityManager activityManager;
    private final ActivityManager.MemoryInfo systemMemoryInfo = new ActivityManager.MemoryInfo();
    private final Debug.MemoryInfo processMemoryInfo = new Debug.MemoryInfo();

    private Typeface debugTypeface;
    private TextView statsText;
    private TextView systemText;
    private WindowManager.LayoutParams wmParams;
    private WindowManager.LayoutParams systemParams;
    private boolean showing;
    private boolean debugVisible = true;
    private boolean fpsInitAttempted;
    private boolean fpsInitSucceeded;
    private long nextMemoryUpdateAt;
    private String cachedMemoryInfo = "";

    private final Runnable updateRunnable = new Runnable() {
        @Override
        public void run() {
            if (!showing) return;
            if (!XeloCore.shouldShowDisplayModulesSafe()) {
                hide();
                return;
            }
            updateDisplay();
            handler.postDelayed(this, UPDATE_INTERVAL_MS);
        }
    };

    public DebugMenuOverlay(Activity activity) {
        this.activity = activity;
        this.windowManager = (WindowManager) activity.getSystemService(Activity.WINDOW_SERVICE);
        this.activityManager = (ActivityManager) activity.getSystemService(Context.ACTIVITY_SERVICE);
    }

    private int dp(int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private Typeface debugTypeface() {
        if (debugTypeface == null) {
            Typeface suppliedFont = null;
            try {
                suppliedFont = ResourcesCompat.getFont(activity, R.font.minecraft_font);
            } catch (RuntimeException error) {
                Log.w(TAG, "Could not load the supplied Minecraft font", error);
            }
            debugTypeface = suppliedFont == null ? Typeface.MONOSPACE : suppliedFont;
        }
        return debugTypeface;
    }

    private TextView makeTextView(boolean rightAligned) {
        TextView view = new TextView(activity);
        view.setTypeface(debugTypeface());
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
        if (showing || activity.isFinishing() || activity.isDestroyed()
                || !XeloCore.shouldShowDisplayModulesSafe()) return;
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
        if (!XeloCore.shouldShowDisplayModulesSafe()) return;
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
        if (!XeloCore.shouldShowDisplayModulesSafe()) return;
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

    private static long bytesToMiB(long bytes) {
        return bytes / (1024L * 1024L);
    }

    private static long kibToMiB(long kib) {
        return kib / 1024L;
    }

    private String memoryInfo() {
        long now = SystemClock.elapsedRealtime();
        if (cachedMemoryInfo.isEmpty() || now >= nextMemoryUpdateAt) {
            try {
                cachedMemoryInfo = readMemoryInfo();
            } catch (RuntimeException error) {
                Log.w(TAG, "Could not read memory diagnostics", error);
                cachedMemoryInfo = "Memory diagnostics unavailable\n";
            }
            nextMemoryUpdateAt = now + MEMORY_UPDATE_INTERVAL_MS;
        }
        return cachedMemoryInfo;
    }

    private String readMemoryInfo() {
        // Runtime and native-heap values are bytes; Debug.MemoryInfo values are KiB.
        Runtime runtime = Runtime.getRuntime();
        long allocatedBytes = runtime.totalMemory();
        long freeBytes = runtime.freeMemory();
        long usedBytes = allocatedBytes - freeBytes;
        long maxBytes = runtime.maxMemory();
        long nativeHeapAllocatedBytes = Debug.getNativeHeapAllocatedSize();
        Debug.getMemoryInfo(processMemoryInfo);

        StringBuilder text = new StringBuilder();
        text.append(String.format(Locale.US, "Java heap allocated: %d MiB\n",
                bytesToMiB(allocatedBytes)));
        text.append(String.format(Locale.US, "Java heap used: %d MiB (%.1f%%)\n",
                bytesToMiB(usedBytes),
                allocatedBytes > 0 ? usedBytes * 100.0 / allocatedBytes : 0.0));
        text.append(String.format(Locale.US, "Java heap free: %d MiB\n",
                bytesToMiB(freeBytes)));
        text.append(String.format(Locale.US, "Java heap max: %d MiB\n",
                bytesToMiB(maxBytes)));
        text.append(String.format(Locale.US, "Native heap allocated: %d MiB\n",
                bytesToMiB(nativeHeapAllocatedBytes)));
        text.append(String.format(Locale.US, "Process RAM (PSS): %d MiB\n",
                kibToMiB(processMemoryInfo.getTotalPss())));
        text.append(String.format(Locale.US, "Process Dalvik PSS: %d MiB\n",
                kibToMiB(processMemoryInfo.dalvikPss)));
        text.append(String.format(Locale.US, "Process native PSS: %d MiB\n",
                kibToMiB(processMemoryInfo.nativePss)));
        text.append(String.format(Locale.US, "Process other PSS: %d MiB\n",
                kibToMiB(processMemoryInfo.otherPss)));
        if (activityManager != null) {
            activityManager.getMemoryInfo(systemMemoryInfo);
            long totalBytes = systemMemoryInfo.totalMem;
            long availableBytes = systemMemoryInfo.availMem;
            // This is whole-system usage, not the game process's PSS above.
            long systemUsedBytes = Math.max(0L, totalBytes - availableBytes);
            text.append(String.format(Locale.US, "System RAM total: %d MiB\n",
                    bytesToMiB(totalBytes)));
            text.append(String.format(Locale.US, "System RAM available: %d MiB\n",
                    bytesToMiB(availableBytes)));
            text.append(String.format(Locale.US, "System RAM used: %d MiB (%.1f%%)\n",
                    bytesToMiB(systemUsedBytes),
                    totalBytes > 0 ? systemUsedBytes * 100.0 / totalBytes : 0.0));
            text.append(String.format(Locale.US, "Low-memory threshold: %d MiB\n",
                    bytesToMiB(systemMemoryInfo.threshold)));
            text.append("System low-memory state: ")
                    .append(systemMemoryInfo.lowMemory ? "yes" : "no").append('\n');
        } else {
            text.append("System RAM: unavailable\n");
        }
        return text.toString();
    }

    private String systemInfo(int fps) {
        StringBuilder text = new StringBuilder();
        final String[] supportedAbis = Build.SUPPORTED_ABIS;
        final String abi = supportedAbis != null && supportedAbis.length > 0
                ? supportedAbis[0] : "unknown";
        text.append("Android ").append(Build.VERSION.RELEASE).append(" | ")
                .append(abi).append('\n');
        text.append("CPU: ").append(Build.HARDWARE).append('\n');
        text.append(memoryInfo());
        text.append("Threads (estimate): ").append(Thread.activeCount()).append('\n');
        ConfigurationInfo configurationInfo = null;
        if (activityManager != null) {
            configurationInfo = activityManager.getDeviceConfigurationInfo();
        }
        text.append("OpenGL ES max: ")
                .append(configurationInfo != null && configurationInfo.reqGlEsVersion != 0
                        ? String.format(Locale.US, "%d.%d",
                        configurationInfo.reqGlEsVersion / 0x10000,
                        (configurationInfo.reqGlEsVersion / 0x100) % 0x100)
                        : "unavailable").append('\n');
        text.append(String.format(Locale.US, "Display: %d x %d\n",
                activity.getResources().getDisplayMetrics().widthPixels,
                activity.getResources().getDisplayMetrics().heightPixels));
        text.append("Density: ").append(activity.getResources().getDisplayMetrics().density)
                .append(" (").append(activity.getResources().getDisplayMetrics().densityDpi)
                .append(" dpi)\n");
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
