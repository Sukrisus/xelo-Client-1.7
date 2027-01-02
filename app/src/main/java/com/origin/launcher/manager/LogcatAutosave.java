package com.origin.launcher.manager;

import android.content.Context;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

/**
 * Continuously preserves logcat without requiring storage permission.
 *
 * Each application process gets its own bounded log directory (about 4 MB total).
 * Writes go directly to a FileOutputStream so a Java or native crash does not
 * leave a buffered tail.
 */
public final class LogcatAutosave {
    private static final String TAG = "XeloLogcat";
    private static final long MAX_FILE_BYTES = 1024L * 1024L;
    private static final int MAX_ROTATED_FILES = 3;
    private static final int SYNC_INTERVAL_LINES = 100;
    private static final long RESTART_DELAY_MS = 1000L;

    private static LogcatAutosave instance;

    private final File directory;
    private final File currentFile;
    private final Object outputLock = new Object();
    private volatile boolean running;
    private Thread worker;
    private Process logcatProcess;
    private FileOutputStream output;
    private long currentSize;
    private int linesSinceSync;

    private LogcatAutosave(Context context) {
        File base = context.getExternalFilesDir("logs");
        if (base == null) base = new File(context.getFilesDir(), "logs");
        directory = new File(base, sanitizeProcessName(processName(context)));
        currentFile = new File(directory, "logcat.log");
    }

    public static synchronized void start(Context context) {
        if (instance != null) return;
        instance = new LogcatAutosave(context.getApplicationContext());
        instance.start();
    }

    /** Returns the current process's autosave path for the crash screen. */
    public static synchronized String getLatestLogPath() {
        return instance == null ? "" : instance.currentFile.getAbsolutePath();
    }

    private void start() {
        if (!directory.exists() && !directory.mkdirs()) {
            Log.w(TAG, "Could not create log directory: " + directory);
        }
        running = true;
        worker = new Thread(this::captureLoop, "XeloLogcatAutosave");
        worker.setDaemon(true);
        worker.start();
        Log.i(TAG, "Autosaving logcat to " + currentFile.getAbsolutePath());
    }

    private void captureLoop() {
        while (running) {
            try {
                captureOnce();
            } catch (Exception error) {
                if (running) Log.w(TAG, "Logcat capture stopped; retrying", error);
            }
            if (!running) break;
            try {
                Thread.sleep(RESTART_DELAY_MS);
            } catch (InterruptedException interrupted) {
                Thread.currentThread().interrupt();
                break;
            }
        }
        closeOutput();
    }

    private void captureOnce() throws IOException {
        Process process = new ProcessBuilder("logcat", "-v", "threadtime")
                .redirectErrorStream(true)
                .start();
        synchronized (outputLock) {
            logcatProcess = process;
        }
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                process.getInputStream(), StandardCharsets.UTF_8))) {
            String line;
            while (running && (line = reader.readLine()) != null) {
                append(line);
            }
        } finally {
            synchronized (outputLock) {
                if (logcatProcess == process) logcatProcess = null;
            }
            process.destroy();
            closeOutput();
        }
    }

    private void append(String line) throws IOException {
        byte[] bytes = (line + "\n").getBytes(StandardCharsets.UTF_8);
        synchronized (outputLock) {
            ensureOutput();
            if (currentSize > 0 && currentSize + bytes.length > MAX_FILE_BYTES) {
                rotate();
                ensureOutput();
            }
            output.write(bytes);
            currentSize += bytes.length;
            // FileOutputStream is unbuffered; sync periodically as well so the
            // latest lines survive a sudden native/process termination.
            if (++linesSinceSync >= SYNC_INTERVAL_LINES) {
                try {
                    output.getFD().sync();
                } catch (IOException syncError) {
                    Log.w(TAG, "Could not sync logcat; continuing with unbuffered writes", syncError);
                }
                linesSinceSync = 0;
            }
        }
    }

    private void ensureOutput() throws IOException {
        if (output != null) return;
        if (!directory.exists() && !directory.mkdirs()) {
            throw new IOException("Could not create " + directory);
        }
        output = new FileOutputStream(currentFile, true);
        currentSize = currentFile.length();
        linesSinceSync = 0;
    }

    private void rotate() throws IOException {
        closeOutput();
        File oldest = new File(directory, "logcat.log." + MAX_ROTATED_FILES);
        if (oldest.exists() && !oldest.delete()) {
            throw new IOException("Could not remove old log " + oldest);
        }
        for (int index = MAX_ROTATED_FILES - 1; index >= 1; --index) {
            File source = new File(directory, "logcat.log." + index);
            if (!source.exists()) continue;
            File destination = new File(directory, "logcat.log." + (index + 1));
            if (destination.exists() && !destination.delete()) {
                throw new IOException("Could not rotate log " + destination);
            }
            if (!source.renameTo(destination)) {
                throw new IOException("Could not rotate log " + source);
            }
        }
        if (currentFile.exists() && !currentFile.renameTo(new File(directory, "logcat.log.1"))) {
            // Keep capture alive even on a filesystem that does not support rename.
            if (!currentFile.delete()) throw new IOException("Could not rotate " + currentFile);
        }
        currentSize = 0;
    }

    private void closeOutput() {
        synchronized (outputLock) {
            if (output != null) {
                try {
                    output.getFD().sync();
                } catch (IOException ignored) {
                }
                try {
                    output.close();
                } catch (IOException ignored) {
                }
                output = null;
            }
        }
    }

    private static String processName(Context context) {
        try (FileInputStream input = new FileInputStream("/proc/self/cmdline")) {
            byte[] data = new byte[256];
            int count = input.read(data);
            if (count > 0) {
                String name = new String(data, 0, count, StandardCharsets.UTF_8);
                int nul = name.indexOf('\0');
                if (nul >= 0) name = name.substring(0, nul);
                if (!name.isEmpty()) return name;
            }
        } catch (Exception ignored) {
        }
        return context.getPackageName();
    }

    private static String sanitizeProcessName(String name) {
        return name.replaceAll("[^A-Za-z0-9_.-]", "_");
    }
}
