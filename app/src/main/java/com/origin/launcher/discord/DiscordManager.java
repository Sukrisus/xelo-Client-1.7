package com.origin.launcher.discord;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.util.Log;
import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import androidx.fragment.app.Fragment;
import com.discord.socialsdk.DiscordSocialSdkInit;

public class DiscordManager {
    private static final String TAG = "DiscordManager";
    
    private static final String PREFS_NAME = "discord_prefs";
    private static final String KEY_ACCESS_TOKEN = "access_token";
    private static final String KEY_REFRESH_TOKEN = "refresh_token";
    private static final String KEY_USER_ID = "user_id";
    private static final String KEY_EXPIRES_IN = "expires_in";
    private static final String KEY_OBTAINED_AT = "obtained_at";
    private static final String KEY_USERNAME = "username";
    private static final String KEY_DISCRIMINATOR = "discriminator";
    private static final String KEY_AVATAR = "avatar";
    
    private Context context;
    private Activity loginActivity;
    private Fragment fragment; // Add fragment reference for optional legacy account linking
    private SharedPreferences prefs;
    private Handler mainHandler;
    private DiscordLoginCallback callback;
    private DiscordRPC discordRPC;
    
    // RPC state
    private boolean rpcConnected = false;
    
    public interface DiscordLoginCallback {
        void onLoginSuccess(DiscordUser user);
        void onLoginError(String error);
        void onLogout();
        void onRPCConnected();
        void onRPCDisconnected();
    }
    
    public static class DiscordUser {
        public String id;
        public String username;
        public String discriminator;
        public String avatar;
        public String displayName;
        
        public DiscordUser(String id, String username, String discriminator, String avatar) {
            this.id = id;
            this.username = username;
            this.discriminator = discriminator != null ? discriminator : "0";
            this.avatar = avatar != null ? avatar : "";
            this.displayName = username + (this.discriminator.equals("0") ? "" : "#" + this.discriminator);
        }
    }
    
    public DiscordManager(Context context) {
        // The Social SDK needs the current Activity before its native client is
        // created. Keep only the application context after initializing it.
        if (context instanceof Activity) {
            initializeDiscord((Activity) context);
        }
        Context applicationContext = context.getApplicationContext();
        this.context = applicationContext == null ? context : applicationContext;
        this.prefs = this.context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        this.mainHandler = new Handler(Looper.getMainLooper());
        this.discordRPC = new DiscordRPC(this.context);
        this.discordRPC.setCallback(new DiscordRPC.DiscordRPCCallback() {
            @Override
            public void onConnected() {
                rpcConnected = true;
                mainHandler.post(() -> {
                    if (callback != null) {
                        callback.onRPCConnected();
                    }
                });
            }
            
            @Override
            public void onDisconnected() {
                rpcConnected = false;
                mainHandler.post(() -> {
                    if (callback != null) {
                        callback.onRPCDisconnected();
                    }
                });
            }
            
            @Override
            public void onError(String error) {
                Log.e(TAG, "Discord RPC error: " + error);
                rpcConnected = false;
                mainHandler.post(() -> {
                    if (callback != null) callback.onRPCDisconnected();
                });
            }
            
            @Override
            public void onPresenceUpdated() {
                Log.d(TAG, "Discord presence updated");
            }
        });
    }
    
    /** Refreshes the SDK's Activity reference after configuration changes. */
    public void initializeDiscord(Activity activity) {
        if (activity == null) return;
        loginActivity = activity;
        try {
            if (DiscordSocialSdkInit.getEngineActivity() != activity) {
                DiscordSocialSdkInit.setEngineActivity(activity);
            }
        } catch (LinkageError | RuntimeException error) {
            Log.e(TAG, "Unable to initialize Discord Social SDK", error);
        }
    }

    public void setCallback(DiscordLoginCallback callback) {
        this.callback = callback;
    }
    
    public void setFragment(Fragment fragment) {
        this.fragment = fragment;
    }
    
    public boolean isLoggedIn() {
        return prefs.contains(KEY_ACCESS_TOKEN) && prefs.contains(KEY_USER_ID);
    }
    
    public boolean isRPCConnected() {
        return rpcConnected;
    }

    public boolean isRPCEnabled() {
        return discordRPC.isEnabled();
    }

    public boolean isRPCConnecting() {
        return discordRPC.isConnecting();
    }
    
    public DiscordUser getCurrentUser() {
        if (!isLoggedIn()) return null;
        
        return new DiscordUser(
            prefs.getString(KEY_USER_ID, ""),
            prefs.getString(KEY_USERNAME, ""),
            prefs.getString(KEY_DISCRIMINATOR, "0"),
            prefs.getString(KEY_AVATAR, "")
        );
    }
    
    public void login() {
        Log.d(TAG, "Starting Discord login process");
        
        // Check if we have both Activity and Fragment references
        if (fragment != null) {
            try {
                Intent intent = new Intent(fragment.getContext(), DiscordLoginActivity.class);
                Log.d(TAG, "Starting DiscordLoginActivity via Fragment");
                fragment.startActivityForResult(intent, DiscordLoginActivity.DISCORD_LOGIN_REQUEST_CODE);
                return;
            } catch (Exception e) {
                Log.e(TAG, "Error starting Discord login activity via Fragment", e);
            }
        }
        
        // Fallback to the current Activity if Fragment not available.
        if (loginActivity != null) {
            try {
                Activity activity = loginActivity;
                Intent intent = new Intent(activity, DiscordLoginActivity.class);
                Log.d(TAG, "Starting DiscordLoginActivity via Activity");
                activity.startActivityForResult(intent, DiscordLoginActivity.DISCORD_LOGIN_REQUEST_CODE);
                return;
            } catch (Exception e) {
                Log.e(TAG, "Error starting Discord login activity via Activity", e);
            }
        }
        
        // If neither worked, report error
        Log.e(TAG, "Cannot start login activity - no valid context");
        if (callback != null) {
            mainHandler.post(() -> callback.onLoginError("Invalid context for login"));
        }
    }
    
    public void handleLoginResult(int requestCode, int resultCode, Intent data) {
        Log.d(TAG, "handleLoginResult: requestCode=" + requestCode + ", resultCode=" + resultCode + ", data=" + (data != null ? "present" : "null"));
        
        if (requestCode == DiscordLoginActivity.DISCORD_LOGIN_REQUEST_CODE) {
            Log.d(TAG, "Processing Discord login result");
            if (resultCode == Activity.RESULT_OK && data != null) {
                String accessToken = data.getStringExtra("access_token");
                String refreshToken = data.getStringExtra("refresh_token");
                long expiresIn = data.getLongExtra("expires_in", 0L);
                long obtainedAt = data.getLongExtra("obtained_at", System.currentTimeMillis());
                String userId = data.getStringExtra("user_id");
                String username = data.getStringExtra("username");
                String discriminator = data.getStringExtra("discriminator");
                String avatar = data.getStringExtra("avatar");
                boolean success = data.getBooleanExtra("success", false);
                
                Log.d(TAG, "Login result data - success: " + success + 
                          ", accessToken: " + (accessToken != null ? "present" : "null") + 
                          ", userId: " + (userId != null ? "present" : "null") + 
                          ", username: " + (username != null ? "present" : "null"));
                
                if (success && accessToken != null && userId != null && username != null) {
                    // Save user info
                    SharedPreferences.Editor editor = prefs.edit();
                    editor.putString(KEY_ACCESS_TOKEN, accessToken);
                    editor.putString(KEY_REFRESH_TOKEN, refreshToken != null ? refreshToken : "");
                    editor.putLong(KEY_EXPIRES_IN, expiresIn);
                    editor.putLong(KEY_OBTAINED_AT, obtainedAt);
                    editor.putString(KEY_USER_ID, userId);
                    editor.putString(KEY_USERNAME, username);
                    editor.putString(KEY_DISCRIMINATOR, discriminator != null ? discriminator : "0");
                    editor.putString(KEY_AVATAR, avatar != null ? avatar : "");
                    boolean saved = editor.commit(); // Use commit() instead of apply() for immediate save
                    
                    Log.d(TAG, "User data saved successfully: " + saved);
                    
                    // OAuth is only retained for the optional legacy account-linking
                    // flow. Rich Presence itself uses direct RPC and needs no token.
                    DiscordUser user = new DiscordUser(userId, username, discriminator, avatar);
                    
                    if (callback != null) {
                        mainHandler.post(() -> callback.onLoginSuccess(user));
                    }
                    
                    // Start RPC connection after successful login
                    startRPC();
                    
                    Log.i(TAG, "Discord login successful for user: " + user.displayName);
                } else {
                    Log.e(TAG, "Invalid login response - missing required data");
                    if (callback != null) {
                        mainHandler.post(() -> callback.onLoginError("Invalid login response"));
                    }
                }
            } else if (resultCode == Activity.RESULT_CANCELED) {
                String error = data != null ? data.getStringExtra("error") : "Login cancelled";
                Log.d(TAG, "Login cancelled: " + error);
                if (callback != null) {
                    mainHandler.post(() -> callback.onLoginError(error));
                }
            } else {
                Log.e(TAG, "Unexpected result code: " + resultCode);
                if (callback != null) {
                    mainHandler.post(() -> callback.onLoginError("Unexpected result: " + resultCode));
                }
            }
        } else {
            Log.d(TAG, "Not a Discord login request code, ignoring");
        }
    }
    
    public void startRPC() {
        // Direct Android RPC does not require Xelo OAuth credentials. In
        // particular, do not redirect to DiscordLoginActivity here. Respect a
        // previous explicit choice to keep Rich Presence disabled.
        Log.d(TAG, "Starting direct Discord RPC without OAuth");
        discordRPC.start();
    }

    /** Enables presence from the Settings button, even if it was previously disabled. */
    public void enableRPC() {
        discordRPC.connect();
    }
    
    public void stopRPC() {
        Log.d(TAG, "Stopping Discord RPC connection");
        rpcConnected = false;
        discordRPC.disconnect();
    }
    
    public void updatePresence(String activity, String details) {
        // DiscordRPC starts the direct transport if necessary and retains the
        // latest values until the first successful presence callback.
        Log.d(TAG, "Updating Discord presence: " + activity + " - " + details);
        discordRPC.updatePresence(activity, details);
    }
    
    public void logout() {
        // Stop direct presence and remove only the optional legacy OAuth data.
        stopRPC();
        prefs.edit().clear().apply();
        Log.i(TAG, "Discord logout successful");
        mainHandler.post(() -> {
            if (callback != null) callback.onLogout();
        });
    }
    
    public void destroy() {
        rpcConnected = false;
        if (discordRPC != null) {
            // Tearing down the native client must not disable the user's
            // persisted Rich Presence preference.
            discordRPC.destroy();
        }
    }
    
    public DiscordRPC getDiscordRPC() {
        return discordRPC;
    }
    
    // Helper method to get token (similar to your friend's approach)
    public String getStoredToken() {
        return prefs.getString(KEY_ACCESS_TOKEN, null);
    }
}