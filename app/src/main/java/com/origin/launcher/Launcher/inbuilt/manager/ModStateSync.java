package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Build;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;

import com.origin.launcher.Launcher.inbuilt.XeloOverlay.nativemod.NativeModRuntime;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.Set;

/** Synchronizes the saved mod selection between the launcher and :game processes. */
public final class ModStateSync {
    private static final String TAG = "ModStateSync";
    private static final String ACTION = "com.origin.launcher.launcher.INBUILT_MODS_CHANGED";
    private static final String ACTION_SETTINGS =
            "com.origin.launcher.launcher.ARMOR_HUD_SETTINGS_CHANGED";
    private static final String EXTRA_MODS = "mods";
    private static final String EXTRA_SETTINGS = "armor_hud_settings";
    private static final String EXTRA_UVT_SETTINGS = "unviable_tweaks_settings";
    private static final String EXTRA_SENDER_PID = "sender_pid";

    private ModStateSync() {}

    public static void send(Context context, Set<String> mods) {
        try {
            Intent intent = new Intent(ACTION);
            intent.setPackage(context.getPackageName());
            intent.putExtra(EXTRA_SENDER_PID, Process.myPid());
            intent.putStringArrayListExtra(EXTRA_MODS, new ArrayList<>(mods));
            intent.putExtra(EXTRA_SETTINGS, ArmorHudSettings.createSyncBundle(context));
            intent.putExtra(EXTRA_UVT_SETTINGS, UnViableTweaksSettings.createSyncBundle(context));
            context.sendBroadcast(intent);
        } catch (RuntimeException error) {
            Log.e(TAG, "Could not broadcast mod state", error);
        }
    }

    /** Sends UnViableTweaks color/RGB values without changing mod selection. */
    public static void sendUnViableTweaksSettings(Context context) {
        try {
            Intent intent = new Intent(ACTION_SETTINGS);
            intent.setPackage(context.getPackageName());
            intent.putExtra(EXTRA_SENDER_PID, Process.myPid());
            intent.putExtra(EXTRA_UVT_SETTINGS, UnViableTweaksSettings.createSyncBundle(context));
            context.sendBroadcast(intent);
        } catch (RuntimeException error) {
            Log.e(TAG, "Could not broadcast UnViableTweaks settings", error);
        }
    }

    /** Sends only Armor HUD values; it does not reapply the other native mods. */
    public static void sendSettings(Context context, Bundle settings) {
        try {
            Intent intent = new Intent(ACTION_SETTINGS);
            intent.setPackage(context.getPackageName());
            intent.putExtra(EXTRA_SENDER_PID, Process.myPid());
            intent.putExtra(EXTRA_SETTINGS, settings);
            context.sendBroadcast(intent);
        } catch (RuntimeException error) {
            Log.e(TAG, "Could not broadcast Armor HUD settings", error);
        }
    }

    /**
     * Registers the game-side receiver. The caller must unregister the returned
     * receiver from the same activity lifecycle.
     */
    public static BroadcastReceiver register(Context context) {
        final Context appContext = context.getApplicationContext();
        BroadcastReceiver receiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context receiverContext, Intent intent) {
                if (intent == null
                        || intent.getIntExtra(EXTRA_SENDER_PID, -1) == Process.myPid()
                        || !NativeModRuntime.isGameProcessReady()) {
                    return;
                }
                if (ACTION_SETTINGS.equals(intent.getAction())) {
                    Bundle settings = intent.getBundleExtra(EXTRA_SETTINGS);
                    if (settings != null) ArmorHudSettings.applySyncedSettings(appContext, settings);
                    Bundle uvtSettings = intent.getBundleExtra(EXTRA_UVT_SETTINGS);
                    if (uvtSettings != null) {
                        UnViableTweaksSettings.applySyncedSettings(appContext, uvtSettings);
                    }
                    return;
                }
                if (!ACTION.equals(intent.getAction())) return;
                Bundle settings = intent.getBundleExtra(EXTRA_SETTINGS);
                if (settings != null) ArmorHudSettings.applySyncedSettings(appContext, settings);
                Bundle uvtSettings = intent.getBundleExtra(EXTRA_UVT_SETTINGS);
                if (uvtSettings != null) {
                    UnViableTweaksSettings.applySyncedSettings(appContext, uvtSettings);
                }
                ArrayList<String> mods = intent.getStringArrayListExtra(EXTRA_MODS);
                if (mods == null) return;
                InbuiltModManager.getInstance(appContext)
                        .applySyncedMods(new HashSet<>(mods));
            }
        };
        try {
            IntentFilter filter = new IntentFilter();
            filter.addAction(ACTION);
            filter.addAction(ACTION_SETTINGS);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                appContext.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
            } else {
                appContext.registerReceiver(receiver, filter);
            }
            return receiver;
        } catch (RuntimeException error) {
            Log.e(TAG, "Could not register mod state receiver", error);
            return null;
        }
    }

    public static void unregister(Context context, BroadcastReceiver receiver) {
        if (receiver == null) return;
        try {
            context.unregisterReceiver(receiver);
        } catch (IllegalArgumentException ignored) {
            // The activity may already have been torn down by Android.
        }
    }
}
