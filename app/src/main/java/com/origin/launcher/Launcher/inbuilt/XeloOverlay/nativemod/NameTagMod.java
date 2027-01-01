package com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.Log;

import com.origin.launcher.R;

public class NameTagMod {
    private static final String TAG = "XeloNameTag";
    private static final int ICON_SIZE = 16;

    private static boolean patched = false;
    private static boolean nativeReady = false;
    private static boolean iconLoaded = false;

    public static synchronized boolean patch() {
        return patchInternal(null);
    }

    public static synchronized boolean patch(Context context) {
        return patchInternal(context);
    }

    private static boolean patchInternal(Context context) {
        if (!InbuiltModsNative.loadLibrary()) return false;
        if (!nativeReady && context != null) {
            iconLoaded = loadIcon(context);
            if (!iconLoaded) {
                Log.w(TAG, "Could not load the Xelo name tag icon; keeping the vanilla name tag");
            }
            nativeReady = true;
        }
        if (patched) return true;
        try {
            patched = patchNametag();
            return patched;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not patch Name Tag", error);
            return false;
        }
    }

    public static synchronized boolean unpatch() {
        if (!patched) return true;
        if (!InbuiltModsNative.loadLibrary()) return false;
        try {
            boolean restored = unpatchNametag();
            if (restored) {
                patched = false;
                // Allow a fresh icon decode on the next enable, after resources have changed.
                nativeReady = false;
            }
            return restored;
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not restore Name Tag", error);
            return false;
        }
    }

    public static synchronized boolean isPatched() {
        return patched;
    }

    private static boolean loadIcon(Context context) {
        Bitmap source = null;
        Bitmap scaled = null;
        try {
            source = BitmapFactory.decodeResource(context.getResources(), R.drawable.xelo_icn);
            if (source == null) return false;
            scaled = Bitmap.createScaledBitmap(source, ICON_SIZE, ICON_SIZE, true);
            int[] colors = new int[ICON_SIZE * ICON_SIZE];
            scaled.getPixels(colors, 0, ICON_SIZE, 0, 0, ICON_SIZE, ICON_SIZE);
            byte[] rgba = new byte[colors.length * 4];
            for (int index = 0; index < colors.length; ++index) {
                int color = colors[index];
                int offset = index * 4;
                rgba[offset] = (byte) ((color >> 16) & 0xFF);
                rgba[offset + 1] = (byte) ((color >> 8) & 0xFF);
                rgba[offset + 2] = (byte) (color & 0xFF);
                rgba[offset + 3] = (byte) ((color >>> 24) & 0xFF);
            }
            return setNametagIcon(rgba, ICON_SIZE, ICON_SIZE);
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Could not load Xelo name tag icon", error);
            return false;
        } finally {
            if (scaled != null && scaled != source) scaled.recycle();
            if (source != null) source.recycle();
        }
    }

    public static native boolean patchNametag();
    public static native boolean unpatchNametag();
    private static native boolean setNametagIcon(byte[] rgba, int width, int height);
}
