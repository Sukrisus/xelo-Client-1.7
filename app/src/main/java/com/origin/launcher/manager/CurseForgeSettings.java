package com.origin.launcher.manager;

import android.content.Context;
import android.content.SharedPreferences;

/** Private, per-device storage for the user's own CurseForge API key. */
public final class CurseForgeSettings {
    private static final String PREFERENCES = "curseforge_bedrock";
    private static final String API_KEY = "api_key";

    private CurseForgeSettings() {
    }

    public static String getApiKey(Context context) {
        return preferences(context).getString(API_KEY, "");
    }

    public static void saveApiKey(Context context, String apiKey) {
        preferences(context).edit().putString(API_KEY, apiKey == null ? "" : apiKey.trim()).apply();
    }

    public static void clearApiKey(Context context) {
        preferences(context).edit().remove(API_KEY).apply();
    }

    private static SharedPreferences preferences(Context context) {
        return context.getApplicationContext().getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE);
    }
}
