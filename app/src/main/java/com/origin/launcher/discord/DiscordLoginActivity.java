package com.origin.launcher.discord;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.widget.ProgressBar;

import androidx.appcompat.widget.Toolbar;

import com.google.android.material.floatingactionbutton.ExtendedFloatingActionButton;
import com.origin.launcher.R;
import com.origin.launcher.activity.BaseThemedActivity;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import okhttp3.OkHttpClient;

/** Starts Discord's OAuth2 flow instead of reading tokens from a WebView. */
public class DiscordLoginActivity extends BaseThemedActivity {
    private static final String TAG = "DiscordLoginActivity";
    public static final int DISCORD_LOGIN_REQUEST_CODE = 1001;

    private final OkHttpClient httpClient = new OkHttpClient.Builder()
            .connectTimeout(15, java.util.concurrent.TimeUnit.SECONDS)
            .readTimeout(15, java.util.concurrent.TimeUnit.SECONDS)
            .build();
    private ExecutorService executor;
    private Handler mainHandler;
    private ProgressBar progressBar;
    private ExtendedFloatingActionButton backButton;
    private LoopbackCallbackServer callbackServer;
    private volatile String pendingState;
    private volatile String pendingVerifier;
    private volatile String pendingRedirectUri;
    private volatile boolean finished;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_discord_login);
        executor = Executors.newSingleThreadExecutor();
        mainHandler = new Handler(Looper.getMainLooper());
        setupToolbar();
        progressBar = findViewById(R.id.progress_bar);
        backButton = findViewById(R.id.back_button);
        if (progressBar != null) progressBar.setVisibility(View.VISIBLE);
        if (backButton != null) {
            backButton.setText("Cancel");
            backButton.setOnClickListener(v -> onBackPressed());
        }
        startLogin();
    }

    private void setupToolbar() {
        Toolbar toolbar = findViewById(R.id.toolbar);
        if (toolbar != null) {
            setSupportActionBar(toolbar);
            if (getSupportActionBar() != null) {
                getSupportActionBar().setTitle("Link Discord");
                getSupportActionBar().setDisplayHomeAsUpEnabled(true);
            }
        }
    }

    private void startLogin() {
        executor.execute(() -> {
            try {
                pendingState = DiscordOAuth.newState();
                pendingVerifier = DiscordOAuth.generateCodeVerifier();
                callbackServer = new LoopbackCallbackServer();
                callbackServer.start(this::handleOAuthCallback);
                pendingRedirectUri = callbackServer.getRedirectUri();
                String url = DiscordOAuth.buildAuthorizeUrl(
                        DiscordOAuth.APPLICATION_ID,
                        pendingRedirectUri,
                        DiscordOAuth.codeChallenge(pendingVerifier),
                        pendingState);
                mainHandler.post(() -> openBrowser(url));
            } catch (Exception e) {
                Log.e(TAG, "Unable to start Discord OAuth", e);
                finishWithError("Unable to start Discord login: " + e.getMessage());
            }
        });
    }

    private void openBrowser(String url) {
        if (finished) return;
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
            startActivity(intent);
        } catch (Exception e) {
            Log.e(TAG, "No browser available for Discord login", e);
            finishWithError("No browser is available for Discord login");
        }
    }

    private void handleOAuthCallback(String state, String code, String error,
                                     String errorDescription) {
        executor.execute(() -> {
            if (finished || pendingState == null || !pendingState.equals(state)) return;
            if (error != null) {
                finishWithError("Discord login failed: " + error
                        + (errorDescription == null ? "" : ": " + errorDescription));
                return;
            }
            if (code == null || code.isEmpty()) {
                finishWithError("Discord did not return an authorization code");
                return;
            }
            try {
                DiscordOAuth.Tokens tokens = DiscordOAuth.exchangeCode(
                        httpClient, DiscordOAuth.APPLICATION_ID, pendingRedirectUri,
                        code, pendingVerifier);
                DiscordOAuth.User user = DiscordOAuth.fetchUser(httpClient, tokens);
                Intent result = new Intent();
                result.putExtra("success", true);
                result.putExtra("access_token", tokens.accessToken);
                result.putExtra("refresh_token", tokens.refreshToken);
                result.putExtra("expires_in", tokens.expiresIn);
                result.putExtra("obtained_at", tokens.obtainedAt);
                result.putExtra("user_id", user.id);
                result.putExtra("username", user.username);
                result.putExtra("discriminator", user.discriminator);
                result.putExtra("avatar", user.avatar);
                mainHandler.post(() -> finishWithSuccess(result));
            } catch (Exception e) {
                Log.e(TAG, "Discord OAuth exchange failed", e);
                finishWithError("Discord login failed: " + e.getMessage());
            }
        });
    }

    private void finishWithSuccess(Intent result) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            mainHandler.post(() -> finishWithSuccess(result));
            return;
        }
        if (finished) return;
        finished = true;
        stopCallbackServer();
        setResult(RESULT_OK, result);
        finish();
    }

    private void finishWithError(String error) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            mainHandler.post(() -> finishWithError(error));
            return;
        }
        if (finished) return;
        finished = true;
        stopCallbackServer();
        Intent result = new Intent();
        result.putExtra("success", false);
        result.putExtra("error", error == null ? "Discord login failed" : error);
        setResult(RESULT_CANCELED, result);
        finish();
    }

    private void stopCallbackServer() {
        LoopbackCallbackServer server = callbackServer;
        callbackServer = null;
        if (server != null) server.stop();
    }

    @Override
    public boolean onSupportNavigateUp() {
        onBackPressed();
        return true;
    }

    @Override
    public void onBackPressed() {
        finishWithError("Login cancelled by user");
    }

    @Override
    protected void onDestroy() {
        finished = true;
        stopCallbackServer();
        if (executor != null) executor.shutdownNow();
        super.onDestroy();
    }
}
