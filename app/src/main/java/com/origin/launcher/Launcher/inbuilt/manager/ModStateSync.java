package com.origin.launcher.Launcher.inbuilt.manager;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Build;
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
    private static final String EXTRA_MODS = "mods";
    private static final String EXTRA_SENDER_PID = "sender_pid";

    private ModStateSync() {}

    public static void send(Context context, Set<String> mods) {
        try {
            Intent intent = new Intent(ACTION);
            intent.setPackage(context.getPackageName());
            intent.putExtra(EXTRA_SENDER_PID, Process.myPid());
            intent.putStringArrayListExtra(EXTRA_MODS, new ArrayList<>(mods));
            context.sendBroadcast(intent);
        } catch (RuntimeException error) {
            Log.e(TAG, "Could not broadcast mod state", error);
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
                ArrayList<String> mods = intent.getStringArrayListExtra(EXTRA_MODS);
                if (mods == null) return;
                InbuiltModManager.getInstance(appContext)
                        .applySyncedMods(new HashSet<>(mods));
            }
        };
        try {
            IntentFilter filter = new IntentFilter(ACTION);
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
