package com.origin.launcher.discord;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicLong;

import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;

/** Discord Gateway rich-presence connection using the OAuth token from DiscordOAuth. */
public class DiscordRPC {
    private static final String TAG = "DiscordRPC";
    private static final String GATEWAY_URL = "wss://gateway.discord.gg/?v=10&encoding=json";
    private static final String PREFS_NAME = "discord_rpc_prefs";
    private static final String KEY_ACCESS_TOKEN = "access_token";
    private static final String KEY_REFRESH_TOKEN = "refresh_token";
    private static final String KEY_USER_ID = "user_id";
    private static final String KEY_EXPIRES_IN = "expires_in";
    private static final String KEY_OBTAINED_AT = "obtained_at";
    private static final String DEFAULT_ACTIVITY = "Using Xelo Client";
    private static final String DEFAULT_DETAILS = "In launcher";

    public interface DiscordRPCCallback {
        void onConnected();
        void onDisconnected();
        void onError(String error);
        void onPresenceUpdated();
    }

    private final SharedPreferences prefs;
    private final OkHttpClient httpClient;
    private final ScheduledExecutorService executor;
    private final Handler mainHandler;
    private final AtomicLong sequence = new AtomicLong(0);

    private volatile WebSocket webSocket;
    private DiscordRPCCallback callback;
    private volatile boolean connected;
    private volatile boolean connecting;
    private volatile boolean shouldReconnect = true;
    private volatile boolean destroyed;
    private volatile boolean heartbeatAcknowledged = true;
    private volatile long heartbeatInterval = 41250L;
    private volatile String sessionId = "";
    private ScheduledFuture<?> heartbeatFuture;
    private ScheduledFuture<?> reconnectFuture;
    private volatile String currentActivity = DEFAULT_ACTIVITY;
    private volatile String currentDetails = DEFAULT_DETAILS;
    private final long startTime = System.currentTimeMillis();

    public DiscordRPC(Context context) {
        Context appContext = context.getApplicationContext();
        prefs = (appContext == null ? context : appContext)
                .getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        httpClient = new OkHttpClient.Builder()
                .connectTimeout(15, TimeUnit.SECONDS)
                .readTimeout(15, TimeUnit.SECONDS)
                .build();
        executor = Executors.newSingleThreadScheduledExecutor(runnable -> {
            Thread thread = new Thread(runnable, "DiscordRpc");
            thread.setDaemon(true);
            return thread;
        });
        mainHandler = new Handler(Looper.getMainLooper());
    }

    public void setCallback(DiscordRPCCallback callback) {
        this.callback = callback;
    }

    public boolean isConnected() {
        return connected;
    }

    public void connect() {
        if (destroyed || connected || connecting) return;
        String token = prefs.getString(KEY_ACCESS_TOKEN, null);
        if (token == null || token.isEmpty()) {
            notifyError("No access token available. Please log in to Discord again.");
            return;
        }
        final String initialToken = token;
        connecting = true;
        shouldReconnect = true;
        try {
            executor.execute(() -> {
                try {
                    String refreshedToken = refreshIfNeeded(initialToken);
                    if (refreshedToken == null || refreshedToken.isEmpty()) {
                        connecting = false;
                        notifyError("Discord session expired. Please log in again.");
                        return;
                    }
                    openSocket(refreshedToken);
                } catch (Exception e) {
                    connecting = false;
                    Log.e(TAG, "Unable to connect to Discord Gateway", e);
                    notifyError("Discord connection failed: " + e.getMessage());
                    scheduleReconnect();
                }
            });
        } catch (RejectedExecutionException e) {
            connecting = false;
        }
    }

    private String refreshIfNeeded(String token) throws Exception {
        long obtainedAt = prefs.getLong(KEY_OBTAINED_AT, 0L);
        long expiresIn = prefs.getLong(KEY_EXPIRES_IN, 0L);
        if (obtainedAt <= 0 || expiresIn <= 0 || System.currentTimeMillis()
                < obtainedAt + expiresIn * 1000L - 60000L) {
            return token;
        }
        String refreshToken = prefs.getString(KEY_REFRESH_TOKEN, null);
        if (refreshToken == null || refreshToken.isEmpty()) return token;
        DiscordOAuth.Tokens refreshed = DiscordOAuth.refreshToken(
                httpClient, DiscordOAuth.APPLICATION_ID, refreshToken);
        saveTokens(refreshed);
        return refreshed.accessToken;
    }

    private void openSocket(String token) {
        Request request = new Request.Builder()
                .url(GATEWAY_URL)
                .header("User-Agent", DiscordOAuth.USER_AGENT)
                .build();
        WebSocket socket = httpClient.newWebSocket(request, new WebSocketListener() {
            @Override
            public void onOpen(WebSocket webSocket, Response response) {
                Log.d(TAG, "Discord Gateway socket opened");
            }

            @Override
            public void onMessage(WebSocket webSocket, String text) {
                handleMessage(text);
            }

            @Override
            public void onClosed(WebSocket webSocket, int code, String reason) {
                handleSocketClosed(webSocket, code);
            }

            @Override
            public void onFailure(WebSocket webSocket, Throwable error, Response response) {
                Log.w(TAG, "Discord Gateway socket failed", error);
                handleSocketClosed(webSocket, 0);
            }
        });
        webSocket = socket;
    }

    private void handleMessage(String message) {
        try {
            JSONObject payload = new JSONObject(message);
            if (payload.has("s") && !payload.isNull("s")) {
                sequence.set(payload.getLong("s"));
            }
            int op = payload.getInt("op");
            switch (op) {
                case 10:
                    handleHello(payload.getJSONObject("d"));
                    break;
                case 11:
                    heartbeatAcknowledged = true;
                    break;
                case 1:
                    sendHeartbeat();
                    break;
                case 0:
                    handleDispatch(payload);
                    break;
                case 7:
                    WebSocket socket = webSocket;
                    if (socket != null) socket.close(4000, "Discord requested reconnect");
                    break;
                case 9:
                    WebSocket invalidSocket = webSocket;
                    if (invalidSocket != null) invalidSocket.close(1000, "Invalid session");
                    break;
                default:
                    Log.d(TAG, "Unhandled Discord Gateway opcode: " + op);
            }
        } catch (Exception e) {
            Log.e(TAG, "Unable to process Discord Gateway message", e);
        }
    }

    private void handleHello(JSONObject data) {
        heartbeatInterval = data.optLong("heartbeat_interval", 41250L);
        restartHeartbeat();
        sendIdentify();
    }

    private void sendIdentify() {
        WebSocket socket = webSocket;
        if (socket == null) return;
        try {
            String token = prefs.getString(KEY_ACCESS_TOKEN, null);
            if (token == null || token.isEmpty()) return;
            // Social-layer OAuth tokens must be sent as a bearer token to Gateway.
            if (!token.regionMatches(true, 0, "Bearer ", 0, 7)) {
                token = "Bearer " + token;
            }
            JSONObject properties = new JSONObject();
            properties.put("os", "Android");
            properties.put("browser", "Xelo Client");
            properties.put("device", "Xelo Client");
            JSONObject data = new JSONObject();
            data.put("token", token);
            data.put("intents", 0);
            data.put("capabilities", 0);
            data.put("properties", properties);
            JSONObject identify = new JSONObject();
            identify.put("op", 2);
            identify.put("d", data);
            socket.send(identify.toString());
        } catch (Exception e) {
            Log.e(TAG, "Unable to identify with Discord Gateway", e);
            notifyError("Discord identification failed");
        }
    }

    private void handleDispatch(JSONObject payload) {
        String event = payload.optString("t", "");
        JSONObject data = payload.optJSONObject("d");
        if (data == null) return;
        if ("READY".equals(event)) {
            sessionId = data.optString("session_id", "");
            connected = true;
            connecting = false;
            heartbeatAcknowledged = true;
            Log.i(TAG, "Discord RPC connected");
            mainHandler.post(() -> {
                if (callback != null) callback.onConnected();
            });
            sendPresence();
        } else if ("PRESENCE_UPDATE".equals(event)) {
            mainHandler.post(() -> {
                if (callback != null) callback.onPresenceUpdated();
            });
        }
    }

    private void restartHeartbeat() {
        stopHeartbeat();
        try {
            heartbeatFuture = executor.scheduleAtFixedRate(this::sendHeartbeat,
                    heartbeatInterval, heartbeatInterval, TimeUnit.MILLISECONDS);
        } catch (RejectedExecutionException ignored) {
        }
    }

    private void sendHeartbeat() {
        WebSocket socket = webSocket;
        if (socket == null || !connected && connecting == false) return;
        if (!heartbeatAcknowledged) {
            socket.close(4009, "Heartbeat acknowledgement missed");
            return;
        }
        try {
            heartbeatAcknowledged = false;
            JSONObject heartbeat = new JSONObject();
            heartbeat.put("op", 1);
            long seq = sequence.get();
            heartbeat.put("d", seq > 0 ? seq : JSONObject.NULL);
            socket.send(heartbeat.toString());
        } catch (Exception e) {
            Log.w(TAG, "Unable to send Discord heartbeat", e);
        }
    }

    public void updatePresence(String activity, String details) {
        currentActivity = activity == null ? "" : activity;
        currentDetails = details == null ? "" : details;
        if (!connected) return;
        try {
            executor.execute(this::sendPresence);
        } catch (RejectedExecutionException ignored) {
        }
    }

    private void sendPresence() {
        WebSocket socket = webSocket;
        if (socket == null || !connected) return;
        try {
            JSONObject presence = new JSONObject();
            presence.put("op", 3);
            presence.put("d", buildPresence());
            socket.send(presence.toString());
            mainHandler.post(() -> {
                if (callback != null) callback.onPresenceUpdated();
            });
        } catch (Exception e) {
            Log.e(TAG, "Unable to update Discord presence", e);
        }
    }

    private JSONObject buildPresence() throws Exception {
        JSONObject data = new JSONObject();
        data.put("status", "online");
        data.put("since", 0);
        data.put("afk", false);
        JSONArray activities = new JSONArray();
        if (!currentActivity.isEmpty() || !currentDetails.isEmpty()) {
            JSONObject activity = new JSONObject();
            activity.put("name", "Xelo Client");
            activity.put("type", 0);
            activity.put("application_id", DiscordOAuth.APPLICATION_ID);
            activity.put("created_at", startTime);
            if (!sessionId.isEmpty()) {
                activity.put("session_id", sessionId);
            }
            activity.put("details", currentDetails.isEmpty() ? DEFAULT_DETAILS : currentDetails);
            activity.put("state", currentActivity.isEmpty() ? DEFAULT_ACTIVITY : currentActivity);
            JSONObject timestamps = new JSONObject();
            // Social-layer Gateway activities use milliseconds, not Unix seconds.
            timestamps.put("start", startTime);
            activity.put("timestamps", timestamps);
            activities.put(activity);
        }
        data.put("activities", activities);
        return data;
    }

    private void handleSocketClosed(WebSocket socket, int code) {
        boolean wasConnected = connected;
        if (webSocket == socket) webSocket = null;
        sessionId = "";
        connected = false;
        connecting = false;
        stopHeartbeat();
        if (wasConnected) {
            mainHandler.post(() -> {
                if (callback != null) callback.onDisconnected();
            });
        }
        if (shouldReconnect && code != 1000) scheduleReconnect();
    }

    private void scheduleReconnect() {
        if (!shouldReconnect || destroyed || reconnectFuture != null) return;
        try {
            reconnectFuture = executor.schedule(() -> {
                reconnectFuture = null;
                if (shouldReconnect && !destroyed) connect();
            }, 5, TimeUnit.SECONDS);
        } catch (RejectedExecutionException ignored) {
        }
    }

    private void stopHeartbeat() {
        if (heartbeatFuture != null) {
            heartbeatFuture.cancel(false);
            heartbeatFuture = null;
        }
    }

    public void disconnect() {
        shouldReconnect = false;
        boolean wasConnected = connected;
        connected = false;
        connecting = false;
        stopHeartbeat();
        if (reconnectFuture != null) {
            reconnectFuture.cancel(false);
            reconnectFuture = null;
        }
        WebSocket socket = webSocket;
        webSocket = null;
        if (socket != null) socket.close(1000, "Client disconnect");
        if (wasConnected) {
            mainHandler.post(() -> {
                if (callback != null) callback.onDisconnected();
            });
        }
    }

    public void destroy() {
        if (destroyed) return;
        destroyed = true;
        disconnect();
        executor.shutdownNow();
    }

    public void setCredentials(String accessToken, String refreshToken,
                               long expiresIn, long obtainedAt) {
        prefs.edit()
                .putString(KEY_ACCESS_TOKEN, accessToken == null ? "" : accessToken)
                .putString(KEY_REFRESH_TOKEN, refreshToken == null ? "" : refreshToken)
                .putLong(KEY_EXPIRES_IN, expiresIn)
                .putLong(KEY_OBTAINED_AT, obtainedAt)
                .apply();
    }

    public void setAccessToken(String accessToken) {
        prefs.edit().putString(KEY_ACCESS_TOKEN, accessToken == null ? "" : accessToken).apply();
    }

    public void setUserId(String userId) {
        prefs.edit().putString(KEY_USER_ID, userId == null ? "" : userId).apply();
    }

    public String getAccessToken() {
        return prefs.getString(KEY_ACCESS_TOKEN, null);
    }

    public String getUserId() {
        return prefs.getString(KEY_USER_ID, null);
    }

    public void clearCredentials() {
        prefs.edit().clear().apply();
    }

    private void saveTokens(DiscordOAuth.Tokens tokens) {
        prefs.edit()
                .putString(KEY_ACCESS_TOKEN, tokens.accessToken)
                .putString(KEY_REFRESH_TOKEN, tokens.refreshToken)
                .putLong(KEY_EXPIRES_IN, tokens.expiresIn)
                .putLong(KEY_OBTAINED_AT, tokens.obtainedAt)
                .apply();
    }

    private void notifyError(String error) {
        mainHandler.post(() -> {
            if (callback != null) callback.onError(error);
        });
    }
}
